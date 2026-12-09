#include "EnginePCH.h"
#include "AnimationAssetIO.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "Asset/AssetManager.h"
#include "Containers/Set.h"
#include "Serialization/SerializationUtils.h"
#include "Serialization/BinaryAssetArchive.h"
#include "Serialization/FileArchive.h"
#include <algorithm>
#include <cctype>
#include <limits>

namespace
{
	constexpr uint32 SkeletonMagic = SerializationUtils::MakeMagicNumber("SKL1");
	constexpr uint32 SequenceMagic = SerializationUtils::MakeMagicNumber("ANM1");
	constexpr uint32 BlendSpaceMagic = SerializationUtils::MakeMagicNumber("BS11");
	constexpr uint32 Version = 1;
	constexpr uint32 SequenceRootLockVersion = 2;
	constexpr uint32 SequenceRootMotionVersion = 3;
	constexpr uint32 SequenceVersion = 4;
	constexpr uint32 MaxStringBytes = 1024 * 1024;
	static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);

	fs::path FilePath(const FString& Path)
	{
		return fs::path(std::u8string(Path.begin(), Path.end()));
	}

	FString AssetReference(const URenderAsset& Asset)
	{
		FString Path = Asset.GetPath();
		std::replace(Path.begin(), Path.end(), '\\', '/');
		if (Path.starts_with("Assets/")) Path.erase(0, 7);
		return Path;
	}

	bool IsValidString(const FString& Value)
	{
		return Value.size() <= MaxStringBytes && Value.find('\0') == FString::npos &&
			(Value.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
				Value.data(), static_cast<int>(Value.size()), nullptr, 0) > 0);
	}

	template <typename T>
	bool TransferString(FBinaryAssetArchive& Archive, T& Value)
	{
		return Archive.String(Value, MaxStringBytes, IsValidString);
	}

	constexpr auto Scalar = [](auto& Archive, auto& Value) { return Archive.Scalar(Value); };
	constexpr auto Vector = [](auto& Archive, auto& V)
	{
		return Archive.Scalar(V.X) && Archive.Scalar(V.Y) && Archive.Scalar(V.Z);
	};
	constexpr auto Quaternion = [](auto& Archive, auto& Q)
	{
		return Archive.Scalar(Q.X) && Archive.Scalar(Q.Y) && Archive.Scalar(Q.Z) && Archive.Scalar(Q.W);
	};
	constexpr auto Track = [](auto& Archive, auto& Value)
	{
		auto& Keys = Value.InternalTrack;
		return TransferString(Archive, Value.Name) && Archive.Scalar(Value.BoneIndex) &&
			Archive.Array(Keys.PosKeys, 12, Vector) && Archive.Array(Keys.RotKeys, 16, Quaternion) &&
			Archive.Array(Keys.ScaleKeys, 12, Vector);
	};

	template <typename A, typename R>
	bool TransferReference(A& Archive, R& Reference)
	{
		return Archive.Array(Reference.BoneInfo, 8, [](auto& Ar, auto& Bone)
		{
			return TransferString(Ar, Bone.Name) && Ar.Scalar(Bone.ParentIndex);
		}) && Archive.Array(Reference.BonePose, 40, [](auto& Ar, auto& Pose)
		{
			return Vector(Ar, Pose.Translation) && Quaternion(Ar, Pose.Rotation) && Vector(Ar, Pose.Scale3D);
		});
	}

	// MaxVersion 이하의 버전을 받아들이고, 읽은 버전을 OutFileVersion으로 돌려준다.
	bool ReadHeader(FBinaryAssetArchive& In, uint32 Expected, const FString& Path, FString& OutError, uint32 MaxVersion = Version, uint32* OutFileVersion = nullptr)
	{
		uint32 Magic = 0, FileVersion = 0;
		if (!In.Scalar(Magic) || !In.Scalar(FileVersion) || Magic != Expected)
		{
			OutError = "Animation: missing file or invalid header: " + Path;
			return false;
		}
		if (FileVersion < Version || FileVersion > MaxVersion)
		{
			OutError = "Animation: unsupported version " + std::to_string(FileVersion) + ": " + Path;
			return false;
		}
		if (OutFileVersion) *OutFileVersion = FileVersion;
		return true;
	}

	bool InvalidPayload(const FString& Path, FString& OutError)
	{
		OutError = "Animation: invalid or truncated payload: " + Path;
		return false;
	}

	template <typename F>
	bool SaveFile(const FString& Path, uint32 Magic, F Write, FString& OutError, uint32 FileVersion = Version)
	{
		const fs::path Target = FilePath(Path);
		fs::path Temporary = Target;
		// 같은 폴더에서 임시 파일을 완성한 뒤 교체해야 기존 저장본이 보존됩니다.
		static uint64 SaveId = 0;
		Temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(++SaveId) + L".tmp";
		FFileArchive File(Temporary, EFileArchiveMode::Write);
		FBinaryAssetArchive Out(File);
		const bool bWritten = Out.Scalar(Magic) && Out.Scalar(FileVersion) && Write(Out);
		const bool bClosed = File.Close();
		if (bWritten && bClosed &&
			MoveFileExW(Temporary.c_str(), Target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			return true;
		}

		DeleteFileW(Temporary.c_str());
		OutError = "Animation: save failed: " + Path;
		return false;
	}

	struct FSerializedBlendSample
	{
		FString SequencePath;
		float X = 0.0f;
	};
	constexpr auto BlendSample = [](auto& Archive, auto& Sample)
	{
		return TransferString(Archive, Sample.SequencePath) && Archive.Scalar(Sample.X);
	};

	struct FSerializedNotify
	{
		uint32 Id = 0;
		FString Name;
		float Time = 0;
		float Duration = 0;
		uint8 Kind = uint8(EAnimNotifyKind::NamedEvent);
		FAnimNotifySoundSettings Sound;
		FAnimNotifyCameraShakeSettings CameraShake;
	};
	constexpr auto Notify = [](auto& Archive, auto& Value)
	{
		return Archive.Scalar(Value.Id) && TransferString(Archive, Value.Name) &&
			Archive.Scalar(Value.Time) && Archive.Scalar(Value.Duration);
	};

	constexpr auto NotifyWithKind = [](auto& Archive, auto& Value)
	{
		if (!Notify(Archive, Value) || !Archive.Scalar(Value.Kind)) return false;
		switch (EAnimNotifyKind(Value.Kind))
		{
		case EAnimNotifyKind::NamedEvent:
			return true;
		case EAnimNotifyKind::PlaySound:
			return TransferString(Archive, Value.Sound.AssetPath) && Archive.Scalar(Value.Sound.Volume) && Archive.Scalar(Value.Sound.Pitch);
		case EAnimNotifyKind::CameraShake:
			return Archive.Scalar(Value.CameraShake.Strength) && Archive.Scalar(Value.CameraShake.Duration);
		}
		return false;
	};
}

