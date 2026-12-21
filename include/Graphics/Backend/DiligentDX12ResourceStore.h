// DiligentDX12ResourceStore.h

#pragma once

#include "Graphics/Backend/DiligentDX12Resources.h"

namespace NeneEngine
{

	class DiligentDX12ResourceStore
	{
	  public:
		[[nodiscard]] GPUBufferId RegisterBuffer(Diligent::RefCntAutoPtr<Diligent::IBuffer> buffer);
		[[nodiscard]] GPUMesh RegisterMesh(GPUBufferId vertexBufferId, GPUBufferId indexBufferId, uint32_t vertexCount,
		                                   uint32_t indexCount);
		[[nodiscard]] TextureId RegisterTexture(DiligentDX12Resources::UploadedTexture texture);
		void RegisterWhiteTexture(DiligentDX12Resources::UploadedTexture texture);
		[[nodiscard]] ShaderId RegisterShaderProgram(DiligentDX12Resources::UploadedShaderProgram program);

		[[nodiscard]] TextureId GetWhiteTextureId() const { return m_whiteTextureId; }
		[[nodiscard]] const DiligentDX12Resources::UploadedMesh* FindMesh(MeshId id) const;
		[[nodiscard]] const DiligentDX12Resources::UploadedTexture* FindTexture(TextureId id) const;
		[[nodiscard]] DiligentDX12Resources::UploadedShaderProgram* FindShaderProgram(ShaderId id);

	  private:
		eastl::unordered_map<uint32_t, Diligent::RefCntAutoPtr<Diligent::IBuffer>> m_uploadedBuffers;
		eastl::unordered_map<uint32_t, DiligentDX12Resources::UploadedMesh> m_uploadedMeshes;
		eastl::unordered_map<uint32_t, DiligentDX12Resources::UploadedTexture> m_uploadedTextures;
		eastl::unordered_map<uint32_t, DiligentDX12Resources::UploadedShaderProgram> m_uploadedShaderPrograms;
		uint32_t m_nextBufferId = 1;
		uint32_t m_nextMeshId = 1;
		uint32_t m_nextTextureId = 1;
		uint32_t m_nextShaderId = 1;
		TextureId m_whiteTextureId{};
	};

} // namespace NeneEngine
