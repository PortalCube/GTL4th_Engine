#pragma once

#include <fbxsdk.h>
#include "Animation/AnimDataModel.h"
#include "Core/EngineString.h"
#include "Render/SkeletalMeshData.h"
#include "Asset/FbxImporter/FbxMeshBake.h"
#include <memory>

// SDK 타입을 포함하지 않는 애니메이션 임포트 옵션입니다.
struct FFbxAnimationImportOptions
{
	USkeleton* TargetSkeleton = nullptr;
	FFrameRate BakeRate{ 30, 1 };
	FFbxImportOffset Offset;
};

struct FFbxImportResult
{
	TArray<FString> Paths;
	TArray<FString> Warnings;
	bool bSkipped = false;
};

struct FFbxImportFiles;

enum EFbxPreviewOutput : uint32
{
	FbxPreviewStatic = 1,
	FbxPreviewSkeletal = 2,
	FbxPreviewAnimation = 4,
};

struct FFbxImportPreviewRow
{
	FString Type;
	FString SourceName;
	FString Name;
	FString Path;
	uint32 Outputs = 0;
	bool bExists = false;
};

struct FFbxImportPreview
{
	FFbxImportPreview();
	~FFbxImportPreview();
	FFbxImportPreview(FFbxImportPreview&&) noexcept;
	FFbxImportPreview& operator=(FFbxImportPreview&&) noexcept;

	TArray<FFbxImportPreviewRow> Rows;
	TArray<FString> Warnings;
	uint32 AvailableOutputs = 0;
	uint32 SelectedOutputs = 0;

	bool IsReady() const { return Files != nullptr; }

private:
	friend class FFbxImporter;
	std::unique_ptr<FFbxImportFiles> Files;
};

// Import 중에만 사용하는 Node별 자료. SDK 포인터는 최종 엔진 출력에 넘기지 않는다.
struct FFbxMeshNodeData
{
	FbxNode* Node = nullptr;
	bool bHasSkin = false;
	int32 RigidBoneIndex = -1; // Skin 없는 Mesh가 선택된 Bone 계층에 속하면 자기 Node의 Bone 번호
	FStaticMeshData Geometry;
	TArray<int32> ControlPointIndices; // Geometry.Vertices와 같은 순서/길이
};

// Manager와 Scene의 수명을 관리하며 한 번에 FBX 파일 하나를 보관한다.
class FFbxImporter
{
public:
	FFbxImporter() = default;
	~FFbxImporter();
	FFbxImporter(const FFbxImporter&) = delete;
	FFbxImporter& operator=(const FFbxImporter&) = delete;

	// 이전 Scene을 닫고 새 파일을 읽는다. 실패하면 닫힌 상태와 오류를 반환한다.
	// 추출 폴더를 지정하면 Embedded Texture를 추출한다. 폴더는 호출자가 소유하며 Texture 복사가 끝난 뒤 정리한다.
	bool Open(const FString& Path, FString& OutError, const FString& ExtractionFolder = {});
	void Close();

	// 원본 레이어를 평가한 뒤 엔진 축/단위로 변환하여 애니메이션을 추출합니다.
	bool ReadAnimationData(const FFbxAnimationImportOptions& Options,
		TArray<FAnimSequenceData>& OutClips, TArray<FString>& OutClipNames,
		TArray<FString>& OutWarnings, FString& OutError, float TargetSkeletonImportScale = 1.0f);

	// 비소유 참조. 다음 Open/Close 또는 이 객체의 소멸 전까지만 유효하다.
	FbxScene* GetScene() const { return Scene; }
	// 열린 Scene의 축/단위를 맞추고 Node별 자료를 생성한다. 실패하면 Node 결과는 비운다.
	bool ReadMeshData(TArray<FString>& OutWarnings, FString& OutError);
	// 참조는 다음 ReadMeshData/Open/Close/소멸 전까지만 유효하다.
	const TArray<FFbxMeshNodeData>& GetMeshNodes() const { return MeshNodes; }
	// Import Static용: Skin 유무와 관계없이 모든 Node를 하나로 합친다.
	void BuildStaticMesh(FStaticMeshData& OutData) const;
	// ReadMeshData 성공 후 호출한다. Bone 계층/Bind와 rigid의 Bind 기준 Geometry를 만들며 Weight는 만들지 않는다.
	bool ReadSkeletonData(TArray<FString>& OutWarnings, FString& OutError);
	// 다음 Skeleton/Mesh 재추출, Open/Close/소멸 전까지만 유효하다.
	const TArray<FBoneInfo>& GetBones() const { return Bones; }
	// ReadSkeletonData 성공 후 호출한다. SDK 수명과 독립적인 Geometry/Weight/Bone 출력을 만든다.
	bool BuildSkeletalMesh(FSkeletalMeshData& OutData, TArray<FString>& OutWarnings, FString& OutError) const;
	// Assets/FBX에 저장한 뒤 미로드 Asset을 등록한다. 이미 로드된 객체는 유지한다.
	static bool ImportToAssets(const FString& Path, EFbxImportMode Mode, FFbxImportResult& OutResult, FString& OutError,
		const FFbxImportOffset& Offset = {});

	static bool ImportAnimationsToAssets(const FString& Path, const FFbxAnimationImportOptions& Options,
		FFbxImportResult& OutResult, FString& OutError);

	// 원본 Scene을 유지하며 출력 목록만 수집합니다. 변환과 저장은 SaveImport에서 수행합니다.
	static bool PrepareImport(const FString& Path, FFbxImportPreview& OutPreview, FString& OutError);
	static bool ValidateImport(FFbxImportPreview& Preview, bool bReplaceExisting, FString& OutError);
	static bool SaveImport(FFbxImportPreview& Preview, bool bReplaceExisting, const FString& SkeletonOverride,
		const FFbxImportOffset& Offset, FString& OutError);

private:
	static bool ImportMesh(const FString& Path, EFbxImportMode Mode, FFbxImportResult& OutResult,
		FString& OutError, const FFbxImportOffset& Offset, FFbxImportPreview* Preview, FFbxImporter* OpenedImporter = nullptr);
	static bool ImportAnimations(const FString& Path, const FFbxAnimationImportOptions& Options,
		FFbxImportResult& OutResult, FString& OutError, FFbxImportPreview* Preview, FFbxImporter* OpenedImporter = nullptr);
	static bool SavePreparedImport(FFbxImportPreview& Preview, bool bReplaceExisting, FString& OutError);
	bool PrepareScene(FString& OutError);
	bool ReadBoneHierarchy(bool bAllowUnskinned, TArray<FBoneInfo>& ResultBones,
		TMap<FbxNode*, int32>& ResultIndices, TArray<FbxAMatrix>& BindGlobals,
		TArray<FString>& OutWarnings, FString& OutError);
	void ClearSkeletonData();
	FbxManager* Manager = nullptr;
	FbxScene* Scene = nullptr;
	bool bScenePrepared = false;
	FbxAMatrix SceneOffset;
	FString SourcePath;			// 원본 FBX 파일 경로 문자열
	TArray<FFbxMeshNodeData> MeshNodes;
	bool bIsBlender = false;	// Armature 예외 처리용
	TArray<FBoneInfo> Bones;
	TMap<FbxNode*, int32> BoneIndices; // Import 중 SDK Node를 출력 Bone 번호로 연결
	TMap<FbxNode*, FFbxMeshNodeData> RigidBindMeshes; // Skeleton과 함께 비우며, 현재 Global 기준 MeshNodes는 유지한다.
};