bool FAnimationAssetIO::IsAssetReference(const FString& Path, const char* ExpectedExtension)
{
	if (Path.empty() || !IsValidString(Path) || Path.find_first_of(":\\") != FString::npos) return false;
	const fs::path Reference = FilePath(Path);
	if (Reference.has_root_path()) return false;
	for (const auto& Part : Reference)
	{
		if (Part == "." || Part == "..") return false;
	}
	const auto ExtensionBytes = Reference.extension().u8string();
	FString Extension(ExtensionBytes.begin(), ExtensionBytes.end());
	for (char& C : Extension) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
	return Extension == ExpectedExtension;
}

bool FAnimationAssetIO::LoadSkeleton(const FString& Path, USkeleton& OutAsset, FString& OutError)
{
	OutError.clear();
	FFileArchive File(FilePath(Path), EFileArchiveMode::Read);
	FBinaryAssetArchive In(File);
	if (!ReadHeader(In, SkeletonMagic, Path, OutError)) return false;

	FReferenceSkeleton Reference;
	if (!TransferReference(In, Reference) || In.Remaining() != 0) return InvalidPayload(Path, OutError);
	if (!Reference.RebuildBindMatrices(OutError)) return false;

	OutAsset.ReferenceSkeleton = std::move(Reference);
	return true;
}

