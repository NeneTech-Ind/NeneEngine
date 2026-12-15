// DiligentDX12Adapter.h

#pragma once

#include "Graphics/Backend/IRenderAdapter.h"

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Fence.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/SwapChain.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/TextureView.h"

#include <EASTL/array.h>
#include <EASTL/functional.h>
#include <EASTL/shared_ptr.h>
#include <EASTL/unordered_map.h>
#include <EASTL/unordered_set.h>
#include <EASTL/vector.h>
#include <array>
#include <atomic>
#include <mutex>

namespace Diligent
{
	struct IEngineFactoryD3D12;
}

namespace NeneEngine
{

	struct DiligentDX12SharedDevice
	{
		static constexpr size_t PrimitiveTypeCount = static_cast<size_t>(PrimitiveType::DebugLine) + 1;
		static constexpr size_t SamplerVariantCount = 4;

		struct DrawPipeline
		{
			Diligent::RefCntAutoPtr<Diligent::IPipelineState> pipelineState;
			Diligent::RefCntAutoPtr<Diligent::IBuffer> constantBuffer;
			Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> shaderResourceBinding;
		};

		struct UploadedMesh
		{
			Diligent::RefCntAutoPtr<Diligent::IBuffer> vertexBuffer;
			Diligent::RefCntAutoPtr<Diligent::IBuffer> indexBuffer;
			uint32_t indexCount = 0;
		};

		struct UploadedTexture
		{
			Diligent::RefCntAutoPtr<Diligent::ITexture> texture;
			Diligent::RefCntAutoPtr<Diligent::ITextureView> shaderResourceView;
			Diligent::RefCntAutoPtr<Diligent::ITextureView> imguiView;
			TextureFilterMode filterMode = TextureFilterMode::Linear;
			TextureAddressMode addressMode = TextureAddressMode::Wrap;
		};

		struct UploadedShaderProgram
		{
			// Immutable samplers require separate PSOs for nearest and linear texture filtering.
			std::array<Diligent::RefCntAutoPtr<Diligent::IPipelineState>, SamplerVariantCount> pipelineStates;
			eastl::unordered_map<uint32_t, Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding>> srbsByTexture;
		};

		~DiligentDX12SharedDevice();

		bool InitializeDevice(Diligent::IEngineFactoryD3D12& factory,
		                      Diligent::ADAPTER_TYPE adapterType = Diligent::ADAPTER_TYPE_UNKNOWN);
		bool InitializePipelines(Diligent::TEXTURE_FORMAT colorFormat, Diligent::TEXTURE_FORMAT depthFormat);
		void RunOnTransferQueue(const eastl::function<void()>& record);
		[[nodiscard]] bool UsesTransferQueue() const;

		Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
		Diligent::RefCntAutoPtr<Diligent::IDeviceContext> immediateContext;
		Diligent::RefCntAutoPtr<Diligent::IDeviceContext> transferContext;
		Diligent::RefCntAutoPtr<Diligent::IFence> transferFence;
		uint64_t nextTransferFenceValue = 1;
		std::mutex transferMutex;
		std::atomic<bool> transferEnabled{true};
		std::atomic<uint32_t> transferUploadsInFlight{0};

		Diligent::TEXTURE_FORMAT colorBufferFormat = Diligent::TEX_FORMAT_UNKNOWN;
		Diligent::TEXTURE_FORMAT depthBufferFormat = Diligent::TEX_FORMAT_UNKNOWN;
		bool pipelinesCreated = false;

		eastl::array<DrawPipeline, PrimitiveTypeCount> primitivePipelines;
		DrawPipeline meshPipeline;

		eastl::unordered_map<uint32_t, Diligent::RefCntAutoPtr<Diligent::IBuffer>> uploadedBuffers;
		eastl::unordered_map<uint32_t, UploadedMesh> uploadedMeshes;
		eastl::unordered_map<uint32_t, UploadedTexture> uploadedTextures;
		eastl::unordered_map<uint32_t, UploadedShaderProgram> uploadedShaderPrograms;
		uint32_t nextBufferId = 1;
		uint32_t nextMeshId = 1;
		uint32_t nextTextureId = 1;
		uint32_t nextShaderId = 1;
		TextureId whiteTextureId{};

