// EditorPlayActions.h

#pragma once

namespace NeneEngine
{
	class EditorSceneSnapshot;
	class RuntimeLevelLoader;
	struct EditorContext;

	void BeginEditorPlay(EditorContext& context, EditorSceneSnapshot& snapshot, RuntimeLevelLoader& levelLoader);
	void EndEditorPlay(EditorContext& context, EditorSceneSnapshot& snapshot, RuntimeLevelLoader& levelLoader);
} // namespace NeneEngine
