#pragma once

#include "Core/EngineString.h"

class USkeleton;
class UAnimSequence;
class UBlendSpace1D;

// 필드별 직렬화를 사용하며, 로드는 임시 데이터 전체 검증 후 기존 자산에 반영합니다.

class FAnimationAssetIO
{
public:
	static bool IsAssetReference(const FString& Path, const char* ExpectedExtension);
	static bool LoadSkeleton(const FString& Path, USkeleton& OutAsset, FString& OutError);
	static bool SaveSkeleton(const FString& Path, const USkeleton& Asset, FString& OutError);
	static bool LoadSequence(const FString& Path, UAnimSequence& OutAsset, FString& OutError);
	static bool SaveSequence(const FString& Path, const UAnimSequence& Asset, FString& OutError);
	static bool LoadBlendSpace(const FString& Path, UBlendSpace1D& OutAsset, FString& OutError);
	static bool SaveBlendSpace(const FString& Path, const UBlendSpace1D& Asset, FString& OutError);
};
