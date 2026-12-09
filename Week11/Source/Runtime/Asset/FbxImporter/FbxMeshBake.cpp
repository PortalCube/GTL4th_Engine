#include "EnginePCH.h"
#include "FbxMeshBake.h"
#include "Animation/AnimationAssetIO.h"
#include "Serialization/SerializationUtils.h"

#include "Serialization/BinaryAssetArchive.h"
#include "Serialization/FileArchive.h"
#include <cstddef>
#include <type_traits>

namespace
{
	constexpr uint32 Magic = SerializationUtils::MakeMagicNumber("HFBX");
	constexpr uint32 Version = 7;
	static_assert(sizeof(FVertex) == 64 && sizeof(FSkinWeight) == 20);
	// 기존 Binary의 Section 배열을 그대로 읽도록 두 타입의 바이트 배치를 고정한다.
	static_assert(std::is_trivially_copyable_v<FSkeletalMeshSection> && std::is_standard_layout_v<FSkeletalMeshSection>);
	static_assert(sizeof(FSkeletalMeshSection) == sizeof(FStaticMeshSection) && sizeof(FSkeletalMeshSection) == 12);
	static_assert(alignof(FSkeletalMeshSection) == alignof(FStaticMeshSection));
	static_assert(offsetof(FSkeletalMeshSection, StartIndex) == offsetof(FStaticMeshSection, StartIndex));
	static_assert(offsetof(FSkeletalMeshSection, IndexCount) == offsetof(FStaticMeshSection, IndexCount));
	static_assert(offsetof(FSkeletalMeshSection, MaterialSlotIndex) == offsetof(FStaticMeshSection, MaterialSlotIndex));

	std::filesystem::path FilePath(const FString& Path)
	{
		return std::filesystem::path(std::u8string(Path.begin(), Path.end()));
	}

	template<typename TSlot>
	bool ReadSlots(FBinaryAssetArchive& In, TArray<TSlot>& Slots)
	{
		uint32 N;
		if (!In.Count(N, 3 * sizeof(uint32) + sizeof(FVector4))) return false;
		Slots.SetNum(static_cast<int32>(N));
		for (auto& S : Slots)
			if (!In.String(S.Name) || !In.Pod(S.BaseColor) || !In.String(S.DiffuseTexturePath) || !In.String(S.NormalTexturePath)) return false;
		return true;
	}

	bool ReadPayload(FBinaryAssetArchive& In, FFbxBakedMesh& D)
	{
		auto& Vertices = D.Kind == EFbxMeshKind::Static ? D.StaticMesh.Vertices : D.SkeletalMesh.BindVertices;
		auto& Indices = D.Kind == EFbxMeshKind::Static ? D.StaticMesh.Indices : D.SkeletalMesh.Indices;
		auto& Bounds = D.Kind == EFbxMeshKind::Static ? D.StaticMesh.AABB : D.SkeletalMesh.BindAABB;
		auto ReadGeometry = [&](auto& Sections, auto& Slots)
		{
			if (!In.Array(Vertices) || !In.Array(Indices) || !In.Array(Sections) || !ReadSlots(In, Slots) || !In.Pod(Bounds)) return false;
			// 파일의 Section 범위를 넓은 정수로 검사해 uint32 덧셈의 overflow를 피한다.
			for (const auto& Section : Sections)
				if (uint64(Section.StartIndex) + Section.IndexCount > static_cast<uint64>(Indices.Num())) return false;
			return true;
		};
		if (!(D.Kind == EFbxMeshKind::Static ? ReadGeometry(D.StaticMesh.Sections, D.StaticMesh.MaterialSlots)
			: ReadGeometry(D.SkeletalMesh.Sections, D.SkeletalMesh.MaterialSlots))) return false;
		if (D.Kind == EFbxMeshKind::Skeletal)
		{
			uint32 N;
			if (!In.Array(D.SkeletalMesh.SkinWeight) || !In.Count(N, sizeof(uint32) + sizeof(int32) + 25 * sizeof(float)) || N == 0 || N > 256) return false;
			D.SkeletalMesh.Bones.SetNum(static_cast<int32>(N));
			for (auto& B : D.SkeletalMesh.Bones)
				if (!In.String(B.Name) || !In.Pod(B.ParentIndex) || !In.Pod(B.LocalBindPose.Location) || !In.Pod(B.LocalBindPose.Rotation) || !In.Pod(B.LocalBindPose.Scale) || !In.Pod(B.InverseBindPose.M)) return false;
			if (!In.String(D.SkeletonPath) ||
				(!D.SkeletonPath.empty() && !FAnimationAssetIO::IsAssetReference(D.SkeletonPath, ".skeleton"))) return false;
			D.SkeletalMesh.SourcePath = D.Source.Path;
		}
		return In.Remaining() == 0;
	}

