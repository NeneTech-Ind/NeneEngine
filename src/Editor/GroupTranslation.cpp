// GroupTranslation.cpp

#include "Editor/GroupTranslation.h"

#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"
#include "Editor/Commands/GroupTransformCommand.h"
#include "Editor/EditorHistory.h"
#include "Editor/EditorSelection.h"

#include <EASTL/algorithm.h>
#include <cmath>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		constexpr int kMaxHierarchyDepth = 64;
	}

	glm::mat4 GroupTranslation::ComputeWorldMatrix(const ECS::World& world, ECS::Entity entity)
	{
		const entt::registry& registry = world.GetRegistry();
		glm::mat4 worldMatrix(1.0f);

		for (int depth = 0; depth < kMaxHierarchyDepth && registry.valid(entity); ++depth)
		{
			if (const auto* transform = registry.try_get<ECS::TransformComponent>(entity))
				worldMatrix = transform->GetModelMatrix() * worldMatrix;

			const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity);
			if (hierarchy == nullptr) break;
			entity = hierarchy->parent;
		}

		return worldMatrix;
	}

	glm::mat4 GroupTranslation::ComputeParentWorldMatrix(const ECS::World& world, ECS::Entity entity)
	{
		const auto* hierarchy = world.GetRegistry().try_get<ECS::HierarchyComponent>(entity);
		if (hierarchy == nullptr || hierarchy->parent == ECS::NullEntity) return glm::mat4(1.0f);

		return ComputeWorldMatrix(world, hierarchy->parent);
	}

	bool GroupTranslation::Begin(const ECS::World& world, const EditorSelection& selection, ECS::Entity camera)
	{
		const auto& registry = world.GetRegistry();
		Clear();
		const auto roots = selection.GetRoots(registry);
		ECS::Entity cameraAncestor = camera;
		for (int depth = 0; depth < kMaxHierarchyDepth && registry.valid(cameraAncestor); ++depth)
		{
			if (eastl::find(roots.begin(), roots.end(), cameraAncestor) != roots.end()) return false;
			const auto* node = registry.try_get<ECS::HierarchyComponent>(cameraAncestor);
			if (node == nullptr) break;
			cameraAncestor = node->parent;
		}

		for (const ECS::Entity root : roots)
		{
			const auto* transform = registry.try_get<ECS::TransformComponent>(root);
			const glm::mat3 parentToWorld(ComputeParentWorldMatrix(world, root));
			const float determinant = glm::determinant(parentToWorld);
			if (transform == nullptr || determinant == 0.0f || !std::isfinite(determinant))
			{
				m_targets.clear();
				return false;
			}
			m_targets.push_back({root, transform->position, glm::inverse(parentToWorld)});
		}
		return !m_targets.empty();
	}

	void GroupTranslation::Apply(ECS::World& world, const glm::vec3& worldOffset) const
	{
		auto& registry = world.GetRegistry();
		for (const auto& target : m_targets)
		{
			const glm::vec3 position = target.positionBeforeDrag + target.worldToParent * worldOffset;
			if (!registry.valid(target.entity) || !registry.all_of<ECS::TransformComponent>(target.entity) ||
			    !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
				return;
		}
		for (const auto& target : m_targets)
		{
			registry.patch<ECS::TransformComponent>(target.entity, [&](ECS::TransformComponent& transform)
			{
				transform.position = target.positionBeforeDrag + target.worldToParent * worldOffset;
			});
		}
	}

	void GroupTranslation::Record(const ECS::World& world, EditorHistory& history) const
	{
		eastl::vector<GroupTransformCommand::Change> changes;
		for (const auto& target : m_targets)
		{
			if (!world.GetRegistry().valid(target.entity)) continue;
			const auto* transform = world.GetRegistry().try_get<ECS::TransformComponent>(target.entity);
			if (transform != nullptr && transform->position != target.positionBeforeDrag)
				changes.push_back({target.entity, target.positionBeforeDrag, transform->position});
		}
		if (!changes.empty())
			history.Record(eastl::make_unique<GroupTransformCommand>(std::move(changes)));
	}
} // namespace NeneEngine
