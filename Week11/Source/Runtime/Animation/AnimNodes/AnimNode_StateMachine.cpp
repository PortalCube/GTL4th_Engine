#include "EnginePCH.h"
#include "AnimNode_StateMachine.h"
#include "AnimNode_AssetPlayerBase.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimationRuntime.h"
void FAnimNode_StateMachine::SetState(int32 StateIndex, float BlendSeconds)
{
	// StateIndex가 유효한지 확인
	if (!States.IsValidIndex(StateIndex))
		return;

	const bool bCanBlend = BlendSeconds > 0.f && LastOutputPose.LocalTransforms.Num() > 0;
	if (bCanBlend)
		SnapshotPose = LastOutputPose;

	BlendDuration = bCanBlend ? BlendSeconds : 0.f;
	BlendElapsedTime = 0.0f;

	const FName PrevName = States.IsValidIndex(CurrentState) ? States[CurrentState].Name : FName();

	// 상태교체
	CurrentState = StateIndex;
	ElapsedTime = 0.0f;

	States[CurrentState].Node.Reset();
	HTR_LOG(Info, "[SM] {} -> {} ({})", PrevName.ToString(), States[CurrentState].Name.ToString(),
		bExternalControl ? "Lua" : "C++");
}
bool FAnimNode_StateMachine::AddState(FName StateName, FAnimNode_Base& Node)
{
	if (StateName.IsNone() || FindStateIndex(StateName) != -1)
		return false;

	FAnimState NewState;
	NewState.Name = StateName;
	NewState.Node.SetLinkNode(&Node);
	NewState.AssetPlayer = dynamic_cast<FAnimNode_AssetPlayerBase*>(&Node); // AssetPlayer인지 확인

	// 상태목록에 추가
	States.Add(NewState);

	if (CurrentState == -1)
		CurrentState = 0;

	return true;
}

int32 FAnimNode_StateMachine::FindStateIndex(FName StateName) const
{
	for (int32 i = 0; i < States.Num(); ++i)
	{
		if (States[i].Name == StateName)
			return i;
	}
	return -1;
}
bool FAnimNode_StateMachine::SetStateByName(FName StateName, float BlendSeconds, bool bRestartIfSame)
{
	const int32 Index = FindStateIndex(StateName);
	if (Index == -1)
		return false;              // 없는 이름 (Lua 오타)

	if (Index == CurrentState && !bRestartIfSame)
		return true;               // 이미 그 상태. 매 Tick 불려도 리셋되지 않게

	SetState(Index, BlendSeconds);
	return true;
}

FName FAnimNode_StateMachine::GetCurrentStateName() const
{
	return States.IsValidIndex(CurrentState) ? States[CurrentState].Name : FName();
}

bool FAnimNode_StateMachine::IsCurrentStateFinished() const
{
	if (!States.IsValidIndex(CurrentState))
		return false;

	const FAnimNode_AssetPlayerBase* Player = States[CurrentState].AssetPlayer;
	return Player && Player->HasFinished();
}
const FStateTransition* FAnimNode_StateMachine::FindTransition(const UAnimInstance& Instance) const
{
	// Any를 먼저 탐색
	for (int32 i=0;i<AnyTransitions.Num();++i)
	{ 
		if(IsTransitionTrue(AnyTransitions[i],Instance))
			return &AnyTransitions[i];
	}

	// Any에 없으면 현재 상태의 Transition 탐색
	const TArray<FStateTransition>& Exits = States[CurrentState].Transitions;
	for (int32 i = 0; i < Exits.Num(); ++i)
	{
		if (IsTransitionTrue(Exits[i], Instance))
			return &Exits[i];
	}

	return nullptr;
}
bool FAnimNode_StateMachine::IsTransitionTrue(const FStateTransition& T, const UAnimInstance& Instance) const
{
	if (T.bAutoFinish)
	{
		return IsCurrentStateFinished(); // C++ 모드와 Lua 모드가 같은 판정 함수를 쓰게
	}
	return T.Condition(Instance);
}	
void FAnimNode_StateMachine::Update(const FAnimationUpdateContext& Context)
{
	// 유효성 검사
	if (!States.IsValidIndex(CurrentState) || !Context.AnimInstance)
		return;

	// 출구 검사: 바깥(Lua)이 조종 중이면 하지 않는다. 시간·노드 진행은 아래에서 그대로
	const FStateTransition* T = bExternalControl ? nullptr : FindTransition(*Context.AnimInstance);	
	
	if (T)
	{
		SetState(T->TargetState, T->BlendSeconds);
	}

	ElapsedTime += Context.DeltaSeconds;
	if (IsBlend())
	{
		BlendElapsedTime += Context.DeltaSeconds;
	}

	States[CurrentState].Node.Update(Context);

}

