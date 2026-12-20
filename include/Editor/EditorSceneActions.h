// EditorSceneActions.h

#pragma once

#include <filesystem>

namespace NeneEngine
{
	class EditorSceneSnapshot;
	struct EditorContext;
	struct PreparedScene;

	void ApplyEditorScene(const PreparedScene& scene, EditorContext& context, EditorSceneSnapshot& snapshot);
	void SaveEditorScene(const std::filesystem::path& path, EditorContext& context);
} // namespace NeneEngine
