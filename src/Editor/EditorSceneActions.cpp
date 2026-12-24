// EditorSceneActions.cpp

#include "Editor/EditorSceneActions.h"

#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"
#include "Editor/EditorSceneSnapshot.h"
#include "Scene/SceneSerializer.h"

namespace NeneEngine
{
	void ApplyEditorScene(const PreparedScene& scene, EditorContext& context, EditorSceneSnapshot& snapshot)
	{
		SceneSerializer::Apply(scene, context.world);
		++context.sceneGeneration;
		context.pendingAssets.clear();
		context.history.Clear();
		snapshot.Clear();
		context.selection.Clear();
	}

	void SaveEditorScene(const std::filesystem::path& path, EditorContext& context)
	{
		SceneSerializer::SaveToFile(context.world, path);
		context.history.MarkSaved();
	}
} // namespace NeneEngine
