#include "EnginePCH.h"
#include "BoneWeightHeatmapRenderer.h"

#include "BoneWeightHeatmapData.h"
#include "Components/SkinnedMeshComponent.h"
#include "Render/Buffer.h"
#include "Render/RenderCommand.h"
#include "Render/RenderDevice.h"
#include "Render/RenderResourceManager.h"
#include "Render/SceneView.h"
#include "Render/SkeletalMesh.h"
#include "Render/SkeletalMeshObject.h"

#include <cstddef>
#include <cstring>
#include <utility>

// BoneWeightHeatmap.hlsl의 상수 버퍼와 같은 순서로 배치함.
struct alignas(16) FBoneWeightHeatmapConstants
{
	FMatrix World;
	FMatrix ViewProjection;
};

// HLSL의 row_major float4x4 두 개와 메모리 배치가 일치해야 함.
static_assert(sizeof(FMatrix) == 64);
static_assert(sizeof(FBoneWeightHeatmapConstants) == 128);
static_assert(offsetof(FBoneWeightHeatmapConstants, ViewProjection) == 64);

// 메시를 그리는 셰이더이므로 정점 입력 레이아웃도 준비되어야 함.
bool IsHeatmapShaderReady(const FShaderProgram* Shader)
{
	return Shader && Shader->VertexShader && Shader->VertexShader->IsValid() && Shader->VertexShader->GetLayout() && Shader->PixelShader && Shader->PixelShader->IsValid();
}

FBoneWeightHeatmapRenderer::FBoneWeightHeatmapRenderer() = default;

FBoneWeightHeatmapRenderer::~FBoneWeightHeatmapRenderer()
{
	Release();
}

// 셰이더와 상수 버퍼를 한 번 준비하고 이후 그리기에서 재사용함.
bool FBoneWeightHeatmapRenderer::Initialize()
{
	if (ConstantBuffer)
	{
		return true;
	}

	// 기존 셰이더 로더가 등록한 기본 변형과 GPU 스키닝 변형을 조회함.
	FShaderProgram* CPUShader = FRenderResourceManager::GetShaderProgram("Resources/Shader/BoneWeightHeatmap.hlsl");
	FShaderProgram* GPUShader = FRenderResourceManager::GetShaderProgram("Resources/Shader/BoneWeightHeatmap.hlsl#GPU_SKIN");

	if (!IsHeatmapShaderReady(CPUShader) || !IsHeatmapShaderReady(GPUShader))
	{
		return false;
	}

	// 행렬 두 개를 전달할 전용 상수 버퍼를 준비함.
	auto NewConstantBuffer = RenderCommand::CreateConstantBuffer(sizeof(FBoneWeightHeatmapConstants));
	if (!NewConstantBuffer || !NewConstantBuffer->GetBuffer())
	{
		return false;
	}

	// 기존 프리뷰 메시처럼 삼각형과 뒷면 컬링을 사용함.
	CPUPipeline.Shader = CPUShader;
	CPUPipeline.Topology = EPrimitiveTopology::TriangleList;
	CPUPipeline.RasterizerState = ERasterizerState::SolidBack;

	// 재질과 섞지 않고 가중치 색상을 그대로 출력함.
	CPUPipeline.BlendState = EBlendState::Opaque;

	// 기존 표면과 같은 깊이는 통과시키되 장면 깊이는 변경하지 않음.
	CPUPipeline.DepthStencilState = EDepthStencilState::ReadOnly;

	// 출력 상태는 동일하며 정점 셰이더의 스키닝 방식만 달라짐.
	GPUPipeline = CPUPipeline;
	GPUPipeline.Shader = GPUShader;

	ConstantBuffer = std::move(NewConstantBuffer);
	return true;
}

// Heatmap이 변경하는 상태만 보관하고 범위를 벗어나면 복원함.
// 렌더 타깃과 뷰포트는 호출한 패스가 관리하며 여기서는 변경하지 않음.
class FScopedHeatmapRenderState
{
public:
	FScopedHeatmapRenderState(ID3D11DeviceContext* InContext, ID3D11DeviceContext1* InContext1)
		: Context(InContext)
		, Context1(InContext1)
	{
		// 정점 해석 방식과 메시 버퍼 연결 상태를 보관함.
		Context->IAGetInputLayout(InputLayout.GetAddressOf());
		Context->IAGetVertexBuffers(0, 1, VertexBuffer.GetAddressOf(), &VertexStride, &VertexOffset);
		Context->IAGetIndexBuffer(IndexBuffer.GetAddressOf(), &IndexFormat, &IndexOffset);
		Context->IAGetPrimitiveTopology(&Topology);

		// 현재 엔진의 VS/PS 바인딩은 동적 클래스 인스턴스를 사용하지 않음.
		Context->VSGetShader(VertexShader.GetAddressOf(), nullptr, nullptr);
		Context->PSGetShader(PixelShader.GetAddressOf(), nullptr, nullptr);

		// Heatmap이 사용할 두 VS 리소스 슬롯을 보관함.
		Context->VSGetShaderResources(0, 1, WeightResource.GetAddressOf());
		Context->VSGetShaderResources(14, 1, BoneResource.GetAddressOf());

		// 상수 버퍼의 부분 바인딩을 지원하면 범위까지 함께 보관함.
		if (Context1)
		{
			Context1->VSGetConstantBuffers1(0, 1, VertexConstants.GetAddressOf(), &FirstConstant, &ConstantCount);
		}
		else
		{
			Context->VSGetConstantBuffers(0, 1, VertexConstants.GetAddressOf());
		}

		// 파이프라인이 변경할 래스터라이저·블렌드·깊이 상태를 보관함.
		Context->RSGetState(RasterizerState.GetAddressOf());
		Context->OMGetBlendState(BlendState.GetAddressOf(), BlendFactor, &SampleMask);
		Context->OMGetDepthStencilState(DepthStencilState.GetAddressOf(), &StencilReference);
	}