bool FAnimationAssetIO::SaveSkeleton(const FString& Path, const USkeleton& Asset, FString& OutError)
{
	OutError.clear();
	const FReferenceSkeleton& Reference = Asset.GetReferenceSkeleton();
	if (!Reference.Validate(OutError)) return false;
	return SaveFile(Path, SkeletonMagic, [&](FBinaryAssetArchive& Out) { return TransferReference(Out, Reference); }, OutError);
}

bool FAnimationAssetIO::LoadSequence(const FString& Path, UAnimSequence& OutAsset, FString& OutError)
{
	OutError.clear();
	const fs::path SourcePath = FilePath(Path);
	FFileArchive File(SourcePath, EFileArchiveMode::Read);
	FBinaryAssetArchive In(File);
	uint32 FileVersion = 0;
	if (!ReadHeader(In, SequenceMagic, Path, OutError, SequenceVersion, &FileVersion)) return false;

	FString SkeletonPath;
	FReferenceSkeleton Schema;
	FAnimSequenceData Data;
	if (!TransferString(In, SkeletonPath) || !IsAssetReference(SkeletonPath, ".skeleton") || !TransferReference(In, Schema) ||
		!In.Scalar(Data.PlayLength) || !In.Scalar(Data.FrameRate.Numerator) || !In.Scalar(Data.FrameRate.Denominator) ||
		!In.Array(Data.SampleTimes, 4, Scalar) || !In.Array(Data.BoneAnimationTracks, 20, Track))
	{
		return InvalidPayload(Path, OutError);
	}

	struct FSequenceNotifyData
	{
		TArray<FAnimNotifyEvent> Notifies;
		uint32 NextId = 0;
		uint8 RootLock = uint8(ERootMotionRootLock::RefPose);
		uint8 EnableRootMotion = 0;
	};

	const auto ReadNotifyData = [&Data](FBinaryAssetArchive& Archive, uint32 RootMotionLayout, bool bHasNotifyKind, FSequenceNotifyData& Result, FString& Error)
	{
		TArray<FSerializedNotify> Events;
		const bool bReadEvents = bHasNotifyKind ? Archive.Array(Events, 17, NotifyWithKind) : Archive.Array(Events, 16, Notify);
		if (!bReadEvents || !Archive.Scalar(Result.NextId) || Result.NextId == 0) return false;
		if (RootMotionLayout >= SequenceRootLockVersion && (!Archive.Scalar(Result.RootLock) || Result.RootLock > uint8(ERootMotionRootLock::Zero))) return false;
		if (RootMotionLayout >= SequenceRootMotionVersion && (!Archive.Scalar(Result.EnableRootMotion) || Result.EnableRootMotion > 1)) return false;
		if (Archive.Remaining() != 0) return false;

		TSet<uint32> Ids;
		for (const FSerializedNotify& Event : Events)
		{
			if (Event.Id == 0 || Event.Id >= Result.NextId || Ids.Contains(Event.Id)) return false;
			const FAnimNotifyEvent Value{ Event.Id, FName(Event.Name), Event.Time, Event.Duration, EAnimNotifyKind(Event.Kind), Event.Sound, Event.CameraShake };
			if (!UAnimSequenceBase::ValidateNotify(Value, Data.PlayLength, Error)) return false;
			Result.Notifies.Add(Value);
			Ids.Add(Event.Id);
		}
		return true;
	};

	FSequenceNotifyData NotifyData;
	if (FileVersion == SequenceRootLockVersion)
	{
		// 두 버전 2 형식은 읽기 오류가 서로 영향을 주지 않도록 별도 Archive로 검증함.
		const int64 NotifyOffset = File.Tell();
		FFileArchive TypedNotifyFile(SourcePath, EFileArchiveMode::Read);
		TypedNotifyFile.Seek(NotifyOffset);
		FBinaryAssetArchive TypedNotifyIn(TypedNotifyFile);
		FSequenceNotifyData TypedNotifyData;
		FString RootLockError;
		FString TypedNotifyError;
		const bool bRootLockValid = ReadNotifyData(In, SequenceRootLockVersion, false, NotifyData, RootLockError);
		const bool bReadTypedNotify = ReadNotifyData(TypedNotifyIn, Version, true, TypedNotifyData, TypedNotifyError);
		const auto HasBuiltInKind = [](const FAnimNotifyEvent& Event) { return Event.Kind != EAnimNotifyKind::NamedEvent; };
		// 기존 Notify 저장기는 내장 Notify가 있는 경우에만 버전 2를 사용했음.
		const bool bTypedNotifyValid = bReadTypedNotify && std::any_of(TypedNotifyData.Notifies.begin(), TypedNotifyData.Notifies.end(), HasBuiltInKind);
		if (bRootLockValid && bTypedNotifyValid)
		{
			OutError = "Animation: ambiguous version 2 payload: " + Path;
			return false;
		}
		if (!bRootLockValid && !bTypedNotifyValid) return InvalidPayload(Path, OutError);
		if (bTypedNotifyValid) NotifyData = std::move(TypedNotifyData);
	}
	else if (!ReadNotifyData(In, FileVersion, FileVersion == SequenceVersion, NotifyData, OutError))
	{
		if (OutError.empty()) return InvalidPayload(Path, OutError);
		return false;
	}

	USkeleton* Skeleton = UAssetManager::GetAssetByPath<USkeleton>(SkeletonPath);
	if (!Skeleton)
	{
		OutError = "Animation: Skeleton not found: " + SkeletonPath;
		return false;
	}
	if (!Skeleton->HasSameReferencePose(Schema, OutError)) return false;

	// 기존 시퀀스는 모든 검증과 의존 자산 연결이 성공한 뒤 교체합니다.
	TUniquePtr<UAnimDataModel> Model(NewObject<UAnimDataModel>(&OutAsset));
	if (!Model)
	{
		OutError = "Animation: data model creation failed";
		return false;
	}
	if (!Model->SetData(Data, *Skeleton, OutError) || !OutAsset.SetSkeleton(Skeleton, OutError)) return false;

	delete OutAsset.DataModel;
	OutAsset.DataModel = Model.release();
	OutAsset.Notifies = std::move(NotifyData.Notifies);
	OutAsset.NextEventId = NotifyData.NextId;
	OutAsset.SetRootMotionRootLock(ERootMotionRootLock(NotifyData.RootLock));
	OutAsset.SetRootMotionEnabled(NotifyData.EnableRootMotion != 0);
	return true;
}