	// 파일의 비유한 숫자는 거부하고 Index/Weight/Section 검사는 기존 Validate를 사용한다.
	bool FinitePayload(const FFbxBakedMesh& D)
	{
		const auto& Vertices = D.Kind == EFbxMeshKind::Static ? D.StaticMesh.Vertices : D.SkeletalMesh.BindVertices;
		for (const auto& V : Vertices)
		{
			const float Values[] = { V.Position.X,V.Position.Y,V.Position.Z,V.Normal.X,V.Normal.Y,V.Normal.Z,V.Tangent.X,V.Tangent.Y,V.Tangent.Z,V.Tangent.W,V.UV.X,V.UV.Y,V.Color.X,V.Color.Y,V.Color.Z,V.Color.W };
			for (float X : Values) if (!std::isfinite(X)) return false;
		}
		const auto& Bounds = D.Kind == EFbxMeshKind::Static ? D.StaticMesh.AABB : D.SkeletalMesh.BindAABB;
		for (int I = 0; I < 3; ++I) if (!std::isfinite(Bounds.Min[I]) || !std::isfinite(Bounds.Max[I]) || Bounds.Min[I] > Bounds.Max[I]) return false;
		auto FiniteSlots = [](const auto& Slots)
		{
			for (const auto& S : Slots) for (int I = 0; I < 4; ++I) if (!std::isfinite(S.BaseColor[I])) return false;
			return true;
		};
		if (!(D.Kind == EFbxMeshKind::Static ? FiniteSlots(D.StaticMesh.MaterialSlots) : FiniteSlots(D.SkeletalMesh.MaterialSlots))) return false;
		if (D.Kind == EFbxMeshKind::Skeletal)
		{
			for (const auto& W : D.SkeletalMesh.SkinWeight) for (int I = 0; I < MaxBoneInfluences; ++I)
				if (!std::isfinite(W.Weight[I]) || W.Weight[I] < 0 || W.BoneIndex[I] >= D.SkeletalMesh.Bones.Num()) return false;
			for (const auto& B : D.SkeletalMesh.Bones)
			{
				for (int I = 0; I < 3; ++I) if (!std::isfinite(B.LocalBindPose.Location[I]) || !std::isfinite(B.LocalBindPose.Rotation[I]) || !std::isfinite(B.LocalBindPose.Scale[I])) return false;
				for (int R = 0; R < 4; ++R) for (int C = 0; C < 4; ++C) if (!std::isfinite(B.InverseBindPose.M[R][C])) return false;
			}
		}
		return true;
	}
}

bool FFbxMeshBake::IsBakedPath(const FString& Path)
{
	// 파일 이름 끝이 .fbx.bin인지 대소문자를 구분하지 않고 확인한다.
	// 실제 파일 내부의 Magic과 Version은 Read에서 검사한다.
	FString End = Path.size() >= 8 ? Path.substr(Path.size() - 8) : FString();
	for (char& C : End) if (C >= 'A' && C <= 'Z') C += 'a' - 'A';
	return End == ".fbx.bin";
}