	~FScopedHeatmapRenderState()
	{
		// 이전 메시 버퍼와 입력 레이아웃을 복원함.
		ID3D11Buffer* PreviousVertexBuffer = VertexBuffer.Get();
		Context->IASetVertexBuffers(0, 1, &PreviousVertexBuffer, &VertexStride, &VertexOffset);
		Context->IASetIndexBuffer(IndexBuffer.Get(), IndexFormat, IndexOffset);
		Context->IASetInputLayout(InputLayout.Get());
		Context->IASetPrimitiveTopology(Topology);

		Context->VSSetShader(VertexShader.Get(), nullptr, 0);
		Context->PSSetShader(PixelShader.Get(), nullptr, 0);

		// Heatmap 리소스를 덮어쓰기 전의 슬롯 상태로 되돌림.
		ID3D11ShaderResourceView* PreviousWeightResource = WeightResource.Get();
		ID3D11ShaderResourceView* PreviousBoneResource = BoneResource.Get();
		Context->VSSetShaderResources(0, 1, &PreviousWeightResource);
		Context->VSSetShaderResources(14, 1, &PreviousBoneResource);

		ID3D11Buffer* PreviousConstants = VertexConstants.Get();

		if (Context1)
		{
			Context1->VSSetConstantBuffers1(0, 1, &PreviousConstants, &FirstConstant, &ConstantCount);
		}
		else
		{
			Context->VSSetConstantBuffers(0, 1, &PreviousConstants);
		}

		Context->RSSetState(RasterizerState.Get());
		Context->OMSetBlendState(BlendState.Get(), BlendFactor, SampleMask);
		Context->OMSetDepthStencilState(DepthStencilState.Get(), StencilReference);
	}

	// 같은 상태를 여러 객체가 중복 복원하지 않도록 복사를 금지함.
	FScopedHeatmapRenderState(const FScopedHeatmapRenderState&) = delete;
	FScopedHeatmapRenderState& operator=(const FScopedHeatmapRenderState&) = delete;

private:
	ID3D11DeviceContext* Context = nullptr;
	ID3D11DeviceContext1* Context1 = nullptr;

	ComPtr<ID3D11InputLayout> InputLayout;
	ComPtr<ID3D11Buffer> VertexBuffer;
	ComPtr<ID3D11Buffer> IndexBuffer;

	UINT VertexStride = 0;
	UINT VertexOffset = 0;
	UINT IndexOffset = 0;
	DXGI_FORMAT IndexFormat = DXGI_FORMAT_R32_UINT;
	D3D11_PRIMITIVE_TOPOLOGY Topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;

	ComPtr<ID3D11VertexShader> VertexShader;
	ComPtr<ID3D11PixelShader> PixelShader;

	ComPtr<ID3D11ShaderResourceView> WeightResource;
	ComPtr<ID3D11ShaderResourceView> BoneResource;

	ComPtr<ID3D11Buffer> VertexConstants;
	UINT FirstConstant = 0;
	UINT ConstantCount = 0;

	ComPtr<ID3D11RasterizerState> RasterizerState;
	ComPtr<ID3D11BlendState> BlendState;
	ComPtr<ID3D11DepthStencilState> DepthStencilState;

	FLOAT BlendFactor[4] = {};
	UINT SampleMask = 0xffffffffu;
	UINT StencilReference = 0;
};

