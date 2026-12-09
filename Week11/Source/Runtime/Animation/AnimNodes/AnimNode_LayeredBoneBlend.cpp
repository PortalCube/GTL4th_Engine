#include "EnginePCH.h"
#include "AnimNode_LayeredBoneBlend.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimationRuntime.h"
#include "Animation/Skeleton.h"

namespace
{
	// 이 값 이하의 가중치는 0으로 본다 (TwoWayBlend와 같은 기준)
	constexpr float ZeroAnimWeightThreshold = 1.e-5f;

	float SanitizeAlpha(float InAlpha)
	{
		// NaN은 Base 쪽으로 보낸다
		if (!(InAlpha == InAlpha))
		{
			return 0.0f;
		}
		return FMath::Clamp(InAlpha, 0.0f, 1.0f);
	}
}

void FAnimNode_LayeredBoneBlend::SetBranchBone(const FString& InBoneName, int32 InBlendDepth)
{
	BranchBoneName = InBoneName;
	BlendDepth = FMath::Max(InBlendDepth, 0);
	bWeightsDirty = true;
}

void FAnimNode_LayeredBoneBlend::Initialize(UAnimInstance& Instance)
{
	FAnimNode_Base::Initialize(Instance);

	BasePose.Initialize(Instance);
	BlendPose.Initialize(Instance);
	InternalAlpha = SanitizeAlpha(Alpha);

	// 메시 Skeleton 기준으로 미리 만들어 둔다. 메시가 없으면 첫 Evaluate에서 포즈의 Skeleton으로 만든다
	bWeightsDirty = true;
	RebuildBoneWeights(Instance.GetSkeleton());
}

void FAnimNode_LayeredBoneBlend::Reset()
{
	BasePose.Reset();
	BlendPose.Reset();
	InternalAlpha = SanitizeAlpha(Alpha);
}

void FAnimNode_LayeredBoneBlend::RebuildBoneWeights(const USkeleton* Skeleton)
{
	if (!Skeleton)
	{
		return;
	}
	const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
	const int32 NumBones = Reference.BoneInfo.Num();
	if (!bWeightsDirty && BoneWeights.Num() == NumBones)
	{
		return;   // 이름이 다른 Skeleton이어도 본 구조가 같으면 그대로 쓴다
	}

	BoneWeights.Init(0.0f, static_cast<uint32>(NumBones));
	RootBoneWeight = 0.0f;
	bWeightsDirty = false;

	// 메시 기준 회전 계산용: 부모 인덱스와, 부모가 자식보다 먼저 오는 순서 (깊이 오름차순)
	ParentIndices.SetNum(NumBones);
	TArray<int32> Depths;
	Depths.Init(0, static_cast<uint32>(NumBones));
	int32 MaxDepth = 0;
	for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
	{
		ParentIndices[BoneIndex] = Reference.BoneInfo[BoneIndex].ParentIndex;
		int32 Depth = 0;
		for (int32 Current = ParentIndices[BoneIndex]; Current != INDEX_NONE && Depth <= NumBones; Current = Reference.BoneInfo[Current].ParentIndex)
			++Depth;
		Depths[BoneIndex] = Depth;
		MaxDepth = FMath::Max(MaxDepth, Depth);
	}
	ParentFirstOrder.Reset();
	for (int32 Depth = 0; Depth <= MaxDepth; ++Depth)
		for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
			if (Depths[BoneIndex] == Depth)
				ParentFirstOrder.Add(BoneIndex);

	const int32 BranchIndex = BranchBoneName.empty() ? INDEX_NONE : Reference.FindBoneIndex(BranchBoneName);
	if (BranchIndex == INDEX_NONE)
	{
		if (!BranchBoneName.empty())
		{
			HTR_LOG(Warning, "[LayeredBoneBlend] 분기 본을 찾을 수 없습니다: {} (BlendPose가 적용되지 않습니다)", BranchBoneName);
		}
		return;
	}

	// 각 본에서 부모를 따라 올라가며 분기 본까지의 깊이를 잰다. 분기 본의 자손이 아니면 0
	for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
	{
		int32 Depth = 0;
		int32 Current = BoneIndex;
		while (Current != INDEX_NONE && Current != BranchIndex)
		{
			Current = Reference.BoneInfo[Current].ParentIndex;
			++Depth;
			if (Depth > NumBones) { Current = INDEX_NONE; break; } // 잘못된 계층(순환) 방어
		}
		if (Current != BranchIndex)
		{
			continue;
		}
		BoneWeights[BoneIndex] = BlendDepth <= 0
			? 1.0f
			: FMath::Min(1.0f, static_cast<float>(Depth + 1) / static_cast<float>(BlendDepth));
	}

	for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
	{
		if (Reference.BoneInfo[BoneIndex].ParentIndex == INDEX_NONE)
		{
			RootBoneWeight = BoneWeights[BoneIndex];
			break;
		}
	}
}

void FAnimNode_LayeredBoneBlend::Update(const FAnimationUpdateContext& Context)
{
	InternalAlpha = SanitizeAlpha(Alpha);

	// Base는 항상 전체 가중치로 진행한다 (블렌드되지 않는 하체가 Base 그대로이므로)
	BasePose.Update(Context);

	if (InternalAlpha <= ZeroAnimWeightThreshold)
	{
		return;   // 레이어가 꺼져 있으면 Blend는 시간도 진행하지 않는다 (Notify 없음)
	}

	FAnimationUpdateContext BlendContext = Context.FractionalWeight(InternalAlpha);

	// Root Motion은 루트 본이 레이어에 들어갈 때만 Blend 쪽에서 뽑는다.
	// 상체 레이어처럼 루트가 빠져 있으면 Blend 클립이 루트를 움직여도 캐릭터 이동에 섞이지 않는다
	if (RootBoneWeight <= ZeroAnimWeightThreshold)
	{
		BlendContext.bExtractRootMotion = false;
	}
	BlendPose.Update(BlendContext);
}

