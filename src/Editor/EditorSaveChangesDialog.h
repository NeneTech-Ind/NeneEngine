// EditorSaveChangesDialog.h

#pragma once

#include "Editor/EditorUnsavedSceneFlow.h"

#include <EASTL/functional.h>

struct ImVec4;

namespace NeneEngine
{
	[[nodiscard]] eastl::optional<EditorUnsavedSceneFlow::SceneAction>
	DrawEditorSaveChangesDialog(EditorUnsavedSceneFlow& flow, const char* sceneName, const ImVec4& errorColor,
	                            const eastl::function<bool(std::string&)>& saveScene);
} // namespace NeneEngine
