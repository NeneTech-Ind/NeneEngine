// DiligentDX12ResourceUploader.h

#pragma once

#include "Graphics/Runtime/RenderTypes.h"

namespace NeneEngine
{

	struct DiligentDX12SharedDevice;

	namespace DiligentDX12ResourceUploader
	{

		[[nodiscard]] GPUBuffer CreateVertexBuffer(DiligentDX12SharedDevice& shared, const void* vertexData,
		                                           uint64_t sizeBytes, uint32_t vertexCount);
		[[nodiscard]] GPUBuffer CreateIndexBuffer(DiligentDX12SharedDevice& shared, const uint32_t* indices,
		                                          uint32_t indexCount);
		[[nodiscard]] GPUMesh UploadMesh(DiligentDX12SharedDevice& shared, const MeshData& meshData);
		[[nodiscard]] eastl::shared_ptr<IMeshUploadData> PrepareMesh(DiligentDX12SharedDevice& shared,
		                                                           const MeshData& meshData);
		[[nodiscard]] GPUMesh UploadMesh(DiligentDX12SharedDevice& shared, const IMeshUploadData& data);

	} // namespace DiligentDX12ResourceUploader

} // namespace NeneEngine
