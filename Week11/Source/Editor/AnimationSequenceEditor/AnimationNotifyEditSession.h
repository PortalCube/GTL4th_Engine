#pragma once

#include "Core/EngineString.h"
#include "Containers/Set.h"

// 에디터 실행 중 자산별 미저장 변경을 공유함.
class FAnimationNotifyEditSession
{
public:
	bool IsDirty(const FString& AssetPath) const;
	void MarkDirty(const FString& AssetPath);

	// 파일 저장이 성공한 뒤에만 호출함.
	void MarkSaved(const FString& AssetPath);

private:
	TSet<FString> DirtyAssetPaths;
};

// 모든 Sequence Viewer가 같은 기록을 사용함.
extern FAnimationNotifyEditSession GAnimationNotifyEditSession;
