// EditorEntityActions.cpp

#include "Editor/EditorEntityActions.h"

#include "ECS/Components/HierarchyComponent.h"
#include "ECS/World.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"

#include <EASTL/algorithm.h>
#include <EASTL/unordered_set.h>

namespace NeneEngine
{
	void DeleteSelection(EditorContext& context, ECS::Entity clickedEntity)
	{
		if (!context.CanEdit()) return;

		auto& world = context.world;
		const auto& registry = world.GetRegistry();
		context.selection.RemoveInvalid(registry);
		if (clickedEntity != ECS::NullEntity && !registry.valid(clickedEntity)) return;

		const auto roots = clickedEntity != ECS::NullEntity && !context.selection.Contains(clickedEntity)
		                       ? eastl::vector<ECS::Entity>{clickedEntity}
		                       : context.selection.GetRoots(registry);
		if (roots.empty()) return;

		auto subtree = roots;
		eastl::unordered_set<ECS::Entity> visited;
		for (size_t index = 0; index < subtree.size(); ++index)
		{
			const ECS::Entity entity = subtree[index];
			if (!visited.insert(entity).second)
			{
				context.SetStatus(EditorStatusKind::Danger, "Cannot delete an invalid hierarchy");
				return;
			}
			if (entity == context.cameraEntity ||
			    eastl::find(context.windowCameras.begin(), context.windowCameras.end(), entity) !=
			        context.windowCameras.end())
			{
				context.SetStatus(EditorStatusKind::Danger, "Cannot delete a camera used by an editor window");
				return;
			}

			if (const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity))
			{
				for (const ECS::Entity child : hierarchy->children)
				{
					if (!registry.valid(child)) continue;
					if (const auto* link = registry.try_get<ECS::HierarchyComponent>(child);
					    link != nullptr && link->parent == entity)
						subtree.push_back(child);
				}
			}
		}

		// Earlier commands can hold entity handles or serialized references into the removed subtrees.
		context.history.Clear();
		context.history.InvalidateSavedState();
		for (const ECS::Entity root : roots) world.DestroyEntity(root);
		context.selection.RemoveInvalid(registry);
	}
} // namespace NeneEngine
