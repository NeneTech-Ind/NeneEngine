// DiligentDX12DrawExecutor.h

#pragma once

#include "Graphics/Backend/DiligentDX12DrawPreparation.h"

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

		void DrawMesh(const DiligentDX12SharedDevice& shared, const DiligentDX12FrameGeometry& frameGeometry,
		              const DiligentDX12DrawPreparation::PreparedDraw& draw, DrawExecutionState& state);
		void DrawPrimitive(const DiligentDX12SharedDevice& shared, const RenderItem& item, DrawExecutionState& state);

	} // namespace DiligentDX12DrawExecutor

} // namespace NeneEngine
