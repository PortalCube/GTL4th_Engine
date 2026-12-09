#include "EnginePCH.h"
#include "AnimationSequenceEditor.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimDataModel.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include <algorithm>
#include <cmath>

// Sequence 정보는 A의 API에서, Playback 상태와 제어는 B의 Component API에서 관리함.
bool FAnimationSequenceEditor::HasSequenceData() const
{
	const UAnimDataModel* Model = Sequence ? Sequence->GetDataModel() : nullptr;
	if (!Model || Model->GetSampleTimes().IsEmpty())
	{
		return false;
	}

	// Length가 0이고 Sample이 하나인 Sequence는 유효한 데이터로 취급함.
	const float Length = Sequence->GetPlayLength();
	return std::isfinite(Length) && Length >= 0.0f;
}

bool FAnimationSequenceEditor::CanControlPlayback() const
{
	if (!HasSequenceData() || !PreviewMeshComponent || !GetPreviewMesh())
	{
		return false;
	}
	if (!PreviewMeshComponent->IsOnlyAllowAutonomousTickPose())
	{
		return false;
	}

	// 다른 Asset이 연결된 Instance를 현재 Sequence의 Playback으로 사용하지 않음.
	const UAnimSingleNodeInstance* Instance = PreviewMeshComponent->GetSingleNodeInstance();
	return Instance && Instance->GetAnimationAsset() == Sequence;
}

bool FAnimationSequenceEditor::IsPreviewPlaying() const
{
	return CanControlPlayback() && PreviewMeshComponent->IsPlaying();
}

float FAnimationSequenceEditor::GetPlaybackTime() const
{
	// Viewer에는 별도의 Playback Time을 저장하거나 누적하지 않음.
	return CanControlPlayback() ? PreviewMeshComponent->GetPosition() : 0.0f;
}

float FAnimationSequenceEditor::GetPlaybackLength() const
{
	return HasSequenceData() ? Sequence->GetPlayLength() : 0.0f;
}

float FAnimationSequenceEditor::GetPlaybackRate() const
{
	// PlayRate는 Animation 연결 전에도 Component에 보관되는 설정임.
	return PreviewMeshComponent ? PreviewMeshComponent->GetPlayRate() : 0.0f;
}

bool FAnimationSequenceEditor::IsPlaybackLooping() const
{
	return PreviewMeshComponent && PreviewMeshComponent->IsLooping();
}

int32 FAnimationSequenceEditor::GetCurrentFrameIndex() const
{
	if (!CanControlPlayback())
	{
		return 0;
	}

	const UAnimDataModel* Model = Sequence->GetDataModel();
	const TArray<float>& SampleTimes = Model->GetSampleTimes();
	const float Time = GetPlaybackTime();
	if (!std::isfinite(Time))
	{
		return 0;
	}

	// 현재 Time 이하의 마지막 Sample Index를 사용하며 끝 위치도 포함함.
	const auto NextSample = std::upper_bound(SampleTimes.begin(), SampleTimes.end(), Time);
	if (NextSample == SampleTimes.begin())
	{
		return 0;
	}
	return static_cast<int32>(NextSample - SampleTimes.begin()) - 1;
}

int32 FAnimationSequenceEditor::GetPlaybackFrameCount() const
{
	// Key 개수가 아닌 A의 Frame 구간 수 API를 사용함.
	return HasSequenceData() ? Sequence->GetDataModel()->GetNumberOfFrames() : 0;
}

void FAnimationSequenceEditor::PlayPreview()
{
	if (!CanControlPlayback() || bIsScrubbing)
	{
		return;
	}

	// Restart 없이 기존 위치와 Looping 설정으로 재개함.
	const bool bLooping = PreviewMeshComponent->IsLooping();
	PreviewMeshComponent->Play(bLooping);
}

void FAnimationSequenceEditor::PausePreview()
{
	if (!CanControlPlayback())
	{
		return;
	}
	// B의 Stop()은 Time과 현재 Pose를 유지하는 Pause 동작임.
	PreviewMeshComponent->Stop();
}

