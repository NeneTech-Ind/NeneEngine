// DiligentDX12SharedDevice.h

#pragma once

#include "Graphics/Backend/DiligentDX12ResourceStore.h"
#include "Graphics/Runtime/RenderTypes.h"

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Fence.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"

#include <EASTL/array.h>
#include <EASTL/functional.h>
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
		static constexpr Diligent::Uint64 GraphicsAndTransferContextMask = 0b11;
		static constexpr size_t PrimitiveTypeCount = static_cast<size_t>(PrimitiveType::DebugLine) + 1;

		struct DrawPipeline
		{
			Diligent::RefCntAutoPtr<Diligent::IPipelineState> pipelineState;
			Diligent::RefCntAutoPtr<Diligent::IBuffer> constantBuffer;
			Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> shaderResourceBinding;
		};

		~DiligentDX12SharedDevice();

		bool InitializeDevice(Diligent::IEngineFactoryD3D12& factory,
		                      Diligent::ADAPTER_TYPE adapterType = Diligent::ADAPTER_TYPE_UNKNOWN);
		bool InitializePipelines(Diligent::TEXTURE_FORMAT colorFormat, Diligent::TEXTURE_FORMAT depthFormat);
		[[nodiscard]] bool IsDeviceReady(const char* operation) const;
		void SetTransferQueueEnabled(bool enabled);
		void RunOnTransferQueue(const eastl::function<void()>& record);
		void RetireTransferResources();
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
		DrawPipeline skinMeshPipeline;

		DiligentDX12ResourceStore resources;
	};

} // namespace NeneEngine
