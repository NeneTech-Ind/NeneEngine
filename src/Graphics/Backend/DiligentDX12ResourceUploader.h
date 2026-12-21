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

		[[nodiscard]] eastl::shared_ptr<ITextureUploadData> PrepareTexture2D(DiligentDX12SharedDevice& shared,
		                                                                    const TextureResource& texture);
		[[nodiscard]] GPUTexture CreateTexture2D(DiligentDX12SharedDevice& shared, const TextureResource& texture);
		[[nodiscard]] GPUTexture CreateTexture2D(DiligentDX12SharedDevice& shared, const TextureResource& texture,
		                                         const ITextureUploadData& data);
		[[nodiscard]] GPUTexture CreatePlaceholderTexture(DiligentDX12SharedDevice& shared);

		[[nodiscard]] eastl::shared_ptr<IShaderProgramUploadData> PrepareShaderProgram(
		    const DiligentDX12SharedDevice& shared, const ShaderProgramResource& shaderProgram);
		[[nodiscard]] GPUShaderProgram CreateShaderProgram(DiligentDX12SharedDevice& shared,
		                                                   const ShaderProgramResource& shaderProgram);
		[[nodiscard]] GPUShaderProgram CreateShaderProgram(DiligentDX12SharedDevice& shared,
		                                                   const ShaderProgramResource& shaderProgram,
		                                                   const IShaderProgramUploadData& data);

	} // namespace DiligentDX12ResourceUploader

} // namespace NeneEngine
