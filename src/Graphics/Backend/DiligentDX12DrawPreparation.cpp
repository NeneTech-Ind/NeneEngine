// DiligentDX12DrawPreparation.cpp

#include "Graphics/Backend/DiligentDX12DrawPreparation.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/BufferView.h"

#include "Core/NeneLogger.h"
#include "Graphics/Backend/DiligentDX12FrameSkinPalettes.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"

#include <EASTL/sort.h>
#include <bit>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <tuple>
#include <utility>

namespace NeneEngine
{
	size_t DiligentDX12DrawPreparation::SkinBindingHash::operator()(const SkinBindingKey& key) const noexcept
	{
		const std::hash<const void*> hash;
		return hash(key.pipeline) ^ std::rotl(hash(key.influences), 7) ^
		       std::rotl(hash(key.palettes), 17) ^ std::rotl(std::hash<uint32_t>{}(key.texture.value), 23);
	}

	bool DiligentDX12DrawPreparation::BeginFrame()
	{
		m_preparedDraws.clear();
		bool released = false;
		for (auto it = m_skinBindings.begin(); it != m_skinBindings.end();)
		{
			if (it->second.used)
			{
				it->second.used = false;
				++it;
			}
			else
			{
				it = m_skinBindings.erase(it);
				released = true;
			}
		}
		return released;
	}

	bool DiligentDX12DrawPreparation::Clear()
	{
		m_preparedDraws.clear();
		const bool released = !m_skinBindings.empty();
		m_skinBindings.clear();
		m_reportedTextureFallbacks.clear();
		return released;
	}

