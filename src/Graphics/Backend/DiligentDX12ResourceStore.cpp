// DiligentDX12ResourceStore.cpp

#include "Graphics/Backend/DiligentDX12ResourceStore.h"

#include "Core/NeneLogger.h"

#include <memory>
#include <utility>

namespace NeneEngine
{

	using namespace Diligent;
	using namespace DiligentDX12Resources;

	namespace
	{
		template <typename Map> auto* FindUploaded(Map& resources, uint32_t id)
		{
			const auto it = id != 0 ? resources.find(id) : resources.end();
			return it != resources.end() ? std::addressof(it->second) : nullptr;
		}
	} // namespace

	GPUBufferId DiligentDX12ResourceStore::RegisterBuffer(RefCntAutoPtr<IBuffer> buffer)
	{
		if (!buffer) return {};

		const GPUBufferId bufferId{m_nextBufferId++};
		m_uploadedBuffers.emplace(bufferId.value, std::move(buffer));
		return bufferId;
	}

	GPUMesh DiligentDX12ResourceStore::RegisterMesh(GPUBufferId vertexBufferId, GPUBufferId indexBufferId,
	                                          uint32_t vertexCount, uint32_t indexCount)
	{
		const auto* vertexBuffer = FindUploaded(m_uploadedBuffers, vertexBufferId.value);
		const auto* indexBuffer = FindUploaded(m_uploadedBuffers, indexBufferId.value);
		if (!vertexBuffer || !indexBuffer) return {};

		UploadedMesh uploadedMesh{};
		uploadedMesh.vertexBuffer = *vertexBuffer;
		uploadedMesh.indexBuffer = *indexBuffer;
		uploadedMesh.indexCount = indexCount;

		const MeshId meshId{m_nextMeshId++};
		m_uploadedMeshes.emplace(meshId.value, std::move(uploadedMesh));

		NENE_LOG_INFO("DiligentDX12Adapter: uploaded mesh {} (vertices={}, indices={})", meshId.value, vertexCount,
		              indexCount);

		return GPUMesh{meshId, vertexBufferId, indexBufferId, vertexCount, indexCount};
	}

	TextureId DiligentDX12ResourceStore::RegisterTexture(UploadedTexture texture)
	{
		const TextureId id{m_nextTextureId++};
		m_uploadedTextures.emplace(id.value, std::move(texture));
		return id;
	}

	void DiligentDX12ResourceStore::RegisterWhiteTexture(UploadedTexture texture)
	{
		if (!m_whiteTextureId.IsValid()) m_whiteTextureId = RegisterTexture(std::move(texture));
	}

	ShaderId DiligentDX12ResourceStore::RegisterShaderProgram(UploadedShaderProgram program)
	{
		const ShaderId id{m_nextShaderId++};
		m_uploadedShaderPrograms.emplace(id.value, std::move(program));
		return id;
	}

	const UploadedMesh* DiligentDX12ResourceStore::FindMesh(MeshId id) const
	{
		return FindUploaded(m_uploadedMeshes, id.value);
	}

	const UploadedTexture* DiligentDX12ResourceStore::FindTexture(TextureId id) const
	{
		return FindUploaded(m_uploadedTextures, id.value);
	}

	UploadedShaderProgram* DiligentDX12ResourceStore::FindShaderProgram(ShaderId id)
	{
		return FindUploaded(m_uploadedShaderPrograms, id.value);
	}

} // namespace NeneEngine
