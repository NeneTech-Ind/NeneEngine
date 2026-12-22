// DiligentDX12ResourceStore.h

#pragma once

#include "Graphics/Backend/DiligentDX12Resources.h"
#include "Graphics/Backend/IRenderAdapter.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"

#include <EASTL/unordered_map.h>
#include <optional>

namespace NeneEngine
{

	class DiligentDX12ResourceStore
	{
	  public:
		struct ShaderBinding
		{
			Diligent::IPipelineState* pipeline = nullptr;
			Diligent::IShaderResourceBinding* binding = nullptr;
		};

		struct SkinGeometryEntry
		{
			eastl::weak_ptr<const PackedSkinnedGeometry> model;
			SkinGeometryBinding binding{{}, ResourceLoadState::Loading};
		};

		[[nodiscard]] eastl::shared_ptr<SkinGeometryEntry> FindSkinGeometry(const PackedSkinnedGeometry* model);
		[[nodiscard]] eastl::shared_ptr<SkinGeometryEntry> AddSkinGeometry(
		    const eastl::shared_ptr<const PackedSkinnedGeometry>& model);
		void PruneSkinGeometry();

		[[nodiscard]] GPUBufferId RegisterBuffer(Diligent::RefCntAutoPtr<Diligent::IBuffer> buffer);
		[[nodiscard]] GPUMesh RegisterMesh(GPUBufferId vertexBufferId, GPUBufferId indexBufferId, uint32_t vertexCount,
		                                   uint32_t indexCount);
		[[nodiscard]] TextureId RegisterTexture(DiligentDX12Resources::UploadedTexture texture);
		void RegisterWhiteTexture(DiligentDX12Resources::UploadedTexture texture);
		[[nodiscard]] ShaderId RegisterShaderProgram(DiligentDX12Resources::UploadedShaderProgram program);

		[[nodiscard]] TextureId GetWhiteTextureId() const { return m_whiteTextureId; }
		[[nodiscard]] const DiligentDX12Resources::UploadedMesh* FindMesh(MeshId id) const;
		[[nodiscard]] const DiligentDX12Resources::UploadedTexture* FindTexture(TextureId id) const;
		// An unknown shader returns nullopt. A known shader without a usable texture returns an empty binding.
		[[nodiscard]] std::optional<ShaderBinding> GetShaderResourceBinding(ShaderId shaderId, TextureId textureId);
		[[nodiscard]] Diligent::IPipelineState* FindSkinPipeline(
		    ShaderId shaderId, TextureId textureId, const Diligent::IPipelineState* selectedPipeline) const;

	  private:
		struct StoredShaderProgram
		{
			DiligentDX12Resources::UploadedShaderProgram program;
			eastl::unordered_map<uint32_t, Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding>> srbsByTexture;
		};

		eastl::unordered_map<uint32_t, Diligent::RefCntAutoPtr<Diligent::IBuffer>> m_uploadedBuffers;
		eastl::unordered_map<uint32_t, DiligentDX12Resources::UploadedMesh> m_uploadedMeshes;
		eastl::unordered_map<uint32_t, DiligentDX12Resources::UploadedTexture> m_uploadedTextures;
		eastl::unordered_map<uint32_t, StoredShaderProgram> m_uploadedShaderPrograms;
		eastl::unordered_map<const PackedSkinnedGeometry*, eastl::shared_ptr<SkinGeometryEntry>> m_skinGeometry;
		uint32_t m_nextBufferId = 1;
		uint32_t m_nextMeshId = 1;
		uint32_t m_nextTextureId = 1;
		uint32_t m_nextShaderId = 1;
		TextureId m_whiteTextureId{};
	};

} // namespace NeneEngine
