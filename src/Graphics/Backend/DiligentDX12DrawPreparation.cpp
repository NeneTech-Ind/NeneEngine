// DiligentDX12DrawPreparation.cpp

#include "Graphics/Backend/DiligentDX12DrawPreparation.h"

#include "Core/NeneLogger.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"

#include <EASTL/sort.h>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <tuple>

namespace NeneEngine
{

	namespace
	{
		bool DrawLess(const DiligentDX12DrawPreparation::PreparedDraw& left,
		              const DiligentDX12DrawPreparation::PreparedDraw& right)
		{
			if (left.pipeline != right.pipeline) return std::less<Diligent::IPipelineState*>{}(left.pipeline, right.pipeline);
			const MeshId leftMesh = left.mesh != nullptr ? left.item->meshId : MeshId{};
			const MeshId rightMesh = right.mesh != nullptr ? right.item->meshId : MeshId{};
			return std::tie(leftMesh, left.textureId, left.depth, left.submissionIndex) <
			       std::tie(rightMesh, right.textureId, right.depth, right.submissionIndex);
		}

		bool CanReorder(const DiligentDX12DrawPreparation::PreparedDraw& draw)
		{
			if (draw.pipeline == nullptr) return false;
			const auto& desc = draw.pipeline->GetGraphicsPipelineDesc();
			const auto& target = desc.BlendDesc.RenderTargets[0];
			return desc.DepthStencilDesc.DepthEnable && desc.DepthStencilDesc.DepthWriteEnable &&
			       !desc.BlendDesc.AlphaToCoverageEnable && !target.BlendEnable && !target.LogicOperationEnable;
		}
	} // namespace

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

	float DiligentDX12DrawPreparation::PrepareSortedDraws(DiligentDX12SharedDevice& shared,
	                                                       eastl::span<const RenderItem> items,
	                                                       const DiligentDX12FrameGeometry& frameGeometry)
	{
		const auto started = std::chrono::steady_clock::now();
		m_preparedDraws.clear();
		m_preparedDraws.reserve(items.size());
		for (size_t index = 0; index < items.size(); ++index)
		{
			const auto& item = items[index];
			auto draw = PrepareDraw(shared, item, frameGeometry, index);
			const float depth = -(item.viewMatrix * item.modelMatrix[3]).z;
			draw.depth = std::isfinite(depth) ? depth : (std::numeric_limits<float>::max)();
			draw.submissionIndex = m_preparedDraws.size();
			m_preparedDraws.push_back(draw);
		}

		// Preserve draws that depend on the current contents of the target as ordering boundaries.
		auto first = m_preparedDraws.begin();
		for (auto current = first; current != m_preparedDraws.end(); ++current)
		{
			if (CanReorder(*current)) continue;
			eastl::sort(first, current, DrawLess);
			first = current + 1;
		}
		eastl::sort(first, m_preparedDraws.end(), DrawLess);
		return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - started).count();
	}

} // namespace NeneEngine
