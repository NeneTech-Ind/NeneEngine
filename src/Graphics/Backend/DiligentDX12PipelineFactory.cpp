// DiligentDX12PipelineFactory.cpp

#include "DiligentDX12PipelineFactory.h"

#include "Core/NeneLogger.h"

namespace NeneEngine::DiligentDX12PipelineFactory
{

	using namespace Diligent;

	namespace
	{
		const LayoutElement kMeshLayoutElements[] = {LayoutElement{0, 0, 3, VT_FLOAT32, false},
		                                             LayoutElement{1, 0, 3, VT_FLOAT32, false},
		                                             LayoutElement{2, 0, 2, VT_FLOAT32, false}};
	} // namespace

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

} // namespace NeneEngine::DiligentDX12PipelineFactory
