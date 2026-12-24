// IRenderAdapter.h

#pragma once

#include "Core/ResourceLoadQueue.h"
#include "Graphics/Runtime/RenderTypes.h"

#include <EASTL/span.h>
#include <Windows.h>
#include <cstdint>

#include <glm/glm.hpp>

namespace NeneEngine
{
	class PackedSkinnedGeometry;

	struct SkinGeometryBinding
	{
		eastl::shared_ptr<const IGPUSkinGeometry> geometry;
		ResourceLoadState state = ResourceLoadState::Failed;
	};

	class IRenderAdapter
	{
	  public:
		virtual ~IRenderAdapter() = default;

		virtual bool Init(HWND hwnd, uint32_t width, uint32_t height) = 0;
		virtual void Shutdown() = 0;

		// Returned ids are backend-local GPU handles, not serialized asset identifiers.
		virtual GPUBuffer CreateVertexBuffer(const void* vertexData, uint64_t sizeBytes, uint32_t vertexCount) = 0;
		virtual GPUBuffer CreateIndexBuffer(const uint32_t* indices, uint32_t indexCount) = 0;
		virtual GPUMesh UploadMesh(const MeshData& meshData) = 0;
		virtual eastl::shared_ptr<IMeshUploadData> PrepareMesh(const MeshData& meshData) const = 0;
		virtual GPUMesh UploadMesh(const IMeshUploadData& data) = 0;
		[[nodiscard]] virtual bool SupportsSkinGeometry() const { return false; }
		[[nodiscard]] virtual bool SupportsSkinMaterial(ShaderId, TextureId) { return false; }
		[[nodiscard]] virtual bool ReserveSkinPalettes(size_t) { return false; }
		[[nodiscard]] virtual SkinGeometryBinding ResolveSkinGeometry(
		    const eastl::shared_ptr<const PackedSkinnedGeometry>& /*model*/, ResourceLoadQueue& /*loads*/)
		{
			return {};
		}
		virtual GPUTexture CreateTexture2D(const TextureResource& texture) = 0;
		virtual eastl::shared_ptr<ITextureUploadData> PrepareTexture2D(const TextureResource& texture) const = 0;
		virtual GPUTexture CreateTexture2D(const TextureResource& texture, const ITextureUploadData& data) = 0;
		virtual GPUTexture CreatePlaceholderTexture() = 0;
		virtual GPUShaderProgram CreateShaderProgram(const ShaderProgramResource& shaderProgram) = 0;
		virtual eastl::shared_ptr<IShaderProgramUploadData> PrepareShaderProgram(
		    const ShaderProgramResource& shaderProgram) const = 0;
		virtual GPUShaderProgram CreateShaderProgram(const ShaderProgramResource& shaderProgram,
		                                             const IShaderProgramUploadData& data) = 0;
		virtual RenderTarget CreateRenderTarget(uint32_t width, uint32_t height) = 0;
		virtual void DestroyRenderTarget(RenderTargetId target) = 0;
		// An invalid id selects the swap chain. Targets are local to this adapter.
		virtual void SetRenderTarget(RenderTargetId target) = 0;
		[[nodiscard]] virtual RenderTargetId GetRenderTarget() const = 0;
		// Opaque handles understood by the matching ImGui backend; never serialize these.
		[[nodiscard]] virtual uintptr_t GetRenderTargetTextureHandle(RenderTargetId target) const = 0;
		[[nodiscard]] virtual uintptr_t GetTextureHandle(TextureId texture) const = 0;

		[[nodiscard]] virtual uintptr_t GetResourceDomainKey() const { return reinterpret_cast<uintptr_t>(this); }
		[[nodiscard]] virtual bool HasTransferQueue() const { return false; }
		[[nodiscard]] virtual bool IsTransferQueueEnabled() const { return false; }
		virtual void SetTransferQueueEnabled(bool /*enabled*/) {}

		virtual bool BeginDebugGroup(const char* /*name*/) { return false; }
		virtual void EndDebugGroup() {}
		virtual void InsertDebugLabel(const char* /*name*/) {}

		virtual void BeginFrame() = 0;
		virtual void SubmitRenderItem(const RenderItem& item) = 0;
		// Items are copied into the current frame before this call returns.
		virtual void SubmitRenderItems(eastl::span<const RenderItem> items);
		virtual void SetRenderSortingEnabled(bool /*enabled*/) {}
		[[nodiscard]] virtual RenderSubmissionStats GetRenderSubmissionStats() const { return {}; }

		virtual void DrawDebugLine(const glm::vec3& from, const glm::vec3& to, const glm::vec4& color,
		                           const glm::mat4& viewProjection);
		virtual void DrawDebugAABB(const glm::vec3& min, const glm::vec3& max, const glm::vec4& color,
		                           const glm::mat4& viewProjection);
		virtual void EndFrame() = 0;
		virtual void Present(uint32_t syncInterval) = 0;

		virtual void Resize(uint32_t width, uint32_t height) = 0;
		virtual void SetClearColor(const glm::vec4& color) = 0;

	  protected:
		virtual void SubmitDebugLine(const RenderItem& item) { SubmitRenderItem(item); }
	};

} // namespace NeneEngine
