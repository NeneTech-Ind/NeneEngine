// DiligentDX12DrawExecutor.h

#pragma once

#include <cstdint>

namespace Diligent
{
	struct IBuffer;
	struct IDeviceContext;
	struct IPipelineState;
	struct IShaderResourceBinding;
}

namespace NeneEngine
{

	struct RenderItem;

	namespace DiligentDX12DrawExecutor
	{

		struct DrawExecutionState
		{
			Diligent::IPipelineState* pipeline = nullptr;
			const void* geometry = nullptr;
			Diligent::IShaderResourceBinding* shaderResourceBinding = nullptr;
			uint32_t drawCalls = 0;
			uint32_t stateChanges = 0;
		};

		void BindDrawState(Diligent::IDeviceContext& context, DrawExecutionState& state, Diligent::IPipelineState* pipeline,
		                   const void* geometry, Diligent::IShaderResourceBinding* shaderResourceBinding);
		[[nodiscard]] bool WriteDrawConstants(Diligent::IDeviceContext& context, Diligent::IBuffer* constantBuffer,
		                                      const RenderItem& item);

	} // namespace DiligentDX12DrawExecutor

} // namespace NeneEngine
