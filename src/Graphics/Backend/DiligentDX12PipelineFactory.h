// DiligentDX12PipelineFactory.h

#pragma once

#include "Graphics/Backend/DiligentDX12SharedDevice.h"

#include <glm/glm.hpp>

namespace NeneEngine::DiligentDX12PipelineFactory
{

	struct DrawConstants
	{
		glm::mat4 modelViewProjectionMatrix = glm::mat4(1.0f);
		glm::vec4 tint = {1.0f, 1.0f, 1.0f, 1.0f};
	};

	constexpr size_t GetSamplerVariantIndex(TextureFilterMode filterMode, TextureAddressMode addressMode)
	{
		return (addressMode == TextureAddressMode::Clamp ? 2 : 0) +
		       (filterMode == TextureFilterMode::Nearest ? 1 : 0);
	}

	[[nodiscard]] Diligent::RefCntAutoPtr<Diligent::IBuffer> CreateDynamicBuffer(
	    Diligent::IRenderDevice& device, const char* name, Diligent::BIND_FLAGS bindFlags, uint64_t size);
	[[nodiscard]] bool CreateBuiltinPipelines(DiligentDX12SharedDevice& shared);
	void CreateShaderProgramPipelines(const DiligentDX12SharedDevice& shared, const ShaderProgramResource& shaderProgram,
	                                  DiligentDX12SharedDevice::UploadedShaderProgram& program);

} // namespace NeneEngine::DiligentDX12PipelineFactory
