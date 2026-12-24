// DiligentDX12SharedDevice.cpp

#include "Graphics/Backend/DiligentDX12SharedDevice.h"

#include "DiligentDX12PipelineFactory.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngineD3D12/interface/EngineFactoryD3D12.h"

#include "Core/NeneLogger.h"
#include "Core/Profiler.h"

#include <EASTL/algorithm.h>
#include <EASTL/vector.h>

namespace NeneEngine
{

	using namespace Diligent;

	namespace
	{
#ifdef NDEBUG
		constexpr bool kEnableGpuValidation = false;
#else
		constexpr bool kEnableGpuValidation = true;
#endif
		constexpr Uint8 kGraphicsQueueId = 0;
		constexpr Uint8 kTransferQueueId = 2;
	} // namespace

	DiligentDX12SharedDevice::~DiligentDX12SharedDevice()
	{
		if (transferContext) transferContext->Flush();
		if (immediateContext) immediateContext->Flush();
		if (device) device->IdleGPU();
	}

	bool DiligentDX12SharedDevice::InitializeDevice(IEngineFactoryD3D12& factory, ADAPTER_TYPE adapterType)
	{
		if (device && immediateContext)
			return adapterType == ADAPTER_TYPE_UNKNOWN || device->GetAdapterInfo().Type == adapterType;

		EngineD3D12CreateInfo engineCreateInfo{};
		engineCreateInfo.EnableValidation = kEnableGpuValidation;
		if (adapterType != ADAPTER_TYPE_UNKNOWN)
		{
			if (!factory.LoadD3D12()) return false;
			Uint32 count = 0;
			factory.EnumerateAdapters(Version{11, 0}, count, nullptr);
			eastl::vector<GraphicsAdapterInfo> adapters(count);
			factory.EnumerateAdapters(Version{11, 0}, count, adapters.data());
			const auto adapter = eastl::find_if(adapters.begin(), adapters.end(),
			                                  [adapterType](const auto& info) { return info.Type == adapterType; });
			if (adapter == adapters.end())
			{
				NENE_LOG_ERROR("No D3D12 adapter of the requested type is available");
				return false;
			}
			engineCreateInfo.AdapterId = static_cast<Uint32>(adapter - adapters.begin());
		}

		const ImmediateContextCreateInfo contextInfos[] = {{"Graphics", kGraphicsQueueId},
		                                                   {"Transfer", kTransferQueueId}};
		engineCreateInfo.NumImmediateContexts = adapterType == ADAPTER_TYPE_SOFTWARE ? 1 : _countof(contextInfos);
		engineCreateInfo.pImmediateContextInfo = contextInfos;
		IDeviceContext* contexts[_countof(contextInfos)] = {};
		factory.CreateDeviceAndContextsD3D12(engineCreateInfo, &device, contexts);
		immediateContext.Attach(contexts[0]);
		transferContext.Attach(contexts[1]);

		if (!device || !immediateContext)
		{
			NENE_LOG_WARN("DiligentDX12Adapter: could not create a transfer queue, using the graphics queue only");
			transferContext.Release();
			immediateContext.Release();
			device.Release();
			engineCreateInfo.NumImmediateContexts = 0;
			engineCreateInfo.pImmediateContextInfo = nullptr;
			factory.CreateDeviceAndContextsD3D12(engineCreateInfo, &device, &immediateContext);
		}

		if (!device || !immediateContext)
		{
			NENE_LOG_ERROR("Failed to create D3D12 device and immediate context");
			immediateContext.Release();
			device.Release();
			return false;
		}

		if (transferContext)
		{
			FenceDesc fenceDesc{};
			fenceDesc.Name = "Transfer Upload Fence";
			fenceDesc.Type = FENCE_TYPE_CPU_WAIT_ONLY;
			device->CreateFence(fenceDesc, &transferFence);
			if (!transferFence)
			{
				NENE_LOG_WARN(
				    "DiligentDX12Adapter: could not create the transfer fence, using the graphics queue only");
				transferContext.Release();
			}
		}

		NENE_LOG_INFO("DiligentDX12Adapter: created shared D3D12 device (validation={}, transfer queue={})",
		              kEnableGpuValidation, static_cast<bool>(transferContext));
		return true;
	}

	bool DiligentDX12SharedDevice::InitializePipelines(TEXTURE_FORMAT colorFormat, TEXTURE_FORMAT depthFormat)
	{
		if (pipelinesCreated)
		{
			if (colorFormat == colorBufferFormat && depthFormat == depthBufferFormat) return true;

			NENE_LOG_ERROR("DiligentDX12Adapter: swap chain formats do not match the shared pipelines");
			return false;
		}

		colorBufferFormat = colorFormat;
		depthBufferFormat = depthFormat;

		if (!DiligentDX12PipelineFactory::CreateBuiltinPipelines(*this))
		{
			NENE_LOG_ERROR("Failed to create D3D12 render resources");
			return false;
		}

		pipelinesCreated = true;
		return true;
	}

	bool DiligentDX12SharedDevice::IsDeviceReady(const char* operation) const
	{
		if (device) return true;

		NENE_LOG_ERROR("DiligentDX12Adapter: {} called before device initialization", operation);
		return false;
	}

	void DiligentDX12SharedDevice::SetTransferQueueEnabled(bool enabled)
	{
		transferEnabled.store(enabled, std::memory_order_relaxed);
	}

	void DiligentDX12SharedDevice::RetireTransferResources()
	{
		if (!transferContext) return;
		std::scoped_lock lock(transferMutex);
		transferContext->WaitForIdle();
	}

	bool DiligentDX12SharedDevice::UsesTransferQueue() const
	{
		return device && transferContext && transferEnabled.load(std::memory_order_relaxed);
	}

	void DiligentDX12SharedDevice::RunOnTransferQueue(const eastl::function<void()>& record)
	{
		NENE_PROFILE_PLOT("Transfer Uploads In Flight", transferUploadsInFlight.fetch_add(1) + 1);
		uint64_t value = 0;
		{
			NENE_PROFILE_SCOPE("Transfer Queue Submit");
			std::scoped_lock lock(transferMutex);
			record();
			value = nextTransferFenceValue++;
			transferContext->EnqueueSignal(transferFence, value);
			transferContext->Flush();
			transferContext->FinishFrame();
		}
		{
			NENE_PROFILE_SCOPE("Transfer Fence Wait");
			transferFence->Wait(value);
		}
		NENE_PROFILE_PLOT("Transfer Uploads In Flight", transferUploadsInFlight.fetch_sub(1) - 1);
	}

} // namespace NeneEngine
