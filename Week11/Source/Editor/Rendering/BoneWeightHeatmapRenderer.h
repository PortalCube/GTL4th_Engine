#pragma once

#include "Core/Types.h"
#include "Render/PipelineState.h"

class FConstantBuffer;
class USkinnedMeshComponent;
class FBoneWeightHeatmapData;
struct FSceneView;

// 기존 메시 버퍼와 준비된 가중치를 사용하여 Heatmap을 그림.
// 원본 메시의 정점·재질·가중치 데이터는 수정하지 않음.
class FBoneWeightHeatmapRenderer
{
public:
	FBoneWeightHeatmapRenderer();
	~FBoneWeightHeatmapRenderer();

	// 셰이더 조회와 전용 상수 버퍼, CPU/GPU 파이프라인을 준비함.
	// RenderResourceManager의 셰이더 초기화 이후 호출해야 함.
	bool Initialize();

	// 현재 연결된 렌더 타깃에 컴포넌트의 Heatmap을 그림.
	// 호출 전에 같은 메시·LOD 0의 가중치를 준비해야 함.
	// 톤 매핑 이후이며 장면 깊이가 유지되는 패스에서 호출해야 함.
	bool Render(const FSceneView& View, const USkinnedMeshComponent& Component, const FBoneWeightHeatmapData& HeatmapData);

	// 렌더러가 소유한 상수 버퍼와 셰이더 참조를 정리함.
	void Release();

private:
	// 셰이더의 b0에 전달할 World·ViewProjection 저장 공간임.
	TUniquePtr<FConstantBuffer> ConstantBuffer;

	// 셰이더는 RenderResourceManager 소유이며 파이프라인은 참조만 보관함.
	FPipelineState CPUPipeline;
	FPipelineState GPUPipeline;
};
