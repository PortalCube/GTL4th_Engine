#include "EnginePCH.h"
#include "SkeletalMeshActor.h"
#include "Asset/AssetManager.h"

ASkeletalMeshActor::ASkeletalMeshActor()
{
	SkeletalMeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>("USkeletalMeshComponent");
	SkeletalMeshComponent->SetupAttachment(GetRootComponent());

	SkeletalMeshComponent->SetSkeletalMesh(UAssetManager::GetAssetByPath<USkeletalMesh>(
		"Assets/FBX/Default_SkeletalMesh/Default_SkeletalMesh.fbx.bin"));
}