// 현재 포즈의 메시 버퍼와 가중치를 연결하고 Section별 그리기를 제출함.
bool FBoneWeightHeatmapRenderer::Render(const FSceneView& View, const USkinnedMeshComponent& Component, const FBoneWeightHeatmapData& HeatmapData)
{
	FRenderDevice* RenderDevice = FRenderDevice::Get();
	if (!RenderDevice)
	{
		return false;
	}

	// 최초 사용 시 준비하고 이후에는 기존 셰이더와 상수 버퍼를 재사용함.
	if (!ConstantBuffer && !Initialize())
	{
		return false;
	}

	const USkeletalMesh* Mesh = Component.GetSkeletalMesh();
	const FSkeletalMeshObject* MeshObject = Component.GetMeshObject();
	const FStructuredBuffer* WeightBuffer = HeatmapData.GetWeightBuffer();

	if (!Mesh || !MeshObject || !WeightBuffer || !WeightBuffer->GetSRV())
	{
		return false;
	}

	const auto& LODs = Mesh->GetRenderData().LODRenderData;
	if (LODs.IsEmpty())
	{
		return false;
	}

	// 현재 스키닝 경로와 가중치 준비 코드가 사용하는 LOD 0을 선택함.
	const FSkeletalMeshLODRenderData& LOD = LODs[0];

	if (LOD.Sections.IsEmpty() || HeatmapData.GetVertexWeights().Num() != LOD.BindVertices.Num())
	{
		return false;
	}

	FVertexBuffer* VertexBuffer = MeshObject->GetVertexBuffer(0);
	FIndexBuffer* IndexBuffer = MeshObject->GetIndexBuffer(0);
	const FStructuredBuffer* BoneBuffer = MeshObject->GetBoneMatrixBuffer();

	if (!VertexBuffer || !VertexBuffer->GetBuffer() || !IndexBuffer || !IndexBuffer->GetBuffer())
	{
		return false;
	}

	// 전역 설정값 대신 현재 MeshObject의 실제 방식을 사용함.
	// GPU 초기화 실패로 CPU 경로를 사용 중인 경우에도 올바르게 선택됨.
	const bool bGPUSkinning = BoneBuffer != nullptr;

	if (bGPUSkinning && !BoneBuffer->GetSRV())
	{
		return false;
	}

	// 선택한 셰이더가 실제 정점 버퍼의 구조와 일치해야 함.
	const uint32 ExpectedStride = bGPUSkinning ? sizeof(FGpuSkinVertex) : sizeof(FVertex);
	if (VertexBuffer->GetStride() != ExpectedStride)
	{
		return false;
	}

	// 셰이더의 World, ViewProjection 순서와 동일하게 작성함.
	FBoneWeightHeatmapConstants Constants{};
	Constants.World = Component.GetWorldMatrix();
	Constants.ViewProjection = View.ViewProjectionMatrix;

	// 행렬을 먼저 업로드함. 이 작업은 파이프라인 바인딩을 변경하지 않음.
	void* Destination = RenderCommand::MapWriteDiscard(ConstantBuffer.get());
	if (!Destination)
	{
		return false;
	}

	std::memcpy(Destination, &Constants, sizeof(Constants));
	RenderCommand::Unmap(ConstantBuffer.get());

	// 아래에서 변경하는 상태는 함수 종료 시 자동으로 원상 복원됨.
	FScopedHeatmapRenderState PreviousState(RenderDevice->GetContext(), RenderDevice->GetContext1());

	const FPipelineState& Pipeline = bGPUSkinning ? GPUPipeline : CPUPipeline;
	RenderCommand::BindPipelineState(Pipeline);

	// 기존 버퍼를 그대로 사용하므로 현재 포즈와 정점 순서가 유지됨.
	RenderCommand::BindVertexBuffer(VertexBuffer);
	RenderCommand::BindIndexBuffer(IndexBuffer);

	// 셰이더 선언과 같은 슬롯에 변환 행렬과 가중치를 연결함.
	RenderCommand::BindConstantBuffer(0, ConstantBuffer.get(), EShaderBindFlagBits::Vertex);
	RenderCommand::BindShaderResource(0, WeightBuffer, EShaderBindFlagBits::Vertex);

	// CPU 모드에서는 nullptr을 연결하여 본 행렬 슬롯을 비움.
	RenderCommand::BindShaderResource(14, BoneBuffer, EShaderBindFlagBits::Vertex);

	bool bRendered = false;

	// 각 Section이 사용하는 기존 인덱스 범위로 같은 삼각형을 그림.
	for (const FSkeletalMeshSection& Section : LOD.Sections)
	{
		if (Section.IndexCount == 0)
		{
			continue;
		}

		// BaseVertexLocation을 0으로 유지하여 SV_VertexID와
		// 원본 정점 기준 가중치 배열의 인덱스를 일치시킴.
		RenderCommand::DrawIndexed(Section.IndexCount, Section.StartIndex, 0);
		bRendered = true;
	}

	// PreviousState가 소멸하면서 Heatmap 이전의 렌더 상태를 복원함.
	return bRendered;
}

// 전용 GPU 리소스를 해제하여 렌더러를 다시 초기화할 수 있게 함.
void FBoneWeightHeatmapRenderer::Release()
{
	ConstantBuffer.reset();

	// 공유 셰이더의 소유권은 RenderResourceManager에 유지함.
	CPUPipeline.Shader = nullptr;
	GPUPipeline.Shader = nullptr;
}
