#include "EnginePCH.h"
#include "SkinnedMeshComponent.h"
#include "Animation/Skeleton.h"
#include "Render/SkeletalMeshObject.h"
#include "Engine/SkeletalMeshSceneProxy.h"
#include "Engine/Scene.h"
#include "Collision/Ray.h"

#include "UObject/UObjectIterator.h"
#include "Core/Stats/SkinningStats.h"

#include <cfloat>

namespace
{
	TUniquePtr<FSkeletalMeshObject> MakeMeshObject(USkeletalMesh* Mesh)
	{
		if (USkinnedMeshComponent::bUseGPUSkinning)
		{
			TUniquePtr<FSkeletalMeshObjectGPUSkin> GPUObject = MakeUnique<FSkeletalMeshObjectGPUSkin>(Mesh);
			if (GPUObject->IsValid())
				return GPUObject;
			HTR_LOG(Warning, "GPU skinning unavailable; falling back to CPU skinning.");
		}
		return MakeUnique<FSkeletalMeshObjectCPUSkin>(Mesh);
	}
}

USkinnedMeshComponent::USkinnedMeshComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

USkinnedMeshComponent::~USkinnedMeshComponent()
{
}

void USkinnedMeshComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	if (bBoneTransformsDirty)
		UpdateBoneTransformsNow();
}

void USkinnedMeshComponent::SetSkeletalMesh(USkeletalMesh* InMesh)
{
	if (SkeletalMesh == InMesh) return;

	SkeletalMesh = InMesh;
	
	ClearOverrideMaterials();
	RecreateMeshObject();
}

FPrimitiveSceneProxy* USkinnedMeshComponent::CreateSceneProxy()
{
	return new FSkeletalMeshSceneProxy(this);
}

FBox USkinnedMeshComponent::CalcLocalBounds() const
{
	return MeshObject ? MeshObject->GetBounds() : Super::CalcLocalBounds();
}

int32 USkinnedMeshComponent::GetNumMaterials() const
{
	return SkeletalMesh ? static_cast<int32>(SkeletalMesh->GetMaterialSlots().Num()) : 0;
}

FString USkinnedMeshComponent::GetMaterialSlotName(int32 SlotIndex) const
{
	if (!SkeletalMesh || SlotIndex < 0 || SlotIndex >= GetNumMaterials())
		return FString();
	return SkeletalMesh->GetMaterialSlots()[SlotIndex].Name;
}

UMaterial* USkinnedMeshComponent::GetDefaultMaterial(int32 SlotIndex) const
{
	return SkeletalMesh ? SkeletalMesh->GetMaterial(static_cast<uint32>(SlotIndex)) : nullptr;
}

bool USkinnedMeshComponent::LineTraceComponentLocal(const FRay& LocalRay, float& OutT)
{
	const TArray<FVertex>* Vertices = MeshObject ? MeshObject->GetCPUSkinnedVertices() : nullptr;
	if (!Vertices || !SkeletalMesh) return false;

	const TArray<uint32>& Indices = SkeletalMesh->GetRenderData().LODRenderData[0].Indices;
	bool bHit = false;
	for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
	{
		float T = FLT_MAX;
		if (RayIntersectsTriangle(LocalRay, (*Vertices)[Indices[I]].Position,
			(*Vertices)[Indices[I + 1]].Position, (*Vertices)[Indices[I + 2]].Position, T) && T < OutT)
		{
			OutT = T;
			bHit = true;
		}
	}
	return bHit;
}

void USkinnedMeshComponent::UpdateBoneTransformsNow()
{
	bBoneTransformsDirty = false;
	if (!SkeletalMesh || !MeshObject) return;
	RefreshBoneTransforms();
	SendRenderDynamicData();
}

void USkinnedMeshComponent::RefreshBoneTransforms()
{
	ComponentSpaceTransforms = SkeletalMesh->GetReferenceSkeleton().ComponentBind;
}

void USkinnedMeshComponent::SendRenderDynamicData()
{
	MeshObject->Update(ComponentSpaceTransforms);
	if (MeshObject->UpdateBounds())
		OnTransformDirty();
	else if (FPrimitiveSceneProxy* Proxy = GetSceneProxy())
	{
		if (Proxy->GetScene() && Proxy->bCastsShadow)
		{
			Proxy->GetScene()->InvalidateShadowsInBounds(Proxy->GetBounds());
		}
	}
}

void USkinnedMeshComponent::RecreateMeshObject()
{
	const bool bValid = SkeletalMesh && !SkeletalMesh->GetRenderData().LODRenderData.IsEmpty();
	MeshObject = bValid ? MakeMeshObject(SkeletalMesh) : nullptr;
	ComponentSpaceTransforms.Reset();
	OnSkeletalMeshChanged();
	
	MarkRenderStateDirty();
	OnTransformDirty();
	bBoneTransformsDirty = true;
}

void USkinnedMeshComponent::SetGPUSkinningEnabled(bool bEnabled)
{
	if (bUseGPUSkinning == bEnabled) return;
	bUseGPUSkinning = bEnabled;

	// 월드나 액터 종류에 관계없이 기존 스킨 컴포넌트에 반영한다.
	for (TObjectIterator<USkinnedMeshComponent> Component; Component; ++Component)
		Component->RefreshSkinningMode();

	// 버퍼 생성과 초기 업로드는 정상 프레임 비교에서 제외한다.
	FSkinningStats::DiscardPending();
}

void USkinnedMeshComponent::RefreshSkinningMode()
{
	if (!MeshObject) return;
	MeshObject = MakeMeshObject(SkeletalMesh);
	UpdateBoneTransformsNow();   // 포즈는 그대로 두고 새 MeshObject에 다시 올린다
}

void USkinnedMeshComponent::Serialize(FStructuredArchive::FRecord Record)
{
	Super::Serialize(Record);

	if (Record.GetUnderlyingArchive().IsLoading())
		RecreateMeshObject();
}


