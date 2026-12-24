#pragma once

#include "Graphics/Backend/IRenderAdapter.h"

namespace NeneEngine::Tests
{
	class TestRenderAdapter : public IRenderAdapter
	{
	  public:
		bool rejectUpload = false;
		size_t uploadAttempts = 0;

		bool Init(HWND, uint32_t, uint32_t) override { return true; }
		void Shutdown() override {}
		GPUBuffer CreateVertexBuffer(const void*, uint64_t, uint32_t) override { return {}; }
		GPUBuffer CreateIndexBuffer(const uint32_t*, uint32_t) override { return {}; }
		GPUMesh UploadMesh(const MeshData&) override { return GPUMesh{MeshId{++m_nextId}}; }
		eastl::shared_ptr<IMeshUploadData> PrepareMesh(const MeshData&) const override
		{
			return eastl::make_shared<IMeshUploadData>();
		}
		GPUMesh UploadMesh(const IMeshUploadData&) override
		{
			++uploadAttempts;
			return rejectUpload ? GPUMesh{} : GPUMesh{MeshId{++m_nextId}};
		}
		GPUTexture CreateTexture2D(const TextureResource&) override { return {}; }
		eastl::shared_ptr<ITextureUploadData> PrepareTexture2D(const TextureResource&) const override { return {}; }
		GPUTexture CreateTexture2D(const TextureResource&, const ITextureUploadData&) override { return {}; }
		GPUTexture CreatePlaceholderTexture() override { return {}; }
		GPUShaderProgram CreateShaderProgram(const ShaderProgramResource&) override { return {}; }
		eastl::shared_ptr<IShaderProgramUploadData> PrepareShaderProgram(const ShaderProgramResource&) const override
		{
			return {};
		}
		GPUShaderProgram CreateShaderProgram(const ShaderProgramResource&, const IShaderProgramUploadData&) override
		{
			return {};
		}
		RenderTarget CreateRenderTarget(uint32_t, uint32_t) override { return {}; }
		void DestroyRenderTarget(RenderTargetId) override {}
		void SetRenderTarget(RenderTargetId) override {}
		RenderTargetId GetRenderTarget() const override { return {}; }
		uintptr_t GetRenderTargetTextureHandle(RenderTargetId) const override { return 0; }
		uintptr_t GetTextureHandle(TextureId) const override { return 0; }
		void BeginFrame() override {}
		void SubmitRenderItem(const RenderItem&) override {}
		void EndFrame() override {}
		void Present(uint32_t) override {}
		void Resize(uint32_t, uint32_t) override {}
		void SetClearColor(const glm::vec4&) override {}

	  private:
		uint32_t m_nextId = 0;
	};
}
