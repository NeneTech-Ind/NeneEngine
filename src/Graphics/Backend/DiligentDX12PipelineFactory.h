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

	struct SkinDrawConstants
	{
		DrawConstants draw;
		uint32_t paletteBase = 0;
		uint32_t padding[3]{};
	};

	[[nodiscard]] Diligent::RefCntAutoPtr<Diligent::IBuffer> CreateDynamicBuffer(
	    Diligent::IRenderDevice& device, const char* name, Diligent::BIND_FLAGS bindFlags, uint64_t size);
	[[nodiscard]] bool CreateBuiltinPipelines(DiligentDX12SharedDevice& shared);
	void CreateShaderProgramPipelines(const DiligentDX12SharedDevice& shared, const ShaderProgramResource& shaderProgram,
	                                  DiligentDX12Resources::UploadedShaderProgram& program);

} // namespace NeneEngine::DiligentDX12PipelineFactory