	  private:
		bool CreatePrimitivePipeline(PrimitiveType primitiveType, const char* name, const char* vertexShaderBody);
		bool CreateMeshPipeline();
	};

	class DiligentDX12Adapter final : public IRenderAdapter
	{
	  public:
		explicit DiligentDX12Adapter(eastl::shared_ptr<DiligentDX12SharedDevice> sharedDevice);
		~DiligentDX12Adapter() override;

		bool Init(HWND hwnd, uint32_t width, uint32_t height) override;
		bool InitOffscreen(uint32_t width, uint32_t height,
		                   Diligent::ADAPTER_TYPE adapterType = Diligent::ADAPTER_TYPE_SOFTWARE);
		[[nodiscard]] RenderTargetImage ReadRenderTarget(RenderTargetId target);
		void Shutdown() override;

		GPUBuffer CreateVertexBuffer(const void* vertexData, uint64_t sizeBytes, uint32_t vertexCount) override;
		GPUBuffer CreateIndexBuffer(const uint32_t* indices, uint32_t indexCount) override;
		GPUMesh UploadMesh(const MeshData& meshData) override;
		eastl::shared_ptr<IMeshUploadData> PrepareMesh(const MeshData& meshData) const override;
		GPUMesh UploadMesh(const IMeshUploadData& data) override;
		GPUTexture CreateTexture2D(const TextureResource& texture) override;
		eastl::shared_ptr<ITextureUploadData> PrepareTexture2D(const TextureResource& texture) const override;
		GPUTexture CreateTexture2D(const TextureResource& texture, const ITextureUploadData& data) override;
		GPUTexture CreatePlaceholderTexture() override;
		GPUShaderProgram CreateShaderProgram(const ShaderProgramResource& shaderProgram) override;
		eastl::shared_ptr<IShaderProgramUploadData> PrepareShaderProgram(
		    const ShaderProgramResource& shaderProgram) const override;
		GPUShaderProgram CreateShaderProgram(const ShaderProgramResource& shaderProgram,
		                                     const IShaderProgramUploadData& data) override;
		RenderTarget CreateRenderTarget(uint32_t width, uint32_t height) override;
		void DestroyRenderTarget(RenderTargetId target) override;
		void SetRenderTarget(RenderTargetId target) override;
		[[nodiscard]] RenderTargetId GetRenderTarget() const override { return m_activeTarget; }
		[[nodiscard]] uintptr_t GetRenderTargetTextureHandle(RenderTargetId target) const override;
		[[nodiscard]] uintptr_t GetTextureHandle(TextureId texture) const override;
		[[nodiscard]] uintptr_t GetResourceDomainKey() const override;
		[[nodiscard]] bool HasTransferQueue() const override;
		[[nodiscard]] bool IsTransferQueueEnabled() const override;
		void SetTransferQueueEnabled(bool enabled) override;
		bool BeginDebugGroup(const char* name) override;
		void EndDebugGroup() override;
		void InsertDebugLabel(const char* name) override;
		void BeginFrame() override;
		void SubmitRenderItem(const RenderItem& item) override;
		void SubmitRenderItems(eastl::span<const RenderItem> items) override;
		void SetRenderSortingEnabled(bool enabled) override { m_sortRenderItems = enabled; }
		[[nodiscard]] RenderSubmissionStats GetRenderSubmissionStats() const override { return m_submissionStats; }
		void EndFrame() override;
		void Present(uint32_t syncInterval) override;
		void Resize(uint32_t width, uint32_t height) override;
		void SetClearColor(const glm::vec4& color) override;

		[[nodiscard]] Diligent::IRenderDevice* GetDevice() const { return m_shared->device; }
		[[nodiscard]] Diligent::IDeviceContext* GetImmediateContext() const { return m_shared->immediateContext; }
		[[nodiscard]] Diligent::ISwapChain* GetSwapChain() const { return m_swapChain; }

