#include "EnginePCH.h"
#include "StaticMeshBake.h"

#include "Serialization/BinaryAssetArchive.h"
#include "Serialization/FileArchive.h"
#include <type_traits>

#include "Render/StaticMeshData.h"
#include "Core/EngineLog.h"
#include "Serialization/SerializationUtils.h"

static_assert(sizeof(FVertex) == 64);

// 바이트 그대로 읽고 쓰는 타입. 복사 생성자를 직접 작성하면 여기서 컴파일 오류가 난다
static_assert(std::is_trivially_copyable_v<FVertex>);
static_assert(std::is_trivially_copyable_v<FStaticMeshSection>);
static_assert(std::is_trivially_copyable_v<FVector4>);
static_assert(std::is_trivially_copyable_v<FBox>);

static_assert(std::is_trivially_copyable_v<FLODSourceVertex>);

namespace
{
	// FStaticMeshData, FVertex, FStaticMeshSection, FStaticMaterialSlot 구조가 바뀌면 올린다
	constexpr uint32 BakeVersion{ 5 };

	struct FBakeHeader
	{
		// 'S'taic 'M'esh 'B'a'K'e
		uint32 Magic = SerializationUtils::MakeMagicNumber("SMBK");
		uint32 Version = BakeVersion;
	};

}

TUniquePtr<FStaticMeshData> FStaticMeshBake::ReadBaked(const FString& BinPath)
{
	FFileArchive File(BinPath, EFileArchiveMode::Read);
	if (File.IsError())
	{
		return nullptr;   // .bin이 없음 (처음 로드)
	}

	FBinaryAssetArchive In(File);
	TUniquePtr<FStaticMeshData> Data = MakeUnique<FStaticMeshData>();
	constexpr uint32 MaxCount = 1000000;

	// 우리 형식이 맞는지, 같은 구조로 저장했는지 확인
	FBakeHeader Header;
	const FBakeHeader Expected;
	if (!In.Pod(Header) ||
		Header.Magic != Expected.Magic ||
		Header.Version != Expected.Version)
	{
		HTR_LOG(Warning, "[BAKE] {}: invalid header or version, re-cooking", BinPath);
		return nullptr;
	}

	if (!In.Array(Data->Vertices, MaxCount) ||
		!In.Array(Data->LODSourceVertices, MaxCount) ||
		!In.Array(Data->Indices, MaxCount) ||
		!In.Array(Data->Sections, MaxCount))
	{
		return nullptr;
	}

	uint32 MaterialSlotsNum = 0;
	if (!In.Count(MaterialSlotsNum, 3 * sizeof(uint32) + sizeof(FVector4)))
	{
		return nullptr;
	}

	for (uint32 i = 0; i < MaterialSlotsNum; ++i)
	{
		FStaticMaterialSlot Slot{};
		if (!In.String(Slot.Name, 4096) || !In.Pod(Slot.BaseColor) || !In.String(Slot.DiffuseTexturePath, 4096) || !In.String(Slot.NormalTexturePath, 4096)) {
			return nullptr;
		}
		Data->MaterialSlots.Add(std::move(Slot));
	}

	// AABB
	if (!In.Pod(Data->AABB))
	{
		return nullptr;
	}

	// 바이트 수는 맞아도 내용이 깨졌을 수 있으므로 GPU에 올리기 전에 검사
	FString Error;
	if (!Data->Validate(Error))
	{
		HTR_LOG(Warning, "[BAKE] {}: {}, re-cooking", BinPath, Error);
		return nullptr;
	}

	HTR_LOG(Info, "[BAKE] {}: loaded", BinPath);
	return Data;
}

void FStaticMeshBake::WriteBaked(const FString& BinPath, const FStaticMeshData& Data)
{
	FFileArchive File(BinPath, EFileArchiveMode::Write);
	if (File.IsError())
	{
		HTR_LOG(Warning, "[BAKE] {}: cannot open for writing", BinPath);
		return;
	}

	FBinaryAssetArchive Out(File);
	Out.Pod(FBakeHeader());
	Out.Array(Data.Vertices);
	Out.Array(Data.LODSourceVertices);
	Out.Array(Data.Indices);
	Out.Array(Data.Sections);

	// MaterialSlots
	Out.Scalar(static_cast<uint32>(Data.MaterialSlots.Num()));
	for (const auto& Slot : Data.MaterialSlots)
	{
		Out.String(Slot.Name, 4096);
		Out.Pod(Slot.BaseColor);
		Out.String(Slot.DiffuseTexturePath, 4096);
		Out.String(Slot.NormalTexturePath, 4096);
	}

	// AABB
	Out.Pod(Data.AABB);

	// 스트림은 한 번 실패하면 상태가 유지되므로 마지막에 한 번만 확인
	if (!File.Close())
	{
		HTR_LOG(Warning, "[BAKE] {}: write failed", BinPath);
	}
}
