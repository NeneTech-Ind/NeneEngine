// EditorEntityActions.cpp

#include "Editor/EditorEntityActions.h"

#include "ECS/World.h"
#include "Editor/Commands/DeleteEntitiesCommand.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"

#include <EASTL/unique_ptr.h>
#include <exception>
#include <utility>

namespace NeneEngine
{
	void DeleteSelection(EditorContext& context, ECS::Entity clickedEntity)
	{
		if (!context.CanEdit()) return;

		auto& world = context.world;
		const auto& registry = world.GetRegistry();
		context.selection.RemoveInvalid(registry);
		if (clickedEntity != ECS::NullEntity && !registry.valid(clickedEntity)) return;

		auto roots = clickedEntity != ECS::NullEntity && !context.selection.Contains(clickedEntity)
		                       ? eastl::vector<ECS::Entity>{clickedEntity}
		                       : context.selection.GetRoots(registry);
		if (roots.empty()) return;

		try
		{
			context.history.Execute(eastl::make_unique<DeleteEntitiesCommand>(context, std::move(roots)), world);
			context.selection.RemoveInvalid(registry);
		}
		catch (const std::exception& exception)
		{
			context.SetStatus(EditorStatusKind::Danger, exception.what());
		}
	}
} // namespace NeneEngine
