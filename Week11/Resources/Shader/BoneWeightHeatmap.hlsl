#pragma pack_matrix(row_major)

#include "GpuSkinCommon.hlsli"

// 현재 포즈의 로컬 정점을 화면에 투영하기 위한 변환 행렬임.
// C++에서도 World, ViewProjection 순서로 행렬 두 개를 전달해야 함.
cbuffer BoneWeightHeatmapConstants : register(b0)
{
    matrix World;
    matrix ViewProjection;
};

// CPU에서 준비한 정점별 선택 본 가중치임.
// 원소 하나는 float 하나이며, 인덱스는 원본 정점 인덱스와 같음.
// GPU 스키닝 본 행렬 버퍼는 공통 코드의 t14를 사용함.
StructuredBuffer<float> SelectedBoneWeights : register(t0);

// 기존 FVertex와 같은 필드 순서를 유지함.
// 현재 엔진은 셰이더 리플렉션으로 입력 오프셋을 구성하므로,
// GPU 스키닝 필드 앞의 Position~Color 순서도 유지해야 함.
struct VS_INPUT
{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float4 Tangent : TANGENT;
    float2 UV : TEXCOORD;
    float4 Color : COLOR;

    // GPU_SKIN=1이면 본 인덱스와 본 가중치 필드가 추가됨.
    // GPU_SKIN=0이면 이 매크로는 빈 선언으로 처리됨.
    GPU_SKIN_VS_INPUT
};

struct VS_OUTPUT
{
    // 래스터라이저가 화면에 삼각형을 배치하는 데 사용하는 위치임.
    float4 Position : SV_POSITION;

    // 색상이 아닌 가중치 자체를 픽셀 셰이더로 전달함.
    // linear는 원근 보정을 포함하는 기본 보간 방식임.
    linear float Weight : TEXCOORD0;
};

// 현재 포즈의 정점 위치와 해당 정점의 선택 본 가중치를 출력함.
// VertexID는 정점 버퍼에 저장된 필드가 아니라 GPU가 제공하는 값임.
VS_OUTPUT mainVS(VS_INPUT Input, uint VertexID : SV_VertexID)
{
    VS_OUTPUT Output;

    // CPU 모드에서는 Position이 이미 스키닝된 로컬 위치임.
    // GPU 모드에서는 아래 공통 함수가 변형할 바인드 포즈 위치임.
    float3 LocalPosition = Input.Position;
    float3 LocalNormal = Input.Normal;
    float4 LocalTangent = Input.Tangent;

    // GPU 모드에서는 기존 본 행렬 계산으로 정점을 변형함.
    // CPU 모드에서는 매크로가 비어 있으므로 위치를 그대로 유지함.
    // 공통 함수의 인자 규칙에 맞춰 법선과 접선도 함께 전달함.
    GPU_SKIN_APPLY(Input, LocalPosition, LocalNormal, LocalTangent);

    // 행 벡터 규칙에 따라 로컬 → 월드 → 클립 공간 순서로 변환함.
    const float4 WorldPosition = mul(float4(LocalPosition, 1.0f), World);
    Output.Position = mul(WorldPosition, ViewProjection);

    // 현재 정점과 같은 인덱스의 가중치를 읽음.
    // C++에서는 원본 정점 순서와 대응하는 버퍼를 연결해야 함.
    Output.Weight = saturate(SelectedBoneWeights[VertexID]);

    return Output;
}

// 보간된 가중치를 연속적인 색상으로 변환함.
// 표시 기준은 파랑 → 청록 → 초록 → 노랑 → 빨강으로 구성함.
// 이후 UI의 범례도 이 함수와 같은 기준을 사용해야 함.
float3 GetBoneWeightHeatmapColor(float Weight)
{
    const float3 Blue = float3(0.0f, 0.0f, 1.0f);
    const float3 Cyan = float3(0.0f, 1.0f, 1.0f);
    const float3 Green = float3(0.0f, 1.0f, 0.0f);
    const float3 Yellow = float3(1.0f, 1.0f, 0.0f);
    const float3 Red = float3(1.0f, 0.0f, 0.0f);

    // 0~1을 0~4로 바꾸어 네 개의 색상 구간으로 나눔.
    // 각 구간에서 정수 부분을 빼면 구간 내부의 0~1 비율을 얻음.
    const float ScaledWeight = saturate(Weight) * 4.0f;

    // 가중치 0.00~0.25: 파랑에서 청록으로 변화함.
    if (ScaledWeight < 1.0f)
    {
        return lerp(Blue, Cyan, ScaledWeight);
    }

    // 가중치 0.25~0.50: 청록에서 초록으로 변화함.
    if (ScaledWeight < 2.0f)
    {
        return lerp(Cyan, Green, ScaledWeight - 1.0f);
    }

    // 가중치 0.50~0.75: 초록에서 노랑으로 변화함.
    if (ScaledWeight < 3.0f)
    {
        return lerp(Green, Yellow, ScaledWeight - 2.0f);
    }

    // 가중치 0.75~1.00: 노랑에서 빨강으로 변화함.
    return lerp(Yellow, Red, ScaledWeight - 3.0f);
}

// 삼각형 내부에서 보간된 가중치를 색상으로 바꿔 출력함.
// 조명과 재질 색상을 곱하지 않아 동일한 가중치를 동일한 색으로 표시함.
float4 mainPS(VS_OUTPUT Input) : SV_TARGET
{
    const float3 HeatmapColor = GetBoneWeightHeatmapColor(Input.Weight);

    // 불투명한 표시용 색상을 출력함.
    // 톤 매핑 이후의 프리뷰 오버레이에서 사용하도록 구성함.
    return float4(HeatmapColor, 1.0f);
}