bool FAnimationAssetIO::SaveSequence(const FString& Path, const UAnimSequence& Asset, FString& OutError)
{
	OutError.clear();
	const USkeleton* Skeleton = Asset.GetSkeleton();
	const UAnimDataModel* Model = Asset.GetDataModel();
	const FString SkeletonPath = Skeleton ? AssetReference(*Skeleton) : FString{};
	if (!Model || !Skeleton || !IsAssetReference(SkeletonPath, ".skeleton"))
	{
		OutError = "Animation: save requires sequence data and an Assets-relative Skeleton path";
		return false;
	}
	if (!Skeleton->GetReferenceSkeleton().Validate(OutError)) return false;

	TArray<FSerializedNotify> Events;
	for (const FAnimNotifyEvent& Event : Asset.GetNotifies())
	{
		if (!UAnimSequenceBase::ValidateNotify(Event, Model->GetPlayLength(), OutError)) return false;
		Events.Add({ Event.EventId, Event.NotifyName.ToString(), Event.TriggerTime, Event.Duration, uint8(Event.Kind), Event.Sound, Event.CameraShake });
	}

	const FFrameRate Rate = Model->GetFrameRate();
	const uint8 RootLock = static_cast<uint8>(Asset.GetRootMotionRootLock());
	const uint8 EnableRootMotion = Asset.IsRootMotionEnabled() ? 1 : 0;
	return SaveFile(Path, SequenceMagic, [&](FBinaryAssetArchive& Out)
	{
		return TransferString(Out, SkeletonPath) && TransferReference(Out, Skeleton->GetReferenceSkeleton()) &&
			Out.Scalar(Model->GetPlayLength()) && Out.Scalar(Rate.Numerator) && Out.Scalar(Rate.Denominator) &&
			Out.Array(Model->GetSampleTimes(), 4, Scalar) && Out.Array(Model->GetBoneAnimationTracks(), 20, Track) &&
			Out.Array(Events, 17, NotifyWithKind) && Out.Scalar(Asset.NextEventId) && Out.Scalar(RootLock) && Out.Scalar(EnableRootMotion);
	}, OutError, SequenceVersion);
}

