// DiligentDX12BuiltinShaders.h

#pragma once

#include <EASTL/string_view.h>

namespace NeneEngine::DiligentDX12BuiltinShaders
{

	inline constexpr eastl::string_view kDrawConstantsHlsl = R"raw(
            cbuffer Constants
            {
                float4x4 ModelViewProjection;
                float4 Tint;
            };
        )raw";

	inline constexpr eastl::string_view kColorVertexOutputHlsl = R"raw(
            struct PSInput
            {
                float4 Pos   : SV_POSITION;
                float4 Color : COLOR;
            };
        )raw";

	inline constexpr eastl::string_view kMeshVertexOutputHlsl = R"raw(
            struct PSInput
            {
                float4 Pos    : SV_POSITION;
                float3 Normal : NORMAL;
                float2 UV     : TEXCOORD0;
                float4 Color  : COLOR;
            };
        )raw";

	inline constexpr eastl::string_view kPassThroughPixelShaderHlsl = R"raw(
            struct PSOutput
            {
                float4 Color : SV_TARGET;
            };

            void main(in PSInput PSIn, out PSOutput PSOut)
            {
                PSOut.Color = PSIn.Color;
            }
        )raw";

	inline constexpr const char* kLineVertexShaderBody = R"raw(
            void main(in uint VertId : SV_VertexID, out PSInput PSIn)
            {
                float4 Pos[2] = {
                    float4(-0.5f, 0.0f, 0.0f, 1.0f),
                    float4( 0.5f, 0.0f, 0.0f, 1.0f)
                };

                PSIn.Pos = mul(ModelViewProjection, Pos[VertId]);
                PSIn.Color = float4(1.0f, 1.0f, 1.0f, 1.0f) * Tint;
            }
        )raw";

	inline constexpr const char* kTriangleVertexShaderBody = R"raw(
            void main(in uint VertId : SV_VertexID, out PSInput PSIn)
            {
                float4 Pos[3] = {
                    float4(-0.5f, -0.5f, 0.0f, 1.0f),
                    float4( 0.0f,  0.5f, 0.0f, 1.0f),
                    float4( 0.5f, -0.5f, 0.0f, 1.0f)
                };
                float3 Col[3] = {
                    float3(1.0f, 0.0f, 0.0f),
                    float3(0.0f, 1.0f, 0.0f),
                    float3(0.0f, 0.0f, 1.0f)
                };

                PSIn.Pos = mul(ModelViewProjection, Pos[VertId]);
                PSIn.Color = float4(Col[VertId], 1.0f) * Tint;
            }
        )raw";

	inline constexpr const char* kQuadVertexShaderBody = R"raw(
            void main(in uint VertId : SV_VertexID, out PSInput PSIn)
            {
                float4 Pos[6] = {
                    float4(-0.5f, -0.5f, 0.0f, 1.0f),
                    float4(-0.5f,  0.5f, 0.0f, 1.0f),
                    float4( 0.5f,  0.5f, 0.0f, 1.0f),
                    float4(-0.5f, -0.5f, 0.0f, 1.0f),
                    float4( 0.5f,  0.5f, 0.0f, 1.0f),
                    float4( 0.5f, -0.5f, 0.0f, 1.0f)
                };

                PSIn.Pos = mul(ModelViewProjection, Pos[VertId]);
                PSIn.Color = float4(0.9f, 0.8f, 0.2f, 1.0f) * Tint;
            }
        )raw";

	inline constexpr const char* kCubeVertexShaderBody = R"raw(
            void main(in uint VertId : SV_VertexID, out PSInput PSIn)
            {
                float4 Pos[36] = {
                    float4(-0.4f, -0.4f,  0.4f, 1.0f), float4(-0.4f,  0.4f,  0.4f, 1.0f), float4( 0.4f,  0.4f,  0.4f, 1.0f),
                    float4(-0.4f, -0.4f,  0.4f, 1.0f), float4( 0.4f,  0.4f,  0.4f, 1.0f), float4( 0.4f, -0.4f,  0.4f, 1.0f),

                    float4(-0.4f, -0.4f, -0.4f, 1.0f), float4( 0.4f,  0.4f, -0.4f, 1.0f), float4(-0.4f,  0.4f, -0.4f, 1.0f),
                    float4(-0.4f, -0.4f, -0.4f, 1.0f), float4( 0.4f, -0.4f, -0.4f, 1.0f), float4( 0.4f,  0.4f, -0.4f, 1.0f),

                    float4(-0.4f, -0.4f, -0.4f, 1.0f), float4(-0.4f,  0.4f,  0.4f, 1.0f), float4(-0.4f,  0.4f, -0.4f, 1.0f),
                    float4(-0.4f, -0.4f, -0.4f, 1.0f), float4(-0.4f, -0.4f,  0.4f, 1.0f), float4(-0.4f,  0.4f,  0.4f, 1.0f),

                    float4( 0.4f, -0.4f, -0.4f, 1.0f), float4( 0.4f,  0.4f, -0.4f, 1.0f), float4( 0.4f,  0.4f,  0.4f, 1.0f),
                    float4( 0.4f, -0.4f, -0.4f, 1.0f), float4( 0.4f,  0.4f,  0.4f, 1.0f), float4( 0.4f, -0.4f,  0.4f, 1.0f),

                    float4(-0.4f,  0.4f, -0.4f, 1.0f), float4(-0.4f,  0.4f,  0.4f, 1.0f), float4( 0.4f,  0.4f,  0.4f, 1.0f),
                    float4(-0.4f,  0.4f, -0.4f, 1.0f), float4( 0.4f,  0.4f,  0.4f, 1.0f), float4( 0.4f,  0.4f, -0.4f, 1.0f),

                    float4(-0.4f, -0.4f, -0.4f, 1.0f), float4( 0.4f, -0.4f,  0.4f, 1.0f), float4(-0.4f, -0.4f,  0.4f, 1.0f),
                    float4(-0.4f, -0.4f, -0.4f, 1.0f), float4( 0.4f, -0.4f, -0.4f, 1.0f), float4( 0.4f, -0.4f,  0.4f, 1.0f)
                };

                PSIn.Pos = mul(ModelViewProjection, Pos[VertId]);
                PSIn.Color = float4(0.6f, 0.8f, 1.0f, 1.0f) * Tint;
            }
        )raw";

	inline constexpr eastl::string_view kMeshVertexShaderBody = R"raw(
            struct VSInput
            {
                float3 Pos    : ATTRIB0;
                float3 Normal : ATTRIB1;
                float2 UV     : ATTRIB2;
            };

            void main(in VSInput VSIn, out PSInput PSIn)
            {
                PSIn.Pos = mul(ModelViewProjection, float4(VSIn.Pos, 1.0f));
                PSIn.Normal = VSIn.Normal;
                PSIn.UV = VSIn.UV;
                float3 vertexColor = float3(VSIn.UV.y < 0.5f ? 1.0f - VSIn.UV.x : 0.0f,
                                            VSIn.UV.y,
                                            VSIn.UV.y < 0.5f ? VSIn.UV.x : 0.0f);
                PSIn.Color = float4(vertexColor, 1.0f) * Tint;
            }
        )raw";

	// Match the stock textured vertex shader before substituting the skinning variant.
	inline constexpr eastl::string_view kTexturedMeshVertexShaderHlsl = R"raw(cbuffer Constants
{
    float4x4 ModelViewProjection;
    float4 Tint;
};