	  private:
		using DrawPipeline = DiligentDX12SharedDevice::DrawPipeline;
		using UploadedMesh = DiligentDX12SharedDevice::UploadedMesh;
		using UploadedShaderProgram = DiligentDX12SharedDevice::UploadedShaderProgram;

		[[nodiscard]] bool IsDeviceReady(const char* operation) const;
		[[nodiscard]] GPUBufferId CreateImmutableBuffer(const char* name, Diligent::BIND_FLAGS bindFlags,
		                                                const void* data, uint64_t sizeBytes);
		[[nodiscard]] GPUBufferId RegisterBuffer(Diligent::RefCntAutoPtr<Diligent::IBuffer> buffer);
		[[nodiscard]] GPUMesh RegisterMesh(GPUBufferId vertexBufferId, GPUBufferId indexBufferId, uint32_t vertexCount,
		                                   uint32_t indexCount);
		void SubmitDebugLine(const RenderItem& item) override;
		struct DrawState
		{
			Diligent::IPipelineState* pipeline = nullptr;
			const void* geometry = nullptr;
			Diligent::IShaderResourceBinding* shaderResourceBinding = nullptr;
			uint32_t drawCalls = 0;
			uint32_t stateChanges = 0;
		};

		struct FrameMeshRange
		{
			uint64_t vertexOffset = 0;
			uint64_t indexOffset = 0;
			uint32_t indexCount = 0;
		};

		struct PreparedDraw
		{
			const RenderItem* item = nullptr;
			const UploadedMesh* mesh = nullptr;
			FrameMeshRange frameMesh;
			Diligent::IPipelineState* pipeline = nullptr;
			Diligent::IShaderResourceBinding* shaderResourceBinding = nullptr;
			TextureId textureId{};
			float depth = 0.0f;
			size_t submissionIndex = 0;
		};

		void UploadFrameMeshes();
		[[nodiscard]] PreparedDraw PrepareDraw(size_t index);
		void PrepareSortedDraws();
		void DrawScene(DrawState& state);
		void DrawSceneItem(const PreparedDraw& draw, DrawState& state);
		void BindDrawState(DrawState& state, Diligent::IPipelineState* pipeline, const void* geometry,
		                   Diligent::IShaderResourceBinding* shaderResourceBinding);
		void DrawMesh(const PreparedDraw& draw, DrawState& state);
		void DrawPrimitive(const RenderItem& item, DrawState& state);
		[[nodiscard]] bool WriteDrawConstants(Diligent::IBuffer* constantBuffer, const RenderItem& item);
		[[nodiscard]] Diligent::IShaderResourceBinding* GetShaderResourceBinding(UploadedShaderProgram& shaderProgram,
		                                                                         TextureId textureId);

		eastl::shared_ptr<DiligentDX12SharedDevice> m_shared;
		struct OffscreenTarget
		{
			Diligent::RefCntAutoPtr<Diligent::ITexture> color;
			Diligent::RefCntAutoPtr<Diligent::ITexture> depth;
			Diligent::RefCntAutoPtr<Diligent::ITextureView> renderTargetView;
			Diligent::RefCntAutoPtr<Diligent::ITextureView> imguiView;
		};
		eastl::unordered_map<uint32_t, OffscreenTarget> m_renderTargets;
		RenderTargetId m_activeTarget{};
		uint32_t m_nextTargetId = 1;
		Diligent::RefCntAutoPtr<Diligent::ISwapChain> m_swapChain;
		eastl::vector<RenderItem> m_renderQueue;
		Diligent::RefCntAutoPtr<Diligent::IBuffer> m_frameVertices;
		Diligent::RefCntAutoPtr<Diligent::IBuffer> m_frameIndices;
		eastl::vector<FrameMeshRange> m_frameMeshRanges;
		eastl::vector<RenderItem> m_debugLines;
		eastl::vector<PreparedDraw> m_preparedDraws;
		RenderSubmissionStats m_submissionStats;
		bool m_frameActive = false;
		bool m_sortRenderItems = true;
		eastl::unordered_set<uint64_t> m_reportedTextureFallbacks;
		glm::vec4 m_clearColor{0.1f, 0.1f, 0.2f, 1.0f};
	};

} // namespace NeneEngine
