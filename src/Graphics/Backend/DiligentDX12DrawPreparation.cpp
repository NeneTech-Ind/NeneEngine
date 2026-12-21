// DiligentDX12DrawPreparation.cpp

#include "Graphics/Backend/DiligentDX12DrawPreparation.h"

#include "Core/NeneLogger.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"

namespace NeneEngine
{

	DiligentDX12DrawPreparation::PreparedDraw DiligentDX12DrawPreparation::PrepareDraw(
	    DiligentDX12SharedDevice& shared, const RenderItem& item, const DiligentDX12FrameGeometry& frameGeometry,
	    size_t index)
	{
		PreparedDraw draw{.item = &item};
		if (item.frameMesh)
		{
			draw.frameMesh = frameGeometry.GetRange(index);
			if (draw.frameMesh.indexCount == 0) return draw;
		}
		else
		{
			draw.mesh = shared.resources.FindMesh(item.meshId);
		}
		if (draw.mesh == nullptr && !item.frameMesh)
		{
			draw.pipeline = shared.primitivePipelines[static_cast<size_t>(item.primitiveType)].pipelineState;
			return draw;
		}

		draw.pipeline = shared.meshPipeline.pipelineState;
		draw.shaderResourceBinding = shared.meshPipeline.shaderResourceBinding;
		const TextureId textureId =
		    item.textureId.IsValid() ? item.textureId : shared.resources.GetWhiteTextureId();
		if (const auto shaderBinding = shared.resources.GetShaderResourceBinding(item.shaderId, textureId);
		    shaderBinding.has_value())
		{
			if (shaderBinding->binding)
			{
				draw.pipeline = shaderBinding->pipeline;
				draw.shaderResourceBinding = shaderBinding->binding;
				draw.textureId = textureId;
			}
			else
			{
				const uint64_t fallbackKey = (static_cast<uint64_t>(item.shaderId.value) << 32) | item.meshId.value;
				if (m_reportedTextureFallbacks.insert(fallbackKey).second)
					NENE_LOG_WARN("DiligentDX12Adapter: shader {} requires texture {}, falling back to default mesh "
					              "pipeline for mesh {}",
					              item.shaderId.value, item.textureId.value, item.meshId.value);
			}
		}
		return draw;
	}

} // namespace NeneEngine
