// DiligentDX12ResourceUploader.cpp

#include "DiligentDX12ResourceUploader.h"

#include "Graphics/Runtime/MeshSkinning.h"

#include "DiligentDX12PipelineFactory.h"
#include "DiligentDX12TextureViews.h"

#include "../external/DiligentEngine/DiligentCore/Common/interface/DataBlobImpl.hpp"
#include "../external/DiligentEngine/DiligentTools/TextureLoader/interface/TextureLoader.h"

#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "Core/Profiler.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"

#include <cstddef>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace NeneEngine::DiligentDX12ResourceUploader
{

	using namespace Diligent;
	using namespace DiligentDX12TextureViews;

	namespace
	{
		RefCntAutoPtr<IBuffer> CreateBufferWithData(IRenderDevice& device, const char* name,
		                                            Diligent::BIND_FLAGS bindFlags, const void* data,
		                                            uint64_t sizeBytes, IDeviceContext* context = nullptr,
		                                            Uint64 contextMask = BufferDesc{}.ImmediateContextMask,
		                                            uint32_t structuredStride = 0)
		{
			BufferDesc bufferDesc{};
			bufferDesc.Name = name;
			bufferDesc.BindFlags = bindFlags;
			bufferDesc.Usage = USAGE_IMMUTABLE;
			bufferDesc.Size = sizeBytes;
			bufferDesc.ImmediateContextMask = contextMask;
			if (structuredStride != 0)
			{
				bufferDesc.Mode = BUFFER_MODE_STRUCTURED;
				bufferDesc.ElementByteStride = structuredStride;
			}

			BufferData bufferData{};
			bufferData.pData = data;
			bufferData.DataSize = sizeBytes;
			bufferData.pContext = context;

			RefCntAutoPtr<IBuffer> buffer;
			device.CreateBuffer(bufferDesc, &bufferData, &buffer);
			return buffer;
		}

		struct SkinVertex
		{
			Vertex vertex;
			SkinInfluenceRange influences;
		};

		static_assert(std::is_standard_layout_v<SkinVertex> && std::is_trivially_copyable_v<SkinVertex>);
		static_assert(offsetof(SkinVertex, vertex) == 0 &&
		              offsetof(SkinVertex, influences) == DiligentDX12Resources::SkinInfluenceRangeOffset);
		static_assert(offsetof(Vertex, position) == 0 && offsetof(Vertex, normal) == 12 && offsetof(Vertex, uv) == 24);
		static_assert(offsetof(SkinInfluenceRange, first) == 0 && offsetof(SkinInfluenceRange, count) == 4);
		static_assert(sizeof(SkinVertex) == DiligentDX12Resources::SkinVertexStride && alignof(SkinVertex) == 4);
		static_assert(std::is_standard_layout_v<PackedSkinInfluence> && std::is_trivially_copyable_v<PackedSkinInfluence>);
		static_assert(offsetof(PackedSkinInfluence, paletteSlot) == 0 && offsetof(PackedSkinInfluence, weight) == 4);
		static_assert(sizeof(PackedSkinInfluence) == 8 && alignof(PackedSkinInfluence) == 4);

		eastl::vector<SkinVertex> PackSkinVertices(const PackedSkinnedGeometry& model)
		{
			const auto& vertices = model.GetGeometry().vertices;
			const auto& indices = model.GetGeometry().indices;
			const auto& ranges = model.GetInfluenceRanges();
			const auto& influences = model.GetInfluences();
			constexpr uint32_t maxViewBytes = (std::numeric_limits<uint32_t>::max)();
			constexpr uint32_t maxStructuredElements = 1u << 27;
			if (vertices.empty() || indices.empty() || ranges.size() != vertices.size() ||
			    vertices.size() > maxViewBytes / sizeof(SkinVertex) || indices.size() > maxViewBytes / sizeof(uint32_t) ||
			    influences.size() > maxStructuredElements)
				throw std::runtime_error("Skin geometry exceeds DX12 buffer limits");

			eastl::vector<SkinVertex> packed;
			packed.reserve(vertices.size());
			for (size_t index = 0; index < vertices.size(); ++index)
				packed.push_back({vertices[index], ranges[index]});
			return packed;
		}

		eastl::shared_ptr<const DiligentDX12Resources::UploadedSkinGeometry> CreateSkinBuffers(
		    const eastl::shared_ptr<DiligentDX12SharedDevice>& shared, const PackedSkinnedGeometry& model,
		    const eastl::vector<SkinVertex>& vertices, bool transfer)
		{
			auto uploaded = eastl::make_shared<DiligentDX12Resources::UploadedSkinGeometry>();
			const auto& indices = model.GetGeometry().indices;
			const auto& influences = model.GetInfluences();
			const PackedSkinInfluence emptyInfluence{};
			const auto record = [&]
			{
				auto* context = transfer ? shared->transferContext.RawPtr() : nullptr;
				const Uint64 mask = transfer ? DiligentDX12SharedDevice::GraphicsAndTransferContextMask
				                             : BufferDesc{}.ImmediateContextMask;
				auto& mesh = uploaded->mesh;
				mesh.vertexBuffer = CreateBufferWithData(*shared->device, "Skin Vertex Buffer", BIND_VERTEX_BUFFER,
				                                         vertices.data(), vertices.size() * sizeof(SkinVertex), context, mask);
				if (!mesh.vertexBuffer) return;
				mesh.indexBuffer = CreateBufferWithData(*shared->device, "Skin Index Buffer", BIND_INDEX_BUFFER,
				                                        indices.data(), indices.size() * sizeof(uint32_t), context, mask);
				if (!mesh.indexBuffer) return;
				uploaded->influenceBuffer = CreateBufferWithData(
				    *shared->device, "Skin Influence Buffer", BIND_SHADER_RESOURCE,
				    influences.empty() ? &emptyInfluence : influences.data(),
				    (influences.empty() ? 1 : influences.size()) * sizeof(PackedSkinInfluence), context, mask,
				    sizeof(PackedSkinInfluence));
			};
			if (transfer)
				shared->RunOnTransferQueue(record);
			else
				record();

			auto& mesh = uploaded->mesh;
			if (!mesh.vertexBuffer || !mesh.indexBuffer || !uploaded->influenceBuffer ||
			    !uploaded->influenceBuffer->GetDefaultView(BUFFER_VIEW_SHADER_RESOURCE))
				throw std::runtime_error("Could not create all skin geometry buffers");
			if (transfer)
			{
				mesh.vertexBuffer->SetState(RESOURCE_STATE_COMMON);
				mesh.indexBuffer->SetState(RESOURCE_STATE_COMMON);
				uploaded->influenceBuffer->SetState(RESOURCE_STATE_COMMON);
			}
			uploaded->domain = shared;
			uploaded->vertexCount = static_cast<uint32_t>(vertices.size());
			mesh.indexCount = static_cast<uint32_t>(indices.size());
			uploaded->influenceCount = static_cast<uint32_t>(influences.size());
			uploaded->paletteCount = static_cast<uint32_t>(model.GetPaletteSize());
			return uploaded;
		}

		class DiligentMeshUploadData final : public IMeshUploadData
		{
		  public:
			MeshData meshData;
			RefCntAutoPtr<IBuffer> vertexBuffer;
			RefCntAutoPtr<IBuffer> indexBuffer;
			uint32_t vertexCount = 0;
			uint32_t indexCount = 0;
		};

		class DiligentTextureUploadData final : public ITextureUploadData
		{
		  public:
			RefCntAutoPtr<ITextureLoader> loader;
			RefCntAutoPtr<ITexture> texture;
		};

		class DiligentShaderProgramUploadData final : public IShaderProgramUploadData
		{
		  public:
			DiligentDX12Resources::UploadedShaderProgram program;
		};

		GPUBufferId CreateImmutableBuffer(DiligentDX12SharedDevice& shared, const char* name,
		                                  Diligent::BIND_FLAGS bindFlags, const void* data, uint64_t sizeBytes)
		{
			return shared.resources.RegisterBuffer(
			    CreateBufferWithData(*shared.device, name, bindFlags, data, sizeBytes));
		}
	} // namespace

	GPUBuffer CreateVertexBuffer(DiligentDX12SharedDevice& shared, const void* vertexData, uint64_t sizeBytes,
	                             uint32_t vertexCount)
	{
		if (!shared.IsDeviceReady("CreateVertexBuffer")) return {};

		if (vertexData == nullptr || sizeBytes == 0 || vertexCount == 0)
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: CreateVertexBuffer received empty data");
			return {};
		}

		const GPUBufferId bufferId =
		    CreateImmutableBuffer(shared, "Mesh Vertex Buffer", BIND_VERTEX_BUFFER, vertexData, sizeBytes);
		if (!bufferId.IsValid())
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: failed to create vertex buffer (bytes={}, vertices={})", sizeBytes,
			               vertexCount);
			return {};
		}

		return GPUBuffer{bufferId, sizeBytes, vertexCount};
	}

	GPUBuffer CreateIndexBuffer(DiligentDX12SharedDevice& shared, const uint32_t* indices, uint32_t indexCount)
	{
		if (!shared.IsDeviceReady("CreateIndexBuffer")) return {};

		if (indices == nullptr || indexCount == 0)
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: CreateIndexBuffer received empty data");
			return {};
		}

		const uint64_t sizeBytes = static_cast<uint64_t>(indexCount) * sizeof(uint32_t);
		const GPUBufferId bufferId =
		    CreateImmutableBuffer(shared, "Mesh Index Buffer", BIND_INDEX_BUFFER, indices, sizeBytes);
		if (!bufferId.IsValid())
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: failed to create index buffer (indices={})", indexCount);
			return {};
		}

		return GPUBuffer{bufferId, sizeBytes, indexCount};
	}

	GPUMesh UploadMesh(DiligentDX12SharedDevice& shared, const MeshData& meshData)
	{
		NENE_PROFILE_SCOPE("Mesh Upload");

		if (meshData.vertices.empty() || meshData.indices.empty())
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: UploadMesh received empty mesh data");
			return {};
		}

		const auto vertexCount = static_cast<uint32_t>(meshData.vertices.size());
		const auto indexCount = static_cast<uint32_t>(meshData.indices.size());
		const GPUBuffer vertexBuffer =
		    CreateVertexBuffer(shared, meshData.vertices.data(), meshData.vertices.size() * sizeof(Vertex), vertexCount);
		const GPUBuffer indexBuffer = CreateIndexBuffer(shared, meshData.indices.data(), indexCount);
		if (!vertexBuffer.IsValid() || !indexBuffer.IsValid()) return {};

		return shared.resources.RegisterMesh(vertexBuffer.bufferId, indexBuffer.bufferId, vertexCount, indexCount);
	}

	eastl::shared_ptr<IMeshUploadData> PrepareMesh(DiligentDX12SharedDevice& shared, const MeshData& meshData)
	{
		if (meshData.vertices.empty() || meshData.indices.empty())
			throw std::runtime_error("Mesh has no vertices or indices");

		auto prepared = eastl::make_shared<DiligentMeshUploadData>();
		prepared->vertexCount = static_cast<uint32_t>(meshData.vertices.size());
		prepared->indexCount = static_cast<uint32_t>(meshData.indices.size());
		if (!shared.UsesTransferQueue())
		{
			prepared->meshData = meshData;
			return prepared;
		}

		{
			NENE_PROFILE_SCOPE("Mesh Transfer Upload");
			shared.RunOnTransferQueue(
			    [&]()
			    {
				    prepared->vertexBuffer =
				        CreateBufferWithData(*shared.device, "Mesh Vertex Buffer", BIND_VERTEX_BUFFER,
				                             meshData.vertices.data(), meshData.vertices.size() * sizeof(Vertex),
				                             shared.transferContext,
				                             DiligentDX12SharedDevice::GraphicsAndTransferContextMask);
				    prepared->indexBuffer =
				        CreateBufferWithData(*shared.device, "Mesh Index Buffer", BIND_INDEX_BUFFER,
				                             meshData.indices.data(), meshData.indices.size() * sizeof(uint32_t),
				                             shared.transferContext,
				                             DiligentDX12SharedDevice::GraphicsAndTransferContextMask);
			    });
		}
		if (!prepared->vertexBuffer || !prepared->indexBuffer)
			throw std::runtime_error("Could not upload mesh buffers");
		prepared->vertexBuffer->SetState(RESOURCE_STATE_COMMON);
		prepared->indexBuffer->SetState(RESOURCE_STATE_COMMON);
		return prepared;
	}

	GPUMesh UploadMesh(DiligentDX12SharedDevice& shared, const IMeshUploadData& data)
	{
		NENE_PROFILE_SCOPE("Mesh Create");
		if (!shared.IsDeviceReady("UploadMesh")) return {};
		const auto* prepared = dynamic_cast<const DiligentMeshUploadData*>(&data);
		if (!prepared) return {};
		if (!prepared->vertexBuffer) return UploadMesh(shared, prepared->meshData);

		const GPUBufferId vertexBufferId = shared.resources.RegisterBuffer(prepared->vertexBuffer);
		const GPUBufferId indexBufferId = shared.resources.RegisterBuffer(prepared->indexBuffer);
		return shared.resources.RegisterMesh(vertexBufferId, indexBufferId, prepared->vertexCount, prepared->indexCount);
	}

	SkinGeometryBinding ResolveSkinGeometry(const eastl::shared_ptr<DiligentDX12SharedDevice>& shared,
	                                        const eastl::shared_ptr<const PackedSkinnedGeometry>& model,
	                                        ResourceLoadQueue& loads)
	{
		if (const auto cached = shared->resources.FindSkinGeometry(model.get())) return cached->binding;
		const auto entry = shared->resources.AddSkinGeometry(model);
		const eastl::weak_ptr<DiligentDX12ResourceStore::SkinGeometryEntry> pending(entry);
		const eastl::weak_ptr<DiligentDX12SharedDevice> domain(shared);
		const eastl::weak_ptr<const PackedSkinnedGeometry> version(model);
		const auto fail = [pending](const std::string& error)
		{
			if (const auto target = pending.lock())
			{
				target->binding = {};
				NENE_LOG_ERROR("Skin geometry loading failed: {}", error);
			}
		};
		if (!loads.Request(
		        "Skin geometry",
		        [pending, domain, version]() -> ResourceLoadQueue::Completion
		        {
			        const auto device = domain.lock();
			        const auto geometry = version.lock();
			        if (!device || !geometry) return {};
			        auto vertices = PackSkinVertices(*geometry);
			        if (device->UsesTransferQueue())
			        {
				        const auto uploaded = CreateSkinBuffers(device, *geometry, vertices, true);
				        return [pending, version, uploaded]()
				        {
					        if (const auto target = pending.lock(); target && !version.expired())
						        target->binding = {uploaded, ResourceLoadState::Ready};
				        };
			        }
			        return [pending, domain, version, vertices = std::move(vertices)]()
			        {
				        const auto target = pending.lock();
				        const auto device = domain.lock();
				        const auto geometry = version.lock();
				        if (!target || !device || !geometry) return;
				        const auto uploaded = CreateSkinBuffers(device, *geometry, vertices, false);
				        target->binding = {uploaded, ResourceLoadState::Ready};
			        };
		        },
		        fail))
			fail("Resource loader is stopping");
		return entry->binding;
	}

	eastl::shared_ptr<ITextureUploadData> PrepareTexture2D(DiligentDX12SharedDevice& shared, const TextureResource& texture)
	{
		NENE_PROFILE_SCOPE("Texture File Load");
		NENE_PROFILE_ZONE_TEXT(texture.path.data(), texture.path.size());
		TextureLoadInfo loadInfo{};
		loadInfo.IsSRGB = texture.isSrgb;
		auto prepared = eastl::make_shared<DiligentTextureUploadData>();
		std::ifstream file(PathFromUtf8(texture.path), std::ios::binary | std::ios::ate);
		const auto size = static_cast<std::streamsize>(file.tellg());
		if (size <= 0) throw std::runtime_error("Could not read texture: " + texture.path);
		auto bytes = DataBlobImpl::Create(static_cast<size_t>(size));
		file.seekg(0);
		if (!file.read(bytes->GetDataPtr<char>(), size))
			throw std::runtime_error("Could not read texture: " + texture.path);
		CreateTextureLoaderFromDataBlob(bytes.RawPtr(), loadInfo, &prepared->loader);
		if (!prepared->loader) throw std::runtime_error("Could not decode texture: " + texture.path);
		if (!shared.UsesTransferQueue()) return prepared;

		auto storageDesc = prepared->loader->GetTextureDesc();
		storageDesc.Format = ColorStorageFormat(storageDesc.Format);
		storageDesc.ImmediateContextMask = DiligentDX12SharedDevice::GraphicsAndTransferContextMask;
		auto textureData = prepared->loader->GetTextureData();
		textureData.pContext = shared.transferContext;
		{
			NENE_PROFILE_SCOPE("Texture Transfer Upload");
			NENE_PROFILE_ZONE_TEXT(texture.path.data(), texture.path.size());
			shared.RunOnTransferQueue(
			    [&]() { shared.device->CreateTexture(storageDesc, &textureData, &prepared->texture); });
		}
		if (!prepared->texture) throw std::runtime_error("Could not upload texture: " + texture.path);
		prepared->texture->SetState(RESOURCE_STATE_COMMON);
		return prepared;
	}

	GPUTexture CreateTexture2D(DiligentDX12SharedDevice& shared, const TextureResource& texture)
	{
		const auto prepared = PrepareTexture2D(shared, texture);
		return CreateTexture2D(shared, texture, *prepared);
	}

	GPUTexture CreateTexture2D(DiligentDX12SharedDevice& shared, const TextureResource& texture,
	                           const ITextureUploadData& data)
	{
		NENE_PROFILE_SCOPE("Texture Create");
		NENE_PROFILE_ZONE_TEXT(texture.path.data(), texture.path.size());
		if (!shared.IsDeviceReady("CreateTexture2D")) return {};
		const auto* prepared = dynamic_cast<const DiligentTextureUploadData*>(&data);
		if (!prepared || !prepared->loader) return {};
		const auto& textureLoader = prepared->loader;

		DiligentDX12Resources::UploadedTexture uploadedTexture{};
		const auto sourceFormat = textureLoader->GetTextureDesc().Format;
		uploadedTexture.texture = prepared->texture;
		if (!uploadedTexture.texture)
		{
			NENE_PROFILE_SCOPE("Texture Upload");
			auto storageDesc = textureLoader->GetTextureDesc();
			storageDesc.Format = ColorStorageFormat(sourceFormat);
			const auto textureData = textureLoader->GetTextureData();
			shared.device->CreateTexture(storageDesc, &textureData, &uploadedTexture.texture);
		}
		if (!uploadedTexture.texture)
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: failed to create GPU texture for '{}'", texture.path);
			return {};
		}

		uploadedTexture.filterMode = texture.filterMode;
		uploadedTexture.addressMode = texture.addressMode;
		uploadedTexture.shaderResourceView =
		    CreateColorView(*uploadedTexture.texture, TEXTURE_VIEW_SHADER_RESOURCE, sourceFormat);
		uploadedTexture.imguiView = CreateColorView(*uploadedTexture.texture, TEXTURE_VIEW_SHADER_RESOURCE,
		                                            ImGuiSamplingFormat(sourceFormat, shared.colorBufferFormat));
		if (!uploadedTexture.shaderResourceView || !uploadedTexture.imguiView)
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: texture '{}' has no shader resource view", texture.path);
			return {};
		}

		if (shared.immediateContext)
		{
			StateTransitionDesc barrier(uploadedTexture.texture, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_SHADER_RESOURCE,
			                            STATE_TRANSITION_FLAG_UPDATE_STATE);
			shared.immediateContext->TransitionResourceState(barrier);
		}

		const auto& textureDesc = uploadedTexture.texture->GetDesc();
		const TextureId textureId = shared.resources.RegisterTexture(std::move(uploadedTexture));
		NENE_LOG_INFO("DiligentDX12Adapter: uploaded texture {} '{}' ({}x{})", textureId.value, texture.path,
		              textureDesc.Width, textureDesc.Height);
		return GPUTexture{textureId, textureDesc.Width, textureDesc.Height};
	}

	GPUTexture CreatePlaceholderTexture(DiligentDX12SharedDevice& shared)
	{
		if (!shared.IsDeviceReady("CreatePlaceholderTexture")) return {};
		constexpr uint32_t kPixels[] = {0xFF555555, 0xFFBBBBBB, 0xFFBBBBBB, 0xFF555555};
		TextureDesc desc{};
		desc.Name = "Loading placeholder";
		desc.Type = RESOURCE_DIM_TEX_2D;
		desc.Width = desc.Height = 2;
		desc.Format = TEX_FORMAT_RGBA8_UNORM;
		desc.Usage = USAGE_IMMUTABLE;
		desc.BindFlags = BIND_SHADER_RESOURCE;
		TextureSubResData subresource{};
		subresource.pData = kPixels;
		subresource.Stride = 2 * sizeof(uint32_t);
		TextureData initialData{&subresource, 1};
		DiligentDX12Resources::UploadedTexture uploaded{};
		shared.device->CreateTexture(desc, &initialData, &uploaded.texture);
		if (!uploaded.texture) return {};
		uploaded.shaderResourceView = uploaded.texture->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
		uploaded.imguiView = uploaded.shaderResourceView;
		const TextureId id = shared.resources.RegisterTexture(std::move(uploaded));
		return {id, 2, 2};
	}

	eastl::shared_ptr<IShaderProgramUploadData> PrepareShaderProgram(
	    const DiligentDX12SharedDevice& shared, const ShaderProgramResource& shaderProgram)
	{
		NENE_PROFILE_SCOPE("Shader Program Compile");
		NENE_PROFILE_ZONE_TEXT(shaderProgram.vertexPath.data(), shaderProgram.vertexPath.size());
		NENE_PROFILE_ZONE_TEXT(shaderProgram.pixelPath.data(), shaderProgram.pixelPath.size());

		if (!shared.device || !shared.pipelinesCreated)
			throw std::runtime_error("Shader program requested before renderer initialization");

		auto prepared = eastl::make_shared<DiligentShaderProgramUploadData>();
		DiligentDX12PipelineFactory::CreateShaderProgramPipelines(shared, shaderProgram, prepared->program);
		return prepared;
	}

	GPUShaderProgram CreateShaderProgram(DiligentDX12SharedDevice& shared, const ShaderProgramResource& shaderProgram)
	{
		try
		{
			const auto prepared = PrepareShaderProgram(shared, shaderProgram);
			return CreateShaderProgram(shared, shaderProgram, *prepared);
		}
		catch (const std::exception& exception)
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: {}", exception.what());
			return {};
		}
	}

	GPUShaderProgram CreateShaderProgram(DiligentDX12SharedDevice& shared, const ShaderProgramResource& shaderProgram,
	                                      const IShaderProgramUploadData& data)
	{
		NENE_PROFILE_SCOPE("Shader Program Create");
		NENE_PROFILE_ZONE_TEXT(shaderProgram.vertexPath.data(), shaderProgram.vertexPath.size());

		if (!shared.device || !shared.pipelinesCreated)
		{
			NENE_LOG_ERROR("DiligentDX12Adapter: CreateShaderProgram called before renderer initialization");
			return {};
		}
		const auto* prepared = dynamic_cast<const DiligentShaderProgramUploadData*>(&data);
		if (!prepared) return {};

		if (!shared.resources.GetWhiteTextureId().IsValid())
		{
			TextureDesc desc{};
			desc.Name = "Material white texture";
			desc.Type = RESOURCE_DIM_TEX_2D;
			desc.Width = desc.Height = 1;
			desc.Format = TEX_FORMAT_RGBA8_UNORM;
			desc.BindFlags = BIND_SHADER_RESOURCE;
			desc.Usage = USAGE_IMMUTABLE;
			const uint32_t white = 0xffffffffu;
			TextureSubResData subresource{};
			subresource.pData = &white;
			subresource.Stride = sizeof(white);
			TextureData data{};
			data.pSubResources = &subresource;
			data.NumSubresources = 1;
			DiligentDX12Resources::UploadedTexture texture;
			shared.device->CreateTexture(desc, &data, &texture.texture);
			if (!texture.texture) return {};
			texture.shaderResourceView = texture.texture->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
			texture.imguiView = texture.shaderResourceView;
			shared.resources.RegisterWhiteTexture(std::move(texture));
		}

		auto uploadedShader = prepared->program;
		for (auto& pipelineState : uploadedShader.pipelineStates)
		{
			if (!pipelineState) return {};
			if (auto* constantsVariable = pipelineState->GetStaticVariableByName(SHADER_TYPE_VERTEX, "Constants"))
				constantsVariable->Set(shared.meshPipeline.constantBuffer);
		}
		for (auto& pipelineState : uploadedShader.skinPipelineStates)
		{
			if (!pipelineState) continue;
			if (auto* variable = pipelineState->GetStaticVariableByName(SHADER_TYPE_VERTEX, "Constants");
			    variable && shared.skinMeshPipeline.constantBuffer)
				variable->Set(shared.skinMeshPipeline.constantBuffer);
			else
				pipelineState.Release();
		}

		const ShaderId shaderId = shared.resources.RegisterShaderProgram(std::move(uploadedShader));
		NENE_LOG_INFO("DiligentDX12Adapter: created shader program {}", shaderId.value);
		return GPUShaderProgram{shaderId};
	}

} // namespace NeneEngine::DiligentDX12ResourceUploader