void FAnimNode_StateMachine::Evaluate(FPoseContext& Output)
{
	if (!States.IsValidIndex(CurrentState))
	{
		Output.ResetToRefPose();
		return;
	}

	// 1. 현재 상태 노드의 포즈 (노드는 하나만 Evaluate)
	States[CurrentState].Node.Evaluate(Output);

	// 2. 섞는 중이면 사진과 섞기. Alpha는 Update가 진행한 시간을 읽기만 한다
	if (IsBlend() && Output.Pose.Skeleton && SnapshotPose.IsValidFor(*Output.Pose.Skeleton))
	{
		const float Alpha = BlendElapsedTime / BlendDuration;   // 0 = 사진, 1 = 새 포즈
		FLocalPose Blended;                                  // 입력과 출력을 같은 변수로 쓰지 않는다
		if (FAnimationRuntime::BlendTwoPosesTogether(SnapshotPose, Output.Pose, Alpha, Blended))
			Output.Pose = std::move(Blended);
	}

	// 3. 다음 전환의 사진용으로 최종 포즈 저장
	LastOutputPose = Output.Pose;
}

void FAnimNode_StateMachine::Initialize(UAnimInstance& Instance)
{
	// 모든 상태 노드에 넘긴다. 클립 노드는 여기서 AnimInstance 주소와 첫 PlaybackId를 받는다.
	// 시작 상태만이 아니라 전부: 언제 그 상태로 들어갈지 모르니까.
	for (int32 i = 0; i < States.Num(); ++i)
		States[i].Node.Initialize(Instance);

	CurrentState = States.Num() > 0 ? 0 : -1;
	ElapsedTime = 0.0f;

	// 첫 프레임엔 섞을 사진이 없다
	BlendDuration = 0.0f;
	BlendElapsedTime = 0.0f;
	LastOutputPose = FLocalPose();
	SnapshotPose = FLocalPose();
}

void FAnimNode_StateMachine::Reset()
{
	// 이 상태머신이 바깥 상태머신의 한 상태로 들어 있을 때, 바깥이 그 상태로 들어오며 부른다.
	if (States.Num() == 0)
	{
		CurrentState = -1;
		return;
	}

	CurrentState = 0;
	ElapsedTime = 0.0f;

	// 섞기는 바깥이 한다. 안쪽은 지난번 사진 없이 새로 시작한다.
	BlendDuration = 0.0f;
	BlendElapsedTime = 0.0f;
	LastOutputPose = FLocalPose();

	// 다른 상태는 들어갈 때 SetState가 Reset하니 시작 상태만
	States[0].Node.Reset();
}

bool FAnimNode_StateMachine::AddTransition(FName From, FName To, FTransitionCondition Condition, float BlendSeconds)
{
	const int32 FromIndex = FindStateIndex(From);
	const int32 ToIndex = FindStateIndex(To);
	if (FromIndex == -1 || ToIndex == -1 || !Condition) // 오타 이름, 빈 조건은 여기서 거른다
		return false;

	FStateTransition NewTransition;
	NewTransition.Condition = std::move(Condition);
	NewTransition.TargetState = ToIndex;
	NewTransition.BlendSeconds = BlendSeconds;

	States[FromIndex].Transitions.Add(std::move(NewTransition)); // 부른 순서 = 우선순위
	return true;
}

bool FAnimNode_StateMachine::AddAutoTransition(FName From, FName To, float BlendSeconds)
{
	const int32 FromIndex = FindStateIndex(From);
	const int32 ToIndex = FindStateIndex(To);
	if (FromIndex == -1 || ToIndex == -1)
		return false;

	// 클립 재생 노드가 아닌 상태에는 "클립 끝"이 없다. 영원히 안 열릴 출구를 미리 막는다.
	if (States[FromIndex].AssetPlayer == nullptr)
		return false;

	FStateTransition NewTransition;
	NewTransition.bAutoFinish = true;
	NewTransition.TargetState = ToIndex;
	NewTransition.BlendSeconds = BlendSeconds;

	States[FromIndex].Transitions.Add(std::move(NewTransition));
	return true;
}

bool FAnimNode_StateMachine::AddAnyTransition(FName To, FTransitionCondition Condition, float BlendSeconds)
{
	const int32 ToIndex = FindStateIndex(To);
	if (ToIndex == -1 || !Condition)
		return false;

	FStateTransition NewTransition;
	NewTransition.Condition = std::move(Condition);
	NewTransition.TargetState = ToIndex;
	NewTransition.BlendSeconds = BlendSeconds;

	AnyTransitions.Add(std::move(NewTransition));
	return true;
}