// DiligentDX12ResourceUploader.cpp

#include "DiligentDX12ResourceUploader.h"

#include "Core/NeneLogger.h"
#include "Core/Profiler.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"

#include <stdexcept>

namespace NeneEngine::DiligentDX12ResourceUploader
{

	using namespace Diligent;

	namespace
	{
		RefCntAutoPtr<IBuffer> CreateBufferWithData(IRenderDevice& device, const char* name,
		                                            Diligent::BIND_FLAGS bindFlags, const void* data,
		                                            uint64_t sizeBytes, IDeviceContext* context = nullptr,
		                                            Uint64 contextMask = BufferDesc{}.ImmediateContextMask)
		{
			BufferDesc bufferDesc{};
			bufferDesc.Name = name;
			bufferDesc.BindFlags = bindFlags;
			bufferDesc.Usage = USAGE_IMMUTABLE;
			bufferDesc.Size = sizeBytes;
			bufferDesc.ImmediateContextMask = contextMask;

			BufferData bufferData{};
			bufferData.pData = data;
			bufferData.DataSize = sizeBytes;
			bufferData.pContext = context;

			RefCntAutoPtr<IBuffer> buffer;
			device.CreateBuffer(bufferDesc, &bufferData, &buffer);
			return buffer;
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

		GPUBufferId CreateImmutableBuffer(DiligentDX12SharedDevice& shared, const char* name,
		                                  BIND_FLAGS bindFlags, const void* data, uint64_t sizeBytes)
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

} // namespace NeneEngine::DiligentDX12ResourceUploader
