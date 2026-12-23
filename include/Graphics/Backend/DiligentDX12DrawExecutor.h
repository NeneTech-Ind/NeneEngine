// DiligentDX12DrawExecutor.h

#pragma once

#include "Graphics/Backend/DiligentDX12DrawPreparation.h"

#include <EASTL/span.h>

namespace NeneEngine
{

	class IRenderAdapter;

	namespace DiligentDX12DrawExecutor
	{

		void Execute(DiligentDX12SharedDevice& shared, DiligentDX12FrameGeometry& frameGeometry,
		             DiligentDX12FrameSkinPalettes& frameSkinPalettes,
		             DiligentDX12DrawPreparation& drawPreparation, eastl::span<const RenderItem> items,
		             eastl::span<const RenderItem> debugLines, bool sortRenderItems, RenderSubmissionStats& stats,
		             IRenderAdapter& debugRenderer);

	} // namespace DiligentDX12DrawExecutor

} // namespace NeneEngine
