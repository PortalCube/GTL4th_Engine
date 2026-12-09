#include "EnginePCH.h"
#include "AnimationNotifyEditSession.h"

#include "Asset/AssetUtils.h"

FAnimationNotifyEditSession GAnimationNotifyEditSession;

bool FAnimationNotifyEditSession::IsDirty(const FString& AssetPath) const
{
	const FString AssetKey = FAssetUtils::GetAssetKey(AssetPath);
	return !AssetKey.empty() && DirtyAssetPaths.Contains(AssetKey);
}

void FAnimationNotifyEditSession::MarkDirty(const FString& AssetPath)
{
	// 엔진의 정규화된 자산 키를 기준으로 기록함.
	const FString AssetKey = FAssetUtils::GetAssetKey(AssetPath);

	if (!AssetKey.empty())
	{
		DirtyAssetPaths.Add(AssetKey);
	}
}

void FAnimationNotifyEditSession::MarkSaved(const FString& AssetPath)
{
	const FString AssetKey = FAssetUtils::GetAssetKey(AssetPath);

	if (!AssetKey.empty())
	{
		DirtyAssetPaths.Remove(AssetKey);
	}
}
