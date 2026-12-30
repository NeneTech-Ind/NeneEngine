// IEditorCommand.cpp

#include "Editor/Commands/IEditorCommand.h"

#include "ECS/World.h"

namespace NeneEngine
{
	entt::registry& IEditorCommand::GetRegistry(ECS::World& world)
	{
		return world.GetRegistry();
	}
} // namespace NeneEngine