bool FAnimationAssetIO::LoadBlendSpace(const FString& Path, UBlendSpace1D& OutAsset, FString& OutError)
{
	OutError.clear();
	FFileArchive File(FilePath(Path), EFileArchiveMode::Read);
	FBinaryAssetArchive In(File);
	if (!ReadHeader(In, BlendSpaceMagic, Path, OutError)) return false;

	FString SkeletonPath;
	TArray<FSerializedBlendSample> Entries;
	if (!TransferString(In, SkeletonPath) || !IsAssetReference(SkeletonPath, ".skeleton") ||
		!In.Array(Entries, 8, BlendSample) || Entries.IsEmpty() || In.Remaining() != 0)
	{
		return InvalidPayload(Path, OutError);
	}

	USkeleton* Skeleton = UAssetManager::GetAssetByPath<USkeleton>(SkeletonPath);
	if (!Skeleton)
	{
		OutError = "BlendSpace: Skeleton not found: " + SkeletonPath;
		return false;
	}

	TArray<FBlendSample> Samples;
	for (const FSerializedBlendSample& Entry : Entries)
	{
		if (!IsAssetReference(Entry.SequencePath, ".anim")) return InvalidPayload(Path, OutError);

		UAnimSequence* Sequence = UAssetManager::GetAssetByPath<UAnimSequence>(Entry.SequencePath);
		if (!Sequence)
		{
			OutError = "BlendSpace: sequence not found: " + Entry.SequencePath;
			return false;
		}
		Samples.Add({ Sequence, FVector(Entry.X, 0.0f, 0.0f) });
	}
	return OutAsset.SetSamples(Skeleton, std::move(Samples), OutError);
}

bool FAnimationAssetIO::SaveBlendSpace(const FString& Path, const UBlendSpace1D& Asset, FString& OutError)
{
	if (!Asset.Validate(OutError)) return false;

	const FString SkeletonPath = AssetReference(*Asset.GetSkeleton());
	if (!IsAssetReference(SkeletonPath, ".skeleton"))
	{
		OutError = "BlendSpace: save requires an Assets-relative Skeleton path";
		return false;
	}

	TArray<FSerializedBlendSample> Entries;
	for (const FBlendSample& Sample : Asset.GetBlendSamples())
	{
		FString SequencePath = AssetReference(*Sample.Animation);
		if (!IsAssetReference(SequencePath, ".anim"))
		{
			OutError = "BlendSpace: save requires an Assets-relative sequence path";
			return false;
		}
		Entries.Add({ std::move(SequencePath), Sample.SampleValue.X });
	}

	return SaveFile(Path, BlendSpaceMagic, [&](FBinaryAssetArchive& Out)
	{
		return TransferString(Out, SkeletonPath) && Out.Array(Entries, 8, BlendSample);
	}, OutError);
}
