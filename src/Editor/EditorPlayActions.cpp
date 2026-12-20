// EditorPlayActions.cpp

#include "Editor/EditorPlayActions.h"

#include "ECS/World.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorSceneSnapshot.h"
#include "Scene/RuntimeLevelLoader.h"

namespace NeneEngine
{
	void BeginEditorPlay(EditorContext& context, EditorSceneSnapshot& snapshot, RuntimeLevelLoader& levelLoader)
	{
		snapshot.Capture(context.world, context.windowCameras);
		levelLoader.BeginPlay();
		context.world.NotifyPlayStarted();
	}

	void EndEditorPlay(EditorContext& context, EditorSceneSnapshot& snapshot, RuntimeLevelLoader& levelLoader)
	{
		levelLoader.EndPlay();
		context.world.NotifyPlayStopping();
		snapshot.Restore(context.world);
		context.selection.RemoveInvalid(context.world.GetRegistry());
	}
} // namespace NeneEngine
