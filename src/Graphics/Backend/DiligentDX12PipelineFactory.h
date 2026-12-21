// DiligentDX12PipelineFactory.h

#pragma once

#include "Graphics/Backend/DiligentDX12SharedDevice.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Shader.h"

namespace NeneEngine::DiligentDX12PipelineFactory
{

	struct ShaderPair
	{
		Diligent::RefCntAutoPtr<Diligent::IShader> vertexShader;
		Diligent::RefCntAutoPtr<Diligent::IShader> pixelShader;

		[[nodiscard]] bool IsValid() const { return vertexShader && pixelShader; }
	};

	[[nodiscard]] ShaderPair CreateShaderPair(Diligent::IRenderDevice& device, const char* vertexName,
	                                          const char* vertexSource, const char* pixelName, const char* pixelSource);
	void ConfigureGraphicsPipeline(Diligent::GraphicsPipelineStateCreateInfo& createInfo, const char* name,
	                               Diligent::TEXTURE_FORMAT colorFormat, Diligent::TEXTURE_FORMAT depthFormat,
	                               Diligent::PRIMITIVE_TOPOLOGY topology, bool depthEnabled);
	void SetMeshInputLayout(Diligent::GraphicsPipelineStateCreateInfo& createInfo);
	[[nodiscard]] Diligent::RefCntAutoPtr<Diligent::IBuffer> CreateDynamicBuffer(
	    Diligent::IRenderDevice& device, const char* name, Diligent::BIND_FLAGS bindFlags, uint64_t size);
	[[nodiscard]] bool CreateDrawPipeline(Diligent::IRenderDevice& device,
	                                      const Diligent::GraphicsPipelineStateCreateInfo& createInfo,
	                                      const char* constantBufferName, uint64_t constantBufferSize,
	                                      DiligentDX12SharedDevice::DrawPipeline& pipeline);

} // namespace NeneEngine::DiligentDX12PipelineFactory