struct VSInput
{
    float3 Pos    : ATTRIB0;
    float3 Normal : ATTRIB1;
    float2 UV     : ATTRIB2;
};

struct PSInput
{
    float4 Pos   : SV_POSITION;
    float2 UV    : TEXCOORD0;
    float4 Tint  : COLOR;
};

void main(in VSInput VSIn, out PSInput PSIn)
{
    PSIn.Pos = mul(ModelViewProjection, float4(VSIn.Pos, 1.0f));
    PSIn.UV = VSIn.UV;
    PSIn.Tint = Tint;
}
)raw";

	inline constexpr eastl::string_view kSkinPositionHlsl = R"raw(
            cbuffer Constants
            {
                float4x4 ModelViewProjection;
                float4 Tint;
                uint PaletteBase;
            };

            struct VSInput
            {
                float3 Pos : ATTRIB0;
                float3 Normal : ATTRIB1;
                float2 UV : ATTRIB2;
                uint2 Influences : ATTRIB3;
            };

            struct Influence { uint Slot; float Weight; };
            struct PaletteMatrix { float4 C0; float4 C1; float4 C2; float4 C3; };
            StructuredBuffer<Influence> SkinInfluences;
            StructuredBuffer<PaletteMatrix> SkinPalettes;

            float4 SkinPosition(VSInput input)
            {
                if (input.Influences.y == 0)
                    return float4(input.Pos, 1.0f);

                float3 position = 0.0f;
                for (uint index = 0; index < input.Influences.y; ++index)
                {
                    Influence influence = SkinInfluences[input.Influences.x + index];
                    PaletteMatrix transform = SkinPalettes[PaletteBase + influence.Slot];
                    float3 jointPosition = transform.C0.xyz * input.Pos.x + transform.C1.xyz * input.Pos.y
                                         + transform.C2.xyz * input.Pos.z + transform.C3.xyz;
                    position += influence.Weight * jointPosition;
                }
                return float4(position, 1.0f);
            }
        )raw";

	inline constexpr eastl::string_view kSkinMeshVertexBody = R"raw(
            void main(in VSInput input, out PSInput output)
            {
                output.Pos = mul(ModelViewProjection, SkinPosition(input));
                output.Normal = input.Normal;
                output.UV = input.UV;
                float3 vertexColor = float3(input.UV.y < 0.5f ? 1.0f - input.UV.x : 0.0f,
                                            input.UV.y,
                                            input.UV.y < 0.5f ? input.UV.x : 0.0f);
                output.Color = float4(vertexColor, 1.0f) * Tint;
            }
        )raw";

	inline constexpr eastl::string_view kSkinTexturedVertexBody = R"raw(
            struct PSInput
            {
                float4 Pos : SV_POSITION;
                float2 UV : TEXCOORD0;
                float4 Tint : COLOR;
            };

            void main(in VSInput input, out PSInput output)
            {
                output.Pos = mul(ModelViewProjection, SkinPosition(input));
                output.UV = input.UV;
                output.Tint = Tint;
            }
        )raw";

} // namespace NeneEngine::DiligentDX12BuiltinShaders
