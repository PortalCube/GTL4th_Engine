#include "EnginePCH.h"
#include "Editor/HitoriEd/EditorFileUtils.h"

#include "Core/EngineLog.h"
#include <commdlg.h>
#include "Serialization/JsonArchive.h"
#include "Editor/Asset/FbxImporter/FbxImporter.h"
#include "Animation/AnimationAssetIO.h"
#include "Animation/Skeleton.h"
#include "Asset/AssetManager.h"
 
FString FEditorFileUtils::CurrentScenePath = "";

namespace
{
	std::filesystem::path PickImportFile(const wchar_t* Filter, const wchar_t* Title)
	{
		wchar_t FilePath[32768] = {};
		OPENFILENAMEW Dialog = {};
		Dialog.lStructSize = sizeof(Dialog);
		Dialog.hwndOwner = GetActiveWindow();
		Dialog.lpstrFile = FilePath;
		Dialog.nMaxFile = static_cast<DWORD>(std::size(FilePath));
		Dialog.lpstrFilter = Filter;
		Dialog.lpstrTitle = Title;
		Dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
		if (GetOpenFileNameW(&Dialog)) return std::filesystem::path(FilePath);

		const DWORD Error = CommDlgExtendedError();
		if (Error != 0) HTR_LOG(Error, "FBX file dialog failed: {}", Error);
		return {};
	}

	FString ImportPathUtf8(const std::filesystem::path& Path)
	{
		const auto Utf8 = Path.generic_u8string();
		return FString(Utf8.begin(), Utf8.end());
	}

	void ReportFbxImportError(const FString& Error)
	{
		HTR_LOG(Error, "FBX Import failed: {}", Error);
		std::wstring Message = L"FBX를 가져오지 못했습니다. Output Log에서 오류를 확인하세요.";
		const int Length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Error.c_str(), -1, nullptr, 0);
		if (Length > 1)
		{
			std::wstring Detail(Length, L'\0');
			if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Error.c_str(), -1, Detail.data(), Length))
				Message = L"FBX를 가져오지 못했습니다.\n\n" + std::wstring(Detail.c_str());
		}
		MessageBoxW(GetActiveWindow(), Message.c_str(), L"FBX Import", MB_OK | MB_ICONERROR);
	}
}

bool FEditorFileUtils::OpenFbxFileDialog(FString& OutPath)
{
	const auto Source = PickImportFile(L"FBX Files (*.fbx)\0*.fbx\0", L"Open FBX File");
	if (Source.empty()) return false;

	OutPath = ImportPathUtf8(Source);
	return true;
}

void FEditorFileUtils::ImportFbx(const FString& Path, EFbxImportMode Mode, const FFbxImportOffset& Offset)
{
	FFbxImportResult Result;
	FString Error;
	if (!FFbxImporter::ImportToAssets(Path, Mode, Result, Error, Offset)) ReportFbxImportError(Error);
}

bool FEditorFileUtils::OpenSkeletonFileDialog(FString& OutPath)
{
	const auto Target = PickImportFile(L"Skeleton Files (*.skeleton)\0*.skeleton\0", L"Select Skeleton Override");
	if (Target.empty()) return false;

	std::error_code PathError;
	const FString Key = ImportPathUtf8(std::filesystem::relative(Target, "Assets", PathError));
	if (PathError || !FAnimationAssetIO::IsAssetReference(Key, ".skeleton"))
	{
		ReportFbxImportError("Select a Skeleton inside Assets.");
		return false;
	}

	OutPath = Key;
	return true;
}

void FEditorFileUtils::ImportFbxAnimation(const FString& Path, const FString& SkeletonOverride, const FFbxImportOffset& Offset)
{
	FFbxAnimationImportOptions Options;
	Options.Offset = Offset;
	if (!SkeletonOverride.empty())
	{
		if (!FAnimationAssetIO::IsAssetReference(SkeletonOverride, ".skeleton"))
		{
			ReportFbxImportError("Skeleton Override must be an Assets-relative .skeleton path.");
			return;
		}

		Options.TargetSkeleton = UAssetManager::GetAssetByPath<USkeleton>(SkeletonOverride);
		if (!Options.TargetSkeleton)
		{
			ReportFbxImportError("Cannot load Skeleton Override: " + SkeletonOverride);
			return;
		}
	}

	FFbxImportResult Result;
	FString Error;
	const bool bImported = FFbxImporter::ImportAnimationsToAssets(Path, Options, Result, Error);
	for (const FString& Warning : Result.Warnings) HTR_LOG(Warning, "{}", Warning);
	if (!bImported) ReportFbxImportError(Error);
	else HTR_LOG(Info, "FBX animation import saved {} clips.", Result.Paths.Num());
}

bool FEditorFileUtils::NewScene(UWorld* World)
{
	if (!World)
		return false;

	World->ClearWorld();

	CurrentScenePath.clear();

	return true;
}

bool FEditorFileUtils::SaveScene(UWorld* World)
{
	if (!World)
		return false;

	if (CurrentScenePath.empty())
	{
		return SaveSceneAs(World);
	}

	if (!FJsonArchive::SaveWorld(World, CurrentScenePath))
	{
		HTR_LOG(Error, "Failed to save scene: {}", CurrentScenePath);

		MessageBoxW(
			GetActiveWindow(),
			L"씬을 저장하지 못했습니다.\n경로와 쓰기 권한을 확인하세요.",
			L"저장 실패",
			MB_OK | MB_ICONERROR
		);
		return false;
	}
	HTR_LOG(Info, "Save Scene : {}", CurrentScenePath);

	return true;
}

bool FEditorFileUtils::SaveSceneAs(UWorld* World)
{
	if (!World)
		return false;

	FString FilePath = OpenSaveSceneDialog();

	if (FilePath.empty())
		return false;

	FilePath = std::filesystem::absolute(FilePath).lexically_normal().string();

	if (!FJsonArchive::SaveWorld(World, FilePath))
	{
		HTR_LOG(Error, "Failed to save scene: {}", FilePath);

		MessageBoxW(
			GetActiveWindow(),
			L"씬을 저장하지 못했습니다.\n경로와 쓰기 권한을 확인하세요.",
			L"저장 실패",
			MB_OK | MB_ICONERROR
		);

		return false;
	}

	CurrentScenePath = FilePath;

	HTR_LOG(Info, "Save Scene As : {}", CurrentScenePath);

	return true;
}

bool FEditorFileUtils::LoadScene(UWorld* World)
{
	if (!World)
		return false;

	FString FilePath = OpenLoadSceneDialog();

	// 파일 선택 취소
	if (FilePath.empty())
		return false;

	return LoadScene(World, FilePath);
}

bool FEditorFileUtils::LoadScene(UWorld* World, const FString& Path)
{
	if (!World || Path.empty())
		return false;

	const FString FilePath = std::filesystem::absolute(Path).lexically_normal().string();

	if (!FJsonArchive::LoadWorld(World, FilePath))
		return false;

	// 이제 이 파일이 현재 Scene
	CurrentScenePath = FilePath;

	HTR_LOG(Info, "Load Scene : {}", CurrentScenePath);

	return true;
}

FString FEditorFileUtils::OpenSaveSceneDialog()
{
	char FilePath[MAX_PATH] = {};

	OPENFILENAMEA ofn = {};
	ofn.lStructSize = sizeof(OPENFILENAMEA);
	ofn.hwndOwner = nullptr;
	ofn.lpstrFile = FilePath;
	ofn.nMaxFile = MAX_PATH;

	ofn.lpstrFilter = "Scene Files (*.scene)\0*.scene\0";
	ofn.lpstrDefExt = "scene";
	ofn.lpstrInitialDir = "Scene/";

	ofn.Flags =
		OFN_PATHMUSTEXIST |
		OFN_OVERWRITEPROMPT |
		OFN_NOCHANGEDIR;

	if (GetSaveFileNameA(&ofn))
	{
		return FString(FilePath);
	}

	return FString();
}

FString FEditorFileUtils::OpenLoadSceneDialog()
{
	char FilePath[MAX_PATH] = {};

	OPENFILENAMEA ofn = {};
	ofn.lStructSize = sizeof(OPENFILENAMEA);
	ofn.hwndOwner = nullptr;

	ofn.lpstrFile = FilePath;
	ofn.nMaxFile = MAX_PATH;

	ofn.lpstrFilter =
		"Scene Files (*.scene)\0*.scene\0"
		"All Files (*.*)\0*.*\0";

	ofn.lpstrDefExt = "scene";
	ofn.lpstrInitialDir = "Scene/";

	ofn.Flags =
		OFN_FILEMUSTEXIST |
		OFN_PATHMUSTEXIST |
		OFN_NOCHANGEDIR;

	if (GetOpenFileNameA(&ofn))
	{
		return FString(FilePath);
	}

	return FString();
}


