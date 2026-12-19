// EditorSceneActions.h

#pragma once

namespace NeneEngine
{
	class EditorSceneSnapshot;
	struct EditorContext;
	struct PreparedScene;

	void ApplyEditorScene(const PreparedScene& scene, EditorContext& context, EditorSceneSnapshot& snapshot);
} // namespace NeneEngine
