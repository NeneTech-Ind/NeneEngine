// DiligentDX12PipelineFactory.cpp

#include "DiligentDX12PipelineFactory.h"

#include "DiligentDX12BuiltinShaders.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Shader.h"

#include "Core/NeneLogger.h"

#include <EASTL/string.h>
#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace NeneEngine::DiligentDX12PipelineFactory
{

	using namespace Diligent;
	using namespace DiligentDX12BuiltinShaders;

	namespace
	{
		static_assert(sizeof(SkinDrawConstants) == 96 && offsetof(SkinDrawConstants, paletteBase) == 80);

		const LayoutElement kMeshLayoutElements[] = {LayoutElement{0, 0, 3, VT_FLOAT32, false},
		                                             LayoutElement{1, 0, 3, VT_FLOAT32, false},
		                                             LayoutElement{2, 0, 2, VT_FLOAT32, false}};

		const ShaderResourceVariableDesc kDrawConstantsVariables[] = {
		    {SHADER_TYPE_VERTEX, "Constants", SHADER_RESOURCE_VARIABLE_TYPE_STATIC}};

		const ShaderResourceVariableDesc kTexturedMeshVariables[] = {
		    {SHADER_TYPE_VERTEX, "Constants", SHADER_RESOURCE_VARIABLE_TYPE_STATIC},
		    {SHADER_TYPE_PIXEL, "g_Texture", SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE}};

		const ShaderResourceVariableDesc kSkinMeshVariables[] = {
		    {SHADER_TYPE_VERTEX, "Constants", SHADER_RESOURCE_VARIABLE_TYPE_STATIC},
		    {SHADER_TYPE_VERTEX, "SkinInfluences", SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE},
		    {SHADER_TYPE_VERTEX, "SkinPalettes", SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE},
		    {SHADER_TYPE_PIXEL, "g_Texture", SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE}};

		void SetSkinInputLayout(GraphicsPipelineStateCreateInfo& createInfo, bool textured)
		{
			using namespace DiligentDX12Resources;
			static const LayoutElement elements[] = {
			    {0, 0, 3, VT_FLOAT32, false, offsetof(Vertex, position), SkinVertexStride},
			    {1, 0, 3, VT_FLOAT32, false, offsetof(Vertex, normal), SkinVertexStride},
			    {2, 0, 2, VT_FLOAT32, false, offsetof(Vertex, uv), SkinVertexStride},
			    {3, 0, 2, VT_UINT32, false, SkinInfluenceRangeOffset, SkinVertexStride}};
			createInfo.GraphicsPipeline.InputLayout.LayoutElements = elements;
			createInfo.GraphicsPipeline.InputLayout.NumElements = _countof(elements);
			createInfo.PSODesc.ResourceLayout.Variables = kSkinMeshVariables;
			createInfo.PSODesc.ResourceLayout.NumVariables = textured ? _countof(kSkinMeshVariables)
			                                                         : _countof(kSkinMeshVariables) - 1;
		}

		eastl::string ComposeHlsl(std::initializer_list<eastl::string_view> parts)
		{
			eastl::string source;
			for (const eastl::string_view part : parts) source.append(part.data(), part.size());
			return source;
		}

		SamplerDesc MakeSamplerDesc(TextureFilterMode filterMode, TextureAddressMode addressMode)
		{
			const FILTER_TYPE filterType =
			    filterMode == TextureFilterMode::Nearest ? FILTER_TYPE_POINT : FILTER_TYPE_LINEAR;
			const TEXTURE_ADDRESS_MODE diligentAddressMode =
			    addressMode == TextureAddressMode::Clamp ? TEXTURE_ADDRESS_CLAMP : TEXTURE_ADDRESS_WRAP;

			SamplerDesc samplerDesc{};
			samplerDesc.MinFilter = filterType;
			samplerDesc.MagFilter = filterType;
			samplerDesc.MipFilter = filterType;
			samplerDesc.AddressU = diligentAddressMode;
			samplerDesc.AddressV = diligentAddressMode;
			samplerDesc.AddressW = diligentAddressMode;
			return samplerDesc;
		}

		constexpr bool IsLinePrimitive(PrimitiveType primitiveType)
		{
			return primitiveType == PrimitiveType::Line || primitiveType == PrimitiveType::DebugLine;
		}

		struct ShaderPair
		{
			Diligent::RefCntAutoPtr<Diligent::IShader> vertexShader;
			Diligent::RefCntAutoPtr<Diligent::IShader> pixelShader;

			[[nodiscard]] bool IsValid() const { return vertexShader && pixelShader; }
		};

		RefCntAutoPtr<IShader> CreateSkinVertexShader(IRenderDevice& device, bool textured)
		{
			const auto source = textured
			                        ? ComposeHlsl({kSkinPositionHlsl, kSkinTexturedVertexBody})
			                        : ComposeHlsl({kSkinPositionHlsl, kMeshVertexOutputHlsl, kSkinMeshVertexBody});
			ShaderCreateInfo info{};
			info.SourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
			info.Desc.ShaderType = SHADER_TYPE_VERTEX;
			info.Desc.UseCombinedTextureSamplers = true;
			info.Desc.Name = textured ? "Textured Skin VS" : "Mesh Skin VS";
			info.Source = source.c_str();
			RefCntAutoPtr<IShader> shader;
			device.CreateShader(info, &shader);
			return shader;
		}

		ShaderPair CreateShaderPair(IRenderDevice& device, const char* vertexName, const char* vertexSource,
		                            const char* pixelName, const char* pixelSource)
		{
			ShaderCreateInfo shaderCreateInfo{};
			shaderCreateInfo.SourceLanguage = SHADER_SOURCE_LANGUAGE_HLSL;
			shaderCreateInfo.Desc.UseCombinedTextureSamplers = true;

			ShaderPair shaders;

			shaderCreateInfo.Desc.ShaderType = SHADER_TYPE_VERTEX;
			shaderCreateInfo.Desc.Name = vertexName;
			shaderCreateInfo.Source = vertexSource;
			device.CreateShader(shaderCreateInfo, &shaders.vertexShader);

			shaderCreateInfo.Desc.ShaderType = SHADER_TYPE_PIXEL;
			shaderCreateInfo.Desc.Name = pixelName;
			shaderCreateInfo.Source = pixelSource;
			device.CreateShader(shaderCreateInfo, &shaders.pixelShader);

			return shaders;
		}

		void ConfigureGraphicsPipeline(GraphicsPipelineStateCreateInfo& createInfo, const char* name,
		                               TEXTURE_FORMAT colorFormat, TEXTURE_FORMAT depthFormat,
		                               PRIMITIVE_TOPOLOGY topology, bool depthEnabled)
		{
			createInfo.PSODesc.Name = name;
			createInfo.PSODesc.PipelineType = PIPELINE_TYPE_GRAPHICS;

			auto& pipeline = createInfo.GraphicsPipeline;
			pipeline.NumRenderTargets = 1;
			pipeline.RTVFormats[0] = colorFormat;
			pipeline.DSVFormat = depthFormat;
			pipeline.PrimitiveTopology = topology;
			pipeline.RasterizerDesc.CullMode = CULL_MODE_NONE;
			pipeline.DepthStencilDesc.DepthEnable = depthEnabled;
			pipeline.DepthStencilDesc.DepthWriteEnable = depthEnabled;
			pipeline.DepthStencilDesc.DepthFunc = COMPARISON_FUNC_LESS;
		}

		void SetMeshInputLayout(GraphicsPipelineStateCreateInfo& createInfo)
		{
			createInfo.GraphicsPipeline.InputLayout.LayoutElements = kMeshLayoutElements;
			createInfo.GraphicsPipeline.InputLayout.NumElements = _countof(kMeshLayoutElements);
		}

		bool CreateDrawPipeline(IRenderDevice& device, const GraphicsPipelineStateCreateInfo& createInfo,
		                        const char* constantBufferName, uint64_t constantBufferSize,
		                        DiligentDX12SharedDevice::DrawPipeline& pipeline)
		{
			const char* name = createInfo.PSODesc.Name;

			device.CreateGraphicsPipelineState(createInfo, &pipeline.pipelineState);
			if (!pipeline.pipelineState)
			{
				NENE_LOG_ERROR("Failed to create graphics pipeline state '{}'", name);
				return false;
			}

			pipeline.constantBuffer =
			    CreateDynamicBuffer(device, constantBufferName, BIND_UNIFORM_BUFFER, constantBufferSize);
			if (!pipeline.constantBuffer)
			{
				NENE_LOG_ERROR("Failed to create constant buffer for '{}'", name);
				return false;
			}

			auto* constantsVariable = pipeline.pipelineState->GetStaticVariableByName(SHADER_TYPE_VERTEX, "Constants");
			if (constantsVariable == nullptr)
			{
				NENE_LOG_ERROR("Failed to get shader constant variable for '{}'", name);
				return false;
			}

			constantsVariable->Set(pipeline.constantBuffer);
			pipeline.pipelineState->CreateShaderResourceBinding(&pipeline.shaderResourceBinding, true);
			if (!pipeline.shaderResourceBinding)
			{
				NENE_LOG_ERROR("Failed to create shader resource binding for '{}'", name);
				return false;
			}

			return true;
		}

		bool CreatePrimitivePipeline(DiligentDX12SharedDevice& shared, PrimitiveType primitiveType, const char* name,
		                             const char* vertexShaderBody)
		{
			const eastl::string vertexSource = ComposeHlsl({kDrawConstantsHlsl, kColorVertexOutputHlsl, vertexShaderBody});
			const eastl::string pixelSource = ComposeHlsl({kColorVertexOutputHlsl, kPassThroughPixelShaderHlsl});
			const ShaderPair shaders =
			    CreateShaderPair(*shared.device, name, vertexSource.c_str(), "Primitive PS", pixelSource.c_str());
			if (!shaders.IsValid())
			{
				NENE_LOG_ERROR("Failed to create shaders for primitive pipeline '{}'", name);
				return false;
			}

			// Debug lines must stay visible even where they coincide with or sit behind scene geometry.
			const bool depthEnabled = primitiveType != PrimitiveType::DebugLine;
			const PRIMITIVE_TOPOLOGY topology =
			    IsLinePrimitive(primitiveType) ? PRIMITIVE_TOPOLOGY_LINE_LIST : PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

			GraphicsPipelineStateCreateInfo createInfo{};
			ConfigureGraphicsPipeline(createInfo, name, shared.colorBufferFormat, shared.depthBufferFormat,
			                          topology, depthEnabled);
			createInfo.PSODesc.ResourceLayout.Variables = kDrawConstantsVariables;
			createInfo.PSODesc.ResourceLayout.NumVariables = _countof(kDrawConstantsVariables);
			createInfo.pVS = shaders.vertexShader;
			createInfo.pPS = shaders.pixelShader;

			return CreateDrawPipeline(*shared.device, createInfo, "Primitive Draw Constants", sizeof(DrawConstants),
			                          shared.primitivePipelines[static_cast<size_t>(primitiveType)]);
		}

		bool CreateMeshPipeline(DiligentDX12SharedDevice& shared)
		{
			const eastl::string vertexSource =
			    ComposeHlsl({kDrawConstantsHlsl, kMeshVertexOutputHlsl, kMeshVertexShaderBody});
			const eastl::string pixelSource = ComposeHlsl({kMeshVertexOutputHlsl, kPassThroughPixelShaderHlsl});
			const ShaderPair shaders =
			    CreateShaderPair(*shared.device, "Mesh VS", vertexSource.c_str(), "Mesh PS", pixelSource.c_str());
			if (!shaders.IsValid())
			{
				NENE_LOG_ERROR("Failed to create mesh shaders");
				return false;
			}

			GraphicsPipelineStateCreateInfo createInfo{};
			ConfigureGraphicsPipeline(createInfo, "Mesh PSO", shared.colorBufferFormat, shared.depthBufferFormat,
			                          PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true);
			SetMeshInputLayout(createInfo);
			createInfo.PSODesc.ResourceLayout.Variables = kDrawConstantsVariables;
			createInfo.PSODesc.ResourceLayout.NumVariables = _countof(kDrawConstantsVariables);
			createInfo.pVS = shaders.vertexShader;
			createInfo.pPS = shaders.pixelShader;

			if (!CreateDrawPipeline(*shared.device, createInfo, "Mesh Draw Constants", sizeof(DrawConstants),
			                        shared.meshPipeline))
				return false;

			if (const auto skinShader = CreateSkinVertexShader(*shared.device, false))
			{
				createInfo.PSODesc.Name = "Skin Mesh PSO";
				createInfo.pVS = skinShader;
				SetSkinInputLayout(createInfo, false);
				DiligentDX12SharedDevice::DrawPipeline skinPipeline;
				if (CreateDrawPipeline(*shared.device, createInfo, "Skin Draw Constants", sizeof(SkinDrawConstants),
				                       skinPipeline))
					shared.skinMeshPipeline = std::move(skinPipeline);
			}
			return true;
		}
	} // namespace

	RefCntAutoPtr<IBuffer> CreateDynamicBuffer(IRenderDevice& device, const char* name,
	                                         Diligent::BIND_FLAGS bindFlags, uint64_t size)
	{
		BufferDesc bufferDesc{};
		bufferDesc.Name = name;
		bufferDesc.Size = size;
		bufferDesc.BindFlags = bindFlags;
		bufferDesc.Usage = USAGE_DYNAMIC;
		bufferDesc.CPUAccessFlags = CPU_ACCESS_WRITE;

		RefCntAutoPtr<IBuffer> buffer;
		device.CreateBuffer(bufferDesc, nullptr, &buffer);
		return buffer;
	}

	bool CreateBuiltinPipelines(DiligentDX12SharedDevice& shared)
	{
		return CreatePrimitivePipeline(shared, PrimitiveType::Line, "Simple Line PSO", kLineVertexShaderBody) &&
		       CreatePrimitivePipeline(shared, PrimitiveType::DebugLine, "Debug Line PSO", kLineVertexShaderBody) &&
		       CreatePrimitivePipeline(shared, PrimitiveType::Triangle, "Simple Triangle PSO", kTriangleVertexShaderBody) &&
		       CreatePrimitivePipeline(shared, PrimitiveType::Quad, "Simple Quad PSO", kQuadVertexShaderBody) &&
		       CreatePrimitivePipeline(shared, PrimitiveType::Cube, "Simple Cube PSO", kCubeVertexShaderBody) &&
		       CreateMeshPipeline(shared);
	}

	void CreateShaderProgramPipelines(const DiligentDX12SharedDevice& shared, const ShaderProgramResource& shaderProgram,
	                                  DiligentDX12Resources::UploadedShaderProgram& program)
	{
		const ShaderPair shaders =
		    CreateShaderPair(*shared.device, shaderProgram.vertexPath.c_str(), shaderProgram.vertexSource.c_str(),
		                     shaderProgram.pixelPath.c_str(), shaderProgram.pixelSource.c_str());
		if (!shaders.IsValid())
			throw std::runtime_error("Could not compile shader program: " + shaderProgram.vertexPath + ", " +
			                         shaderProgram.pixelPath);

		GraphicsPipelineStateCreateInfo createInfo{};
		ConfigureGraphicsPipeline(createInfo, "Resource Shader Program PSO", shared.colorBufferFormat,
		                          shared.depthBufferFormat, PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true);
		SetMeshInputLayout(createInfo);
		createInfo.PSODesc.ResourceLayout.Variables = kTexturedMeshVariables;
		createInfo.PSODesc.ResourceLayout.NumVariables = _countof(kTexturedMeshVariables);
		createInfo.pVS = shaders.vertexShader;
		createInfo.pPS = shaders.pixelShader;

		auto source = shaderProgram.vertexSource | std::views::filter([](char ch) { return ch != '\r'; });
		const auto skinShader = shared.skinMeshPipeline.pipelineState &&
		                                std::ranges::equal(source, kTexturedMeshVertexShaderHlsl)
		                            ? CreateSkinVertexShader(*shared.device, true)
		                            : RefCntAutoPtr<IShader>{};
		auto skinInfo = createInfo;
		if (skinShader)
		{
			skinInfo.PSODesc.Name = "Textured Skin Mesh PSO";
			skinInfo.pVS = skinShader;
			SetSkinInputLayout(skinInfo, true);
		}

		for (const TextureAddressMode addressMode : {TextureAddressMode::Wrap, TextureAddressMode::Clamp})
		{
			for (const TextureFilterMode filterMode : {TextureFilterMode::Linear, TextureFilterMode::Nearest})
			{
				const ImmutableSamplerDesc immutableSamplers[] = {
				    {SHADER_TYPE_PIXEL, "g_Texture", MakeSamplerDesc(filterMode, addressMode)}};
				createInfo.PSODesc.ResourceLayout.ImmutableSamplers = immutableSamplers;
				createInfo.PSODesc.ResourceLayout.NumImmutableSamplers = _countof(immutableSamplers);

				auto& pipelineState = program.pipelineStates[DiligentDX12Resources::GetSamplerVariantIndex(filterMode, addressMode)];
				shared.device->CreateGraphicsPipelineState(createInfo, &pipelineState);
				if (!pipelineState) throw std::runtime_error("Could not create shader program pipelines");
				if (skinShader)
				{
					skinInfo.PSODesc.ResourceLayout.ImmutableSamplers = immutableSamplers;
					skinInfo.PSODesc.ResourceLayout.NumImmutableSamplers = _countof(immutableSamplers);
					auto& skinState = program.skinPipelineStates[
					    DiligentDX12Resources::GetSamplerVariantIndex(filterMode, addressMode)];
					shared.device->CreateGraphicsPipelineState(skinInfo, &skinState);
				}
			}
		}
	}

} // namespace NeneEngine::DiligentDX12PipelineFactory
