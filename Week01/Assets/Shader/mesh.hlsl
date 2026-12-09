struct VertexInput
{
    float3 position : POSITION;
    float2 uv : TEXCOORD0;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

cbuffer Constants : register(b0)
{
    row_major float4x4 modelMatrix;
    row_major float4x4 viewProjectionMatrix;
    float4 color;
    float4 uvScaleOffset;
    uint hasTexture;
};

Texture2D diffuseTexture : register(t0);
SamplerState defaultSampler : register(s0);

VertexOutput VSMain(VertexInput input)
{
    VertexOutput output;
    
    float4 worldPosition = mul(float4(input.position, 1.0), modelMatrix);
    float4 projPosition = mul(worldPosition, viewProjectionMatrix);
    
    output.position = projPosition;
    output.uv = input.uv * uvScaleOffset.zw + uvScaleOffset.xy;
    
    return output;
}

float4 PSMain(VertexOutput input) : SV_TARGET
{
    float4 finalColor;
    
    if (hasTexture == 0)
    {
        finalColor = color;
    }
    else 
    {
        finalColor = diffuseTexture.Sample(defaultSampler, input.uv) * color;
    }
    
    return finalColor;
}