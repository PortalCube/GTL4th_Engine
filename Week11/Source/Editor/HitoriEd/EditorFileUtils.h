#pragma once

#include "Engine/World.h"

enum class EFbxImportMode : uint32;
struct FFbxImportOffset;

class FEditorFileUtils
{
public:
	static bool NewScene(UWorld* World);
	static bool SaveScene(UWorld* World);
	static bool SaveSceneAs(UWorld* World);
	static bool LoadScene(UWorld* World);
	static bool LoadScene(UWorld* World, const FString& Path);
	static bool OpenFbxFileDialog(FString& OutPath);
	static void ImportFbx(const FString& Path, EFbxImportMode Mode, const FFbxImportOffset& Offset);
	static bool OpenSkeletonFileDialog(FString& OutPath);
	static void ImportFbxAnimation(const FString& Path, const FString& SkeletonOverride, const FFbxImportOffset& Offset);

	static FString CurrentScenePath;
private:
	static FString OpenSaveSceneDialog();
	static FString OpenLoadSceneDialog();

};

