#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"

class USkeletalMesh;
class FStructuredBuffer;
struct FSkeletalMeshLODRenderData;

// 선택 본의 가중치를 원본 메시와 분리하여 보관함.
// 각 Viewer가 이 객체를 하나씩 소유함.
class FBoneWeightHeatmapData
{
public:
	// FStructuredBuffer의 전체 정의가 있는 cpp에서 정의함.
	FBoneWeightHeatmapData();
	~FBoneWeightHeatmapData();

	// 현재 메시·본·LOD에 필요한 데이터를 준비하고 같은 입력이면 재사용함.
	bool Update(const USkeletalMesh* InMesh, int32 InBoneIndex, int32 InLODIndex = 0);

	// CPU 배열·GPU 버퍼·이전 입력 기록을 정리함.
	// 같은 메시 객체의 가중치를 재작성한 경우에도 호출하여 갱신을 요청함.
	void Reset();

	// 결과 배열의 인덱스는 원본 정점 인덱스와 같음.
	const TArray<float>& GetVertexWeights() const
	{
		return VertexWeights;
	}

	// 이후 셰이더에 연결할 가중치 버퍼를 제공함.
	const FStructuredBuffer* GetWeightBuffer() const
	{
		return WeightBuffer.get();
	}

private:
	// 각 정점의 영향 슬롯에서 선택 본의 가중치를 합산함.
	bool BuildVertexWeights(const FSkeletalMeshLODRenderData& LOD, int32 BoneIndex);

	// 계산한 CPU 배열을 GPU 버퍼로 복사함.
	bool UploadVertexWeights();

private:
	// 원본 정점 하나에 대응하는 float 하나를 저장함.
	TArray<float> VertexWeights;

	// 셰이더에서도 같은 정점 인덱스로 가중치를 읽도록 구성함.
	TUniquePtr<FStructuredBuffer> WeightBuffer;

	// 재계산 여부를 판단하기 위한 비소유 참조이며 메시를 직접 삭제하지 않음.
	const USkeletalMesh* CachedMesh = nullptr;
	int32 CachedBoneIndex = -1;
	int32 CachedLODIndex = -1;
};
