#pragma once

#include "Animation/AnimationTypes.h"
#include "Animation/AnimPlaybackTypes.h"

class UAnimSequence;

// B: 포즈 블렌딩·재생 시간 계산·Root Motion 추출의 정적 유틸리티다.
// 상태 머신(C)과 BlendSpace 플레이어가 같은 함수를 재사용한다.
class FAnimationRuntime
{
public:
	// Alpha=0은 A, Alpha=1은 B. 위치·스케일은 Lerp, 회전은 정규화된 최단 경로 Slerp.
	// Skeleton 불일치/크기 불일치는 실패한다.
	static bool BlendTwoPosesTogether(
		const FLocalPose& A, const FLocalPose& B, float Alpha, FLocalPose& OutPose);

	// N개 포즈 가중 블렌딩 (BlendSpace용). Weights 합은 1로 정규화되어 있어야 한다.
	static bool BlendPosesTogether(
		const TArray<const FLocalPose*>& Poses, const TArray<float>& Weights, FLocalPose& OutPose);

	static FAnimBoneTransform BlendTransform(
		const FAnimBoneTransform& A, const FAnimBoneTransform& B, float Alpha);

	// 재생 시각을 DeltaTime만큼 진행하고, 루프 경계에서 자른 구간을 순서대로 기록한다.
	// 음수 PlayRate는 역재생. 비반복 끝 도달 시 bOutFinished=true, 끝 시각에서 멈춘다.
	// 길이 0 클립은 유효한 Update 한 번 후 종료한다.
	static void AdvanceTime(
		float& InOutTime,
		float DeltaSeconds,
		float PlayRate,
		float Length,
		bool bLooping,
		int64& InOutLoopIndex,
		TArray<FAnimPlaybackSegment>& OutSegments,
		int32& OutLoopCrossings,
		bool& bOutFinished);

	// Segments를 따라 루트 트랙의 구간 변화량을 시간 순서로 합성한다.
	// 루프 경계는 구간별로 끊어 합성하고, 역재생은 역방향 변화량을 사용한다.
	// 시퀀스의 bEnableRootMotion이 꺼져 있으면 이동량 없음(bHasRootMotion=false)을 돌려준다.
	static FRootMotionMovementParams ExtractRootMotion(
		const UAnimSequence& Sequence, const TArray<FAnimPlaybackSegment>& Segments,
		const USkeletalMesh* TargetMesh = nullptr);

	// [StartTime → EndTime] 사이 루트 변화량 (이동·회전 전체).
	// 시퀀스의 RootMotionRootLock 기준 = Mesh Component 로컬 공간으로 돌려준다.
	// 시퀀스의 bEnableRootMotion은 보지 않는 순수 계산이다. 그 판단은 ExtractRootMotion이 한다.
	static FRootMotionMovementParams ExtractRootMotionFromRange(
		const UAnimSequence& Sequence, float StartTime, float EndTime,
		const USkeletalMesh* TargetMesh = nullptr);

	// 회전을 Z축 twist와 swing으로 분리한다. Root Motion에서 수평 회전(yaw)만 쓰고 싶은 소비자가 사용한다.
	// 180도 수평축 회전처럼 twist를 정할 수 없으면 false.
	static bool DecomposeSwingTwistZ(const FQuat& Rotation, FQuat& OutSwing, FQuat& OutTwist);
};