	namespace
	{
		template <bool HasSkinDraws>
		bool DrawLess(const DiligentDX12DrawPreparation::PreparedDraw& left,
		              const DiligentDX12DrawPreparation::PreparedDraw& right)
		{
			if (left.pipeline != right.pipeline) return std::less<Diligent::IPipelineState*>{}(left.pipeline, right.pipeline);
			if constexpr (HasSkinDraws)
			{
				if (left.skinGeometry != right.skinGeometry)
					return std::less<const DiligentDX12Resources::UploadedSkinGeometry*>{}(left.skinGeometry,
					                                                                     right.skinGeometry);
			}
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
	    size_t index, const DiligentDX12FrameSkinPalettes* palettes)
	{
		PreparedDraw draw{.item = &item};
		if (item.skin)
		{
			if (item.meshId.IsValid() || item.frameMesh || !palettes) return draw;
			const auto* skin =
			    dynamic_cast<const DiligentDX12Resources::UploadedSkinGeometry*>(item.skin->geometry.get());
			if (!skin) return draw;
			const auto material = PrepareSkinMaterial(shared, item, *skin, *palettes, index);
			if (!material.binding) return draw;
			draw.skinGeometry = skin;
			draw.paletteBase = material.paletteBase;
			draw.pipeline = material.pipeline;
			draw.shaderResourceBinding = material.binding;
			draw.textureId = material.textureId;
			return draw;
		}
		if (item.frameMesh)
		{
			if (item.meshId.IsValid()) return draw;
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

		ResolveMeshMaterial(shared, item, draw);
		return draw;
	}

	void DiligentDX12DrawPreparation::ResolveMeshMaterial(
	    DiligentDX12SharedDevice& shared, const RenderItem& item, PreparedDraw& draw)
	{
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
	}

	Diligent::IPipelineState* DiligentDX12DrawPreparation::ResolveSkinPipeline(
	    DiligentDX12SharedDevice& shared, const RenderItem& item, PreparedDraw& ordinary)
	{
		ResolveMeshMaterial(shared, item, ordinary);
		if (!ordinary.shaderResourceBinding) return nullptr;
		return ordinary.pipeline == shared.meshPipeline.pipelineState.RawPtr()
		           ? shared.skinMeshPipeline.pipelineState.RawPtr()
		           : shared.resources.FindSkinPipeline(item.shaderId, ordinary.textureId, ordinary.pipeline);
	}

	bool DiligentDX12DrawPreparation::SupportsSkinMaterial(DiligentDX12SharedDevice& shared, ShaderId shader,
	                                                      TextureId texture)
	{
		RenderItem item;
		item.shaderId = shader;
		item.textureId = texture;
		PreparedDraw ordinary{};
		return ResolveSkinPipeline(shared, item, ordinary) != nullptr;
	}

	DiligentDX12DrawPreparation::SkinMaterial DiligentDX12DrawPreparation::PrepareSkinMaterial(
	    DiligentDX12SharedDevice& shared, const RenderItem& item,
	    const DiligentDX12Resources::UploadedSkinGeometry& geometry, const DiligentDX12FrameSkinPalettes& palettes,
	    size_t index)
	{
		const auto range = palettes.GetRange(index);
		if (geometry.domain.lock().get() != &shared || range.count != geometry.paletteCount || range.count == 0)
			return {};

		PreparedDraw ordinary{};
		auto* pipeline = ResolveSkinPipeline(shared, item, ordinary);
		if (!pipeline) return {};

		SkinMaterial material{};
		material.pipeline = pipeline;
		material.paletteBase = range.first;
		material.textureId = ordinary.textureId;
		const SkinBindingKey key{pipeline, geometry.influenceBuffer->GetDefaultView(Diligent::BUFFER_VIEW_SHADER_RESOURCE),
		                         palettes.GetView(), ordinary.textureId};
		if (const auto cached = m_skinBindings.find(key); cached != m_skinBindings.end())
		{
			cached->second.used = true;
			material.binding = cached->second.binding;
			return material;
		}
		pipeline->CreateShaderResourceBinding(&material.binding, true);
		if (!material.binding) return {};
		auto* influences = material.binding->GetVariableByName(Diligent::SHADER_TYPE_VERTEX, "SkinInfluences");
		auto* matrices = material.binding->GetVariableByName(Diligent::SHADER_TYPE_VERTEX, "SkinPalettes");
		if (!influences || !matrices) return {};
		influences->Set(key.influences);
		matrices->Set(key.palettes);
		if (ordinary.textureId.IsValid())
		{
			auto* textureVariable = material.binding->GetVariableByName(Diligent::SHADER_TYPE_PIXEL, "g_Texture");
			const auto* texture = shared.resources.FindTexture(ordinary.textureId);
			if (!textureVariable || !texture) return {};
			textureVariable->Set(texture->shaderResourceView);
		}
		m_skinBindings.emplace(key, CachedSkinBinding{material.binding});
		return material;
	}

	float DiligentDX12DrawPreparation::PrepareSortedDraws(DiligentDX12SharedDevice& shared,
	                                                       eastl::span<const RenderItem> items,
	                                                       const DiligentDX12FrameGeometry& frameGeometry,
	                                                       const DiligentDX12FrameSkinPalettes* palettes)
	{
		const auto started = std::chrono::steady_clock::now();
		m_preparedDraws.clear();
		m_preparedDraws.reserve(items.size());
		for (size_t index = 0; index < items.size(); ++index)
		{
			const auto& item = items[index];
			auto draw = PrepareDraw(shared, item, frameGeometry, index, palettes);
			const float depth = -(item.viewMatrix * item.modelMatrix[3]).z;
			draw.depth = std::isfinite(depth) ? depth : (std::numeric_limits<float>::max)();
			draw.submissionIndex = m_preparedDraws.size();
			m_preparedDraws.push_back(std::move(draw));
		}

		// Preserve draws that depend on the current contents of the target as ordering boundaries.
		const auto sortDraws = [this]<bool HasSkinDraws>()
		{
			auto first = m_preparedDraws.begin();
			for (auto current = first; current != m_preparedDraws.end(); ++current)
			{
				if (CanReorder(*current)) continue;
				eastl::sort(first, current, DrawLess<HasSkinDraws>);
				first = current + 1;
			}
			eastl::sort(first, m_preparedDraws.end(), DrawLess<HasSkinDraws>);
		};
		if (palettes)
			sortDraws.operator()<true>();
		else
			sortDraws.operator()<false>();
		return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - started).count();
	}

} // namespace NeneEngine