bool FFbxMeshBake::Read(const FString& Path, FFbxBakedMesh& OutData, FString& OutError)
{
	OutData = {};
	OutError.clear();
	FFileArchive File(FilePath(Path), EFileArchiveMode::Read);
	FBinaryAssetArchive In(File);
	FFbxBakedMesh D;
	uint32 M = 0, V = 0;
	if (!In.Pod(M) || M != Magic || !In.Pod(V)) { OutError = "FBX binary: invalid header: " + Path; return false; }
	if (V != Version)
	{
		OutError = "FBX binary: unsupported version " + std::to_string(V) + " (expected " + std::to_string(Version) + "); reimport the source FBX: " + Path;
		return false;
	}
	if (!In.Pod(D.Kind) || (D.Kind != EFbxMeshKind::Static && D.Kind != EFbxMeshKind::Skeletal)
		|| !In.Pod(D.Source.Mode) || (D.Source.Mode != EFbxImportMode::Static && D.Source.Mode != EFbxImportMode::Skeletal)
		|| !In.Pod(D.Source.Outputs) || D.Source.Outputs == 0 || D.Source.Outputs > 3 || !(D.Source.Outputs & static_cast<uint32>(D.Kind))
		|| (D.Source.Mode == EFbxImportMode::Static && D.Source.Outputs != static_cast<uint32>(EFbxMeshKind::Static))
		|| !In.String(D.Source.Path) || !In.Pod(D.Source.ModifiedTime) || !In.Pod(D.Source.Size))
	{
		OutError = "FBX binary: invalid header: " + Path;
		return false;
	}
	auto& Offset = D.Source.Offset;
	if (!In.Pod(Offset.Location) || !In.Pod(Offset.Rotation) || !In.Pod(Offset.UniformScale) || !Offset.IsValid())
	{
		OutError = "FBX binary: invalid import offset: " + Path;
		return false;
	}
	if (!ReadPayload(In, D) || !FinitePayload(D)) { OutError = "FBX binary: invalid/truncated payload: " + Path; return false; }
	if (D.Kind == EFbxMeshKind::Static ? !D.StaticMesh.Validate(OutError) : !D.SkeletalMesh.Validate(OutError)) return false;
	OutData = std::move(D);
	return true;
}

bool FFbxMeshBake::Write(const FString& Path, const FFbxBakedMesh& D, FString& OutError)
{
	if (!D.Source.Offset.IsValid())
	{
		OutError = "FBX binary: invalid import offset: " + Path;
		return false;
	}

	OutError.clear();
	if (!D.SkeletonPath.empty() && !FAnimationAssetIO::IsAssetReference(D.SkeletonPath, ".skeleton"))
	{
		OutError = "FBX binary: invalid Skeleton path: " + D.SkeletonPath;
		return false;
	}
	FFileArchive File(FilePath(Path), EFileArchiveMode::Write);
	FBinaryAssetArchive Out(File);
	Out.Pod(Magic); Out.Pod(Version); Out.Pod(D.Kind); Out.Pod(D.Source.Mode); Out.Pod(D.Source.Outputs);
	Out.String(D.Source.Path); Out.Pod(D.Source.ModifiedTime); Out.Pod(D.Source.Size);
	const auto& Offset = D.Source.Offset;
	Out.Pod(Offset.Location); Out.Pod(Offset.Rotation); Out.Pod(Offset.UniformScale);
	const auto& Vertices = D.Kind == EFbxMeshKind::Static ? D.StaticMesh.Vertices : D.SkeletalMesh.BindVertices;
	const auto& Indices = D.Kind == EFbxMeshKind::Static ? D.StaticMesh.Indices : D.SkeletalMesh.Indices;
	auto WriteGeometry = [&](const auto& Sections, const auto& Slots)
	{
		Out.Array(Vertices); Out.Array(Indices); Out.Array(Sections);
		Out.Pod(static_cast<uint32>(Slots.Num()));
		for (const auto& S : Slots) { Out.String(S.Name); Out.Pod(S.BaseColor); Out.String(S.DiffuseTexturePath); Out.String(S.NormalTexturePath); }
	};
	if (D.Kind == EFbxMeshKind::Static) WriteGeometry(D.StaticMesh.Sections, D.StaticMesh.MaterialSlots);
	else WriteGeometry(D.SkeletalMesh.Sections, D.SkeletalMesh.MaterialSlots);
	Out.Pod(D.Kind == EFbxMeshKind::Static ? D.StaticMesh.AABB : D.SkeletalMesh.BindAABB);
	if (D.Kind == EFbxMeshKind::Skeletal)
	{
		Out.Array(D.SkeletalMesh.SkinWeight);
		Out.Pod(static_cast<uint32>(D.SkeletalMesh.Bones.Num()));
		for (const auto& B : D.SkeletalMesh.Bones)
		{
			Out.String(B.Name); Out.Pod(B.ParentIndex); Out.Pod(B.LocalBindPose.Location); Out.Pod(B.LocalBindPose.Rotation); Out.Pod(B.LocalBindPose.Scale); Out.Pod(B.InverseBindPose.M);
		}
		Out.String(D.SkeletonPath);
	}
	if (!File.Close()) { OutError = "FBX binary: write failed: " + Path; return false; }
	return true;
}
