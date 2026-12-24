// GroupTransformCommand.cpp

#include "Editor/Commands/GroupTransformCommand.h"

#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"

#include <utility>

namespace NeneEngine
{
	GroupTransformCommand::GroupTransformCommand(eastl::vector<Change> changes) : m_changes(std::move(changes))
	{
	}

	void GroupTransformCommand::Execute(ECS::World& world)
	{
		Apply(world, &Change::after);
	}

	void GroupTransformCommand::Undo(ECS::World& world)
	{
		Apply(world, &Change::before);
	}

	void GroupTransformCommand::Apply(ECS::World& world, glm::vec3 Change::* position) const
	{
		auto& registry = world.GetRegistry();
		for (const Change& change : m_changes)
		{
			if (registry.valid(change.entity) && registry.all_of<ECS::TransformComponent>(change.entity))
				registry.patch<ECS::TransformComponent>(
				    change.entity, [&](ECS::TransformComponent& transform) { transform.position = change.*position; });
		}
	}

} // namespace NeneEngine
