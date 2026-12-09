#pragma once

#include "Asset/RenderAsset.h"

#include "AnimationAsset.generated.h"

class USkeleton;

UCLASS()
class UAnimationAsset : public URenderAsset
{
	GENERATED_BODY();

private:

	USkeleton* Skeleton = nullptr; // 비소유 참조. Skeleton은 AssetManager가 공유 관리합니다. 재생 중에는 변경하지 않습니다.

public:
	USkeleton* GetSkeleton() const;
	bool SetSkeleton(USkeleton* InSkeleton, FString& OutError);
};
