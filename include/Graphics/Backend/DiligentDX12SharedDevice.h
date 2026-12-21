// DiligentDX12SharedDevice.h

#pragma once

#include "Graphics/Runtime/RenderTypes.h"

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Fence.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/TextureView.h"

#include <EASTL/array.h>
#include <EASTL/functional.h>
#include <EASTL/unordered_map.h>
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
			std::array<Diligent::RefCntAutoPtr<Diligent::IPipelineState>, SamplerVariantCount> pipelineStates;
			eastl::unordered_map<uint32_t, Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding>> srbsByTexture;
		};

		~DiligentDX12SharedDevice();

		bool InitializeDevice(Diligent::IEngineFactoryD3D12& factory,
		                      Diligent::ADAPTER_TYPE adapterType = Diligent::ADAPTER_TYPE_UNKNOWN);
		bool InitializePipelines(Diligent::TEXTURE_FORMAT colorFormat, Diligent::TEXTURE_FORMAT depthFormat);
		void SetTransferQueueEnabled(bool enabled);
		void RunOnTransferQueue(const eastl::function<void()>& record);
		[[nodiscard]] bool UsesTransferQueue() const;

		Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
		Diligent::RefCntAutoPtr<Diligent::IDeviceContext> immediateContext;
		Diligent::RefCntAutoPtr<Diligent::IDeviceContext> transferContext;

	  private:
		Diligent::RefCntAutoPtr<Diligent::IFence> transferFence;
		uint64_t nextTransferFenceValue = 1;
		std::mutex transferMutex;
		std::atomic<bool> transferEnabled{true};
		std::atomic<uint32_t> transferUploadsInFlight{0};

	  public:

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

} // namespace NeneEngine
