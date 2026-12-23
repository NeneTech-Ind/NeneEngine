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

	eastl::shared_ptr<DiligentDX12ResourceStore::SkinGeometryEntry>
	DiligentDX12ResourceStore::FindSkinGeometry(const PackedSkinnedGeometry* model)
	{
		const auto entry = m_skinGeometry.find(model);
		if (entry == m_skinGeometry.end()) return {};
		if (!entry->second->model.expired()) return entry->second;
		m_skinGeometry.erase(entry);
		return {};
	}

	eastl::shared_ptr<DiligentDX12ResourceStore::SkinGeometryEntry> DiligentDX12ResourceStore::AddSkinGeometry(
	    const eastl::shared_ptr<const PackedSkinnedGeometry>& model)
	{
		auto entry = eastl::make_shared<SkinGeometryEntry>();
		entry->model = model;
		m_skinGeometry.emplace(model.get(), entry);
		return entry;
	}

	void DiligentDX12ResourceStore::PruneSkinGeometry()
	{
		for (auto entry = m_skinGeometry.begin(); entry != m_skinGeometry.end();)
		{
			if (entry->second->model.expired())
				entry = m_skinGeometry.erase(entry);
			else
				++entry;
		}
	}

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
		m_uploadedShaderPrograms.emplace(id.value, StoredShaderProgram{std::move(program), {}});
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

	std::optional<DiligentDX12ResourceStore::ShaderBinding> DiligentDX12ResourceStore::GetShaderResourceBinding(
	    ShaderId shaderId, TextureId textureId)
	{
		auto* shader = FindUploaded(m_uploadedShaderPrograms, shaderId.value);
		if (!shader) return std::nullopt;

		const auto* texture = FindTexture(textureId);
		if (!texture || !texture->shaderResourceView) return ShaderBinding{};

		IPipelineState* pipeline =
		    shader->program.pipelineStates[GetSamplerVariantIndex(texture->filterMode, texture->addressMode)];
		if (!pipeline) return ShaderBinding{};

		// Each texture needs its own mutable binding within the shader program.
		if (const auto cached = shader->srbsByTexture.find(textureId.value); cached != shader->srbsByTexture.end())
			return ShaderBinding{pipeline, cached->second};

		RefCntAutoPtr<IShaderResourceBinding> srb;
		pipeline->CreateShaderResourceBinding(&srb, true);
		if (!srb) return ShaderBinding{};

		if (auto* textureVariable = srb->GetVariableByName(SHADER_TYPE_PIXEL, "g_Texture"); textureVariable != nullptr)
			textureVariable->Set(texture->shaderResourceView);

		auto [inserted, _] = shader->srbsByTexture.emplace(textureId.value, std::move(srb));
		return ShaderBinding{pipeline, inserted->second};
	}

	IPipelineState* DiligentDX12ResourceStore::FindSkinPipeline(
	    ShaderId shaderId, TextureId textureId, const IPipelineState* selectedPipeline) const
	{
		const auto* shader = FindUploaded(m_uploadedShaderPrograms, shaderId.value);
		const auto* texture = FindTexture(textureId);
		if (!shader || !texture) return nullptr;
		const auto variant = GetSamplerVariantIndex(texture->filterMode, texture->addressMode);
		if (shader->program.pipelineStates[variant].RawPtr() != selectedPipeline) return nullptr;
		return shader->program.skinPipelineStates[variant];
	}

} // namespace NeneEngine
