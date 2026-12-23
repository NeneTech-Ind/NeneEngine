// DiligentDX12DrawPreparation.h

#pragma once

#include "Graphics/Backend/DiligentDX12FrameGeometry.h"
#include "Graphics/Backend/DiligentDX12Resources.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"

#include <EASTL/span.h>
#include <EASTL/unordered_set.h>
#include <EASTL/vector.h>

namespace NeneEngine
{

	struct DiligentDX12SharedDevice;
	class DiligentDX12FrameSkinPalettes;

	class DiligentDX12DrawPreparation
	{
	  public:
		struct SkinMaterial
		{
			Diligent::RefCntAutoPtr<Diligent::IPipelineState> pipeline;
			Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> binding;
			uint32_t paletteBase = 0;
			TextureId textureId{};
		};

		struct PreparedDraw
		{
			const RenderItem* item = nullptr;
			const DiligentDX12Resources::UploadedMesh* mesh = nullptr;
			DiligentDX12FrameGeometry::FrameMeshRange frameMesh;
			Diligent::IPipelineState* pipeline = nullptr;
			Diligent::IShaderResourceBinding* shaderResourceBinding = nullptr;
			TextureId textureId{};
			float depth = 0.0f;
			size_t submissionIndex = 0;
			const DiligentDX12Resources::UploadedSkinGeometry* skinGeometry = nullptr;
			SkinMaterial skinMaterial;
		};

		[[nodiscard]] SkinMaterial PrepareSkinMaterial(DiligentDX12SharedDevice& shared, const RenderItem& item,
		                                               const DiligentDX12Resources::UploadedSkinGeometry& geometry,
		                                               const DiligentDX12FrameSkinPalettes& palettes, size_t index);
		[[nodiscard]] bool SupportsSkinMaterial(DiligentDX12SharedDevice& shared, ShaderId shader, TextureId texture);

		[[nodiscard]] PreparedDraw PrepareDraw(DiligentDX12SharedDevice& shared, const RenderItem& item,
		                                       const DiligentDX12FrameGeometry& frameGeometry, size_t index,
		                                       const DiligentDX12FrameSkinPalettes* palettes = nullptr);

		[[nodiscard]] float PrepareSortedDraws(DiligentDX12SharedDevice& shared, eastl::span<const RenderItem> items,
		                                       const DiligentDX12FrameGeometry& frameGeometry,
		                                       const DiligentDX12FrameSkinPalettes* palettes = nullptr);
		[[nodiscard]] eastl::span<const PreparedDraw> GetSortedDraws() const
		{
			return {m_preparedDraws.data(), m_preparedDraws.size()};
		}
		void ClearSortedDraws() { m_preparedDraws.clear(); }

	  private:
		void ResolveMeshMaterial(DiligentDX12SharedDevice& shared, const RenderItem& item, PreparedDraw& draw);
		[[nodiscard]] Diligent::IPipelineState* ResolveSkinPipeline(
		    DiligentDX12SharedDevice& shared, const RenderItem& item, PreparedDraw& ordinary);

		eastl::vector<PreparedDraw> m_preparedDraws;
		eastl::unordered_set<uint64_t> m_reportedTextureFallbacks;
	};

} // namespace NeneEngine
