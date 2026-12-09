#include "EnginePCH.h"
#include "BoneWeightHeatmapData.h"

#include "Render/Buffer.h"
#include "Render/RenderCommand.h"
#include "Render/SkeletalMesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>

// FStructuredBuffer의 전체 정의를 포함한 cpp에서 생성·소멸을 정의함.
// 소멸 시 WeightBuffer가 소유한 GPU 리소스도 자동으로 해제됨.
FBoneWeightHeatmapData::FBoneWeightHeatmapData() = default;
FBoneWeightHeatmapData::~FBoneWeightHeatmapData() = default;

// 입력 확인 → 기존 데이터 재사용 → 계산 → 업로드 순서로 처리함.
bool FBoneWeightHeatmapData::Update(const USkeletalMesh* InMesh, int32 InBoneIndex, int32 InLODIndex)
{
	// 표시할 본이 없으면 이전 본의 표시 데이터도 정리함.
	if (!InMesh || InBoneIndex < 0 || InBoneIndex >= InMesh->GetNumBones())
	{
		Reset();
		return false;
	}

	const auto& LODs = InMesh->GetRenderData().LODRenderData;
	if (!LODs.IsValidIndex(InLODIndex))
	{
		Reset();
		return false;
	}

	const FSkeletalMeshLODRenderData& LOD = LODs[InLODIndex];
	const int32 VertexCount = LOD.BindVertices.Num();

	// 원본 정점마다 대응하는 SkinWeight가 있어야 함.
	if (VertexCount <= 0 || LOD.SkinWeights.Num() != VertexCount)
	{
		Reset();
		return false;
	}

	// 포즈 변화는 가중치를 바꾸지 않으므로 같은 입력이면 기존 데이터를 재사용함.
	if (CachedMesh == InMesh && CachedBoneIndex == InBoneIndex && CachedLODIndex == InLODIndex && VertexWeights.Num() == VertexCount && WeightBuffer)
	{
		return true;
	}

	// 원본 정점 순서대로 선택 본의 가중치를 계산함.
	if (!BuildVertexWeights(LOD, InBoneIndex))
	{
		Reset();
		return false;
	}

	// 계산 결과를 셰이더에서 읽을 수 있도록 GPU에 복사함.
	if (!UploadVertexWeights())
	{
		Reset();
		return false;
	}

	// 모든 준비가 성공한 입력만 기록하여 다음 호출에서 재사용함.
	CachedMesh = InMesh;
	CachedBoneIndex = InBoneIndex;
	CachedLODIndex = InLODIndex;
	return true;
}

// 여러 본의 영향 중 선택 본에 해당하는 값만 분리함.
bool FBoneWeightHeatmapData::BuildVertexWeights(const FSkeletalMeshLODRenderData& LOD, int32 BoneIndex)
{
	// 결과 배열의 인덱스가 원본 메시의 같은 정점을 가리키게 함.
	const int32 VertexCount = LOD.BindVertices.Num();
	VertexWeights.SetNum(VertexCount);

	for (int32 VertexIndex = 0; VertexIndex < VertexCount; ++VertexIndex)
	{
		const FSkinWeight& SkinWeight = LOD.SkinWeights[VertexIndex];

		// 선택 본의 영향이 없는 정점은 0으로 남도록 시작함.
		float SelectedWeight = 0.0f;

		// 현재 정점의 영향 슬롯을 순회하며 같은 본의 가중치를 모두 합산함.
		for (int32 InfluenceIndex = 0; InfluenceIndex < MaxBoneInfluences; ++InfluenceIndex)
		{
			if (SkinWeight.BoneIndex[InfluenceIndex] == BoneIndex)
			{
				SelectedWeight += SkinWeight.Weight[InfluenceIndex];
			}
		}

		if (!std::isfinite(SelectedWeight))
		{
			return false;
		}

		// 원래 영향도를 유지하도록 다른 본과 다시 정규화하지 않고 표시 범위만 제한함.
		VertexWeights[VertexIndex] = std::clamp(SelectedWeight, 0.0f, 1.0f);
	}

	return true;
}

// CPU 배열을 셰이더에서 정점 인덱스로 읽을 수 있는 StructuredBuffer에 복사함.
bool FBoneWeightHeatmapData::UploadVertexWeights()
{
	const uint32 VertexCount = static_cast<uint32>(VertexWeights.Num());

	// 본 선택만 바뀌고 정점 수가 같으면 기존 GPU 버퍼를 재사용함.
	if (!WeightBuffer || WeightBuffer->GetCapacity() != VertexCount)
	{
		// 기존 API의 인자 순서는 Capacity, Stride이며 정점당 float 하나를 저장함.
		WeightBuffer = RenderCommand::CreateDynamicStructuredBuffer(VertexCount, sizeof(float));
	}

	if (!WeightBuffer || !WeightBuffer->GetBuffer() || !WeightBuffer->GetSRV())
	{
		return false;
	}

	// 이전 내용을 보존할 필요가 없으므로 버퍼 전체를 새로 작성함.
	void* Destination = RenderCommand::MapWriteDiscard(WeightBuffer.get());
	if (!Destination)
	{
		return false;
	}

	// 원본 정점 순서대로 계산한 float 배열을 연속해서 복사함.
	const size_t DataSize = static_cast<size_t>(VertexCount) * sizeof(float);
	std::memcpy(Destination, VertexWeights.GetData(), DataSize);

	// CPU의 쓰기를 끝내고 GPU에서 사용할 수 있게 함.
	RenderCommand::Unmap(WeightBuffer.get());
	return true;
}

// Viewer 종료나 자산 데이터 재작성 시 전용 리소스와 재사용 기록을 함께 정리함.
void FBoneWeightHeatmapData::Reset()
{
	WeightBuffer.reset();
	VertexWeights.Reset();

	// 다음 Update에서 이전 데이터를 재사용하지 않도록 기록도 초기화함.
	CachedMesh = nullptr;
	CachedBoneIndex = -1;
	CachedLODIndex = -1;
}