void FAnimNode_LayeredBoneBlend::Evaluate(FPoseContext& Output)
{
	BasePose.Evaluate(Output);
	if (InternalAlpha <= ZeroAnimWeightThreshold || !Output.Pose.Skeleton)
	{
		return;
	}

	// 메시 없이 초기화된 경우 등: 포즈의 Skeleton으로 가중치를 만든다 (결과가 같아 여러 번 불려도 안전)
	if (BoneWeights.Num() != Output.Pose.LocalTransforms.Num())
	{
		bWeightsDirty = true;
		RebuildBoneWeights(Output.Pose.Skeleton);
	}
	if (BoneWeights.Num() != Output.Pose.LocalTransforms.Num())
	{
		return;
	}

	FPoseContext BlendContext(Output.AnimInstance);
	BlendPose.Evaluate(BlendContext);
	const TArray<FAnimBoneTransform>& BlendTransforms = BlendContext.Pose.LocalTransforms;
	if (!BlendContext.Pose.Skeleton || BlendTransforms.Num() != Output.Pose.LocalTransforms.Num())
	{
		return;   // 구조가 다른 포즈는 섞지 않고 Base를 그대로 쓴다
	}

	if (bMeshSpaceRotationBlend && ParentFirstOrder.Num() == BoneWeights.Num())
	{
		BlendInMeshSpace(Output.Pose, BlendTransforms);
		return;
	}

	for (int32 BoneIndex = 0; BoneIndex < BoneWeights.Num(); ++BoneIndex)
	{
		const float Weight = BoneWeights[BoneIndex] * InternalAlpha;
		if (Weight <= ZeroAnimWeightThreshold)
		{
			continue;
		}
		FAnimBoneTransform& Out = Output.Pose.LocalTransforms[BoneIndex];
		Out = Weight >= 1.0f - ZeroAnimWeightThreshold
			? BlendTransforms[BoneIndex]
			: FAnimationRuntime::BlendTransform(Out, BlendTransforms[BoneIndex], Weight);
	}
}

void FAnimNode_LayeredBoneBlend::BlendInMeshSpace(FLocalPose& Output, const TArray<FAnimBoneTransform>& BlendTransforms) const
{
	// 회전 합성 규칙: 메시 기준 회전 = 부모의 메시 기준 회전 * 로컬 회전
	// (행렬 누적 Local * ParentComponent와 같은 순서. FQuat의 *는 오른쪽을 먼저 적용한다)
	TArray<FAnimBoneTransform>& Local = Output.LocalTransforms;
	const int32 NumBones = Local.Num();

	TArray<FQuat> BaseMesh;     // Base 포즈의 메시 기준 회전
	TArray<FQuat> BlendMesh;    // Blend 포즈의 메시 기준 회전
	TArray<FQuat> ResultMesh;   // 결과 포즈의 메시 기준 회전 (자식의 로컬 회전을 되돌릴 때 쓴다)
	BaseMesh.SetNum(NumBones);
	BlendMesh.SetNum(NumBones);
	ResultMesh.SetNum(NumBones);

	for (int32 BoneIndex : ParentFirstOrder)
	{
		const int32 Parent = ParentIndices[BoneIndex];
		const FQuat BaseParent = Parent != INDEX_NONE ? BaseMesh[Parent] : FQuat::Identity();
		const FQuat BlendParent = Parent != INDEX_NONE ? BlendMesh[Parent] : FQuat::Identity();
		const FQuat ResultParent = Parent != INDEX_NONE ? ResultMesh[Parent] : FQuat::Identity();

		BaseMesh[BoneIndex] = (BaseParent * Local[BoneIndex].Rotation).Normalized();
		BlendMesh[BoneIndex] = (BlendParent * BlendTransforms[BoneIndex].Rotation).Normalized();

		const float Weight = BoneWeights[BoneIndex] * InternalAlpha;
		if (Weight <= ZeroAnimWeightThreshold)
		{
			// 레이어 밖의 본: 로컬은 Base 그대로. 부모가 바뀌지 않으므로 메시 기준 회전도 Base와 같다
			ResultMesh[BoneIndex] = (ResultParent * Local[BoneIndex].Rotation).Normalized();
			continue;
		}

		// 메시 기준으로 섞은 회전을, 결과 포즈의 부모 기준 로컬 회전으로 되돌린다
		const FQuat TargetMesh = Weight >= 1.0f - ZeroAnimWeightThreshold
			? BlendMesh[BoneIndex]
			: FMath::Slerp(BaseMesh[BoneIndex], BlendMesh[BoneIndex], Weight).Normalized();
		ResultMesh[BoneIndex] = TargetMesh;

		FAnimBoneTransform& Out = Local[BoneIndex];
		const FAnimBoneTransform& In = BlendTransforms[BoneIndex];
		Out.Translation = Out.Translation + (In.Translation - Out.Translation) * Weight;
		Out.Scale3D = Out.Scale3D + (In.Scale3D - Out.Scale3D) * Weight;
		Out.Rotation = (ResultParent.UnitInverse() * TargetMesh).Normalized();
	}
}
