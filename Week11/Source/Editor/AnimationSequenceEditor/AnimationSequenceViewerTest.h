#pragma once

namespace AnimationSequenceViewerTest
{
	// 파일 경로가 아닌 테스트 Viewer의 고유 식별자임.
	inline constexpr char AssetKey[] = "AnimationSequenceViewerTest";
	inline constexpr char MeshPath[] = "Assets/FBX/Default_SkeletalMesh/Default_SkeletalMesh.fbx.bin";
	inline constexpr char SequencePath[] = "Assets/FBX/Default_SkeletalMesh/Animations/Idle.anim";
	// UI와 LateTick이 실행되는 게임 스레드에서만 요청을 전달함.
	inline bool bOpenRequested = false;
}