void FAnimationSequenceEditor::SeekPlayback(float Time)
{
	if (!CanControlPlayback() || !std::isfinite(Time))
	{
		return;
	}
	const float Length = GetPlaybackLength();
	if (!std::isfinite(Length) || Length < 0.0f)
	{
		return;
	}

	const float TargetTime = std::clamp(Time, 0.0f, Length);
	// SetPosition()이 Quiet Seek와 Pose Evaluate를 수행하므로 중복 Evaluate하지 않음.
	PreviewMeshComponent->SetPosition(TargetTime);
	// UI에서 World Tick 이후 Seek해도 Bone Matrix와 Skinning을 즉시 반영함.
	PreviewMeshComponent->RefreshBoneTransformsNow();
}

void FAnimationSequenceEditor::JumpToStart()
{
	PausePreview();
	SeekPlayback(0.0f);
}

void FAnimationSequenceEditor::JumpToEnd()
{
	PausePreview();
	SeekPlayback(GetPlaybackLength());
}

void FAnimationSequenceEditor::StepPreviewFrame(int32 Direction)
{
	if (!CanControlPlayback() || (Direction != -1 && Direction != 1))
	{
		return;
	}

	const UAnimDataModel* Model = Sequence->GetDataModel();
	const TArray<float>& SampleTimes = Model->GetSampleTimes();
	const float Time = GetPlaybackTime();
	if (!std::isfinite(Time))
	{
		return;
	}
	PausePreview();

	if (Direction > 0)
	{
		auto NextSample = std::upper_bound(SampleTimes.begin(), SampleTimes.end(), Time);
		if (NextSample == SampleTimes.end())
		{
			--NextSample;
		}
		SeekPlayback(*NextSample);
		return;
	}

	// Sample 사이에서 Previous를 누르면 바로 이전 Sample에 도달하도록 처리함.
	auto PreviousSample = std::lower_bound(SampleTimes.begin(), SampleTimes.end(), Time);
	if (PreviousSample != SampleTimes.begin())
	{
		--PreviousSample;
	}
	SeekPlayback(*PreviousSample);
}

void FAnimationSequenceEditor::SetPlaybackRate(float Rate)
{
	if (!CanControlPlayback() || !std::isfinite(Rate))
	{
		return;
	}
	PreviewMeshComponent->SetPlayRate(Rate);
}

void FAnimationSequenceEditor::SetPlaybackLooping(bool bLooping)
{
	if (!CanControlPlayback())
	{
		return;
	}
	PreviewMeshComponent->SetLooping(bLooping);
}

void FAnimationSequenceEditor::BeginScrubbing()
{
	if (!CanControlPlayback() || bIsScrubbing)
	{
		return;
	}

	PausePreview();
	bIsScrubbing = true;
}

void FAnimationSequenceEditor::EndScrubbing()
{
	// Playback이나 Component의 유무와 관계없이 UI 상태를 종료함.
	bIsScrubbing = false;
}

void FAnimationSequenceEditor::UpdatePreviewAnimation(float DeltaTime)
{
	// Reverse는 PlayRate로 처리하며 유효한 0초 Update도 허용함.
	if (!CanControlPlayback() || !std::isfinite(DeltaTime) || DeltaTime < 0.0f)
	{
		return;
	}

	// Preview는 자율 틱(SetOnlyAllowAutonomousTickPose)이라 에디터가 직접 TickPose를 부름.
	// 미리보기는 매 프레임 정확해야 하므로 Update Rate 건너뛰기를 끔(bNeedsValidRootMotion=true).
	PreviewMeshComponent->TickPose(DeltaTime, true);
	PreviewMeshComponent->RefreshAnimationPose();
	// Dispatch에서 현재 Bone Matrix를 조회할 수 있도록 먼저 반영함.
	PreviewMeshComponent->RefreshBoneTransformsNow();
	if (UAnimInstance* Instance = PreviewMeshComponent->GetAnimInstance())
	{
		Instance->TriggerAnimNotifies();
	}
}
