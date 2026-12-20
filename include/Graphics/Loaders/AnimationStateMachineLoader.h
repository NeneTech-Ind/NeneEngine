// AnimationStateMachineLoader.h

#pragma once

#include "Graphics/Runtime/AnimationStateMachine.h"

#include <filesystem>
#include <string_view>

namespace NeneEngine
{
	class ImportedAnimatedModel;

	[[nodiscard]] AnimationStateMachine LoadAnimationStateMachineFromFile(
	    const std::filesystem::path& path, const eastl::shared_ptr<const ImportedAnimatedModel>& model,
	    const std::array<std::string_view, 3>& defaultClips);
} // namespace NeneEngine
