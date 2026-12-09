#include "EnginePCH.h"
#include "AnimNodeBase.h"
#include "Animation/AnimInstance.h"

// ===================== FAnimationUpdateContext =====================

FAnimationUpdateContext FAnimationUpdateContext::FractionalWeight(float Weight) const
{
	FAnimationUpdateContext Result = *this;
	Result.FinalBlendWeight *= Weight;
	return Result;
}

FAnimationUpdateContext FAnimationUpdateContext::WithoutNotifies() const
{
	FAnimationUpdateContext Result = *this;
	Result.bGenerateNotifies = false;
	return Result;
}

// ===================== FPoseContext =====================

FPoseContext::FPoseContext(UAnimInstance* InAnimInstance)
	: AnimInstance(InAnimInstance)
{
	// 블렌드 노드가 임시 컨텍스트를 자주 만들므로 생성 시 본 배열을 채우지 않는다.
	// 바인드 포즈가 필요하면 ResetToRefPose를 명시적으로 호출한다.
}

void FPoseContext::ResetToRefPose()
{
	const USkeletalMesh* Mesh = AnimInstance ? AnimInstance->GetSkeletalMesh() : nullptr;
	if (Mesh)
	{
		Pose.ResetToRefPose(*Mesh);
		return;
	}

	Pose.Skeleton = nullptr;
	Pose.LocalTransforms.Reset();
}

// ===================== FAnimNode_Base =====================

void FAnimNode_Base::Initialize(UAnimInstance& Instance)
{
}

void FAnimNode_Base::Reset()
{
}

// ===================== FPoseLink =====================

void FPoseLink::Initialize(UAnimInstance& Instance)
{
	if (LinkedNode)
	{
		LinkedNode->Initialize(Instance);
	}
}

void FPoseLink::Reset()
{
	if (LinkedNode)
	{
		LinkedNode->Reset();
	}
}

void FPoseLink::Update(const FAnimationUpdateContext& Context)
{
	if (LinkedNode)
	{
		LinkedNode->Update(Context);
	}
}

void FPoseLink::Evaluate(FPoseContext& Output)
{
	if (LinkedNode)
	{
		LinkedNode->Evaluate(Output);
		return;
	}

	Output.ResetToRefPose();
}
