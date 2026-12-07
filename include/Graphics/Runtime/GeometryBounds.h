// GeometryBounds.h

#pragma once

#include "Graphics/Runtime/RenderTypes.h"

#include <EASTL/optional.h>

namespace NeneEngine
{
	[[nodiscard]] eastl::optional<LocalAabb> GetPrimitiveLocalBounds(PrimitiveType primitive);
	[[nodiscard]] eastl::optional<LocalAabb> ComputeLocalBounds(const MeshData& mesh);
} // namespace NeneEngine
