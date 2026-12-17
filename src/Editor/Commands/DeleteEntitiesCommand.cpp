// DeleteEntitiesCommand.cpp

#include "Editor/Commands/DeleteEntitiesCommand.h"

#include "ECS/World.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorSceneSnapshot.h"

#include <EASTL/algorithm.h>
#include <EASTL/sort.h>
#include <EASTL/unordered_map.h>
#include <EASTL/unordered_set.h>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		using Children = eastl::vector<ECS::Entity>;
		using Hierarchy = ECS::HierarchyComponent;

		struct ParentLink
		{
			ECS::Entity child;
			ECS::Entity parent;
			size_t index;
		};

		struct EntitySnapshot
		{
			ECS::Entity entity;
			EditorSceneComponents<std::tuple, std::optional> components;

			void Capture(const entt::registry& registry)
			{
				std::apply([&](auto&... entries) { (CaptureComponent(registry, entries), ...); }, components);
			}

			void Restore(entt::registry& registry) const
			{
				std::apply([&](const auto&... entries) { (RestoreComponent(registry, entries), ...); }, components);
			}

		  private:
			template <typename Component>
			void CaptureComponent(const entt::registry& registry, std::optional<Component>& entry)
			{
				if (const auto* component = registry.try_get<Component>(entity)) entry.emplace(*component);
			}

			template <typename Component>
			void RestoreComponent(entt::registry& registry, const std::optional<Component>& entry) const
			{
				if (entry) registry.emplace<Component>(entity, *entry);
			}
		};
	}

	struct DeleteEntitiesCommand::Snapshot
	{
		Children roots;
		eastl::vector<EntitySnapshot> entities;
		eastl::vector<ParentLink> parentLinks;
	};

	DeleteEntitiesCommand::DeleteEntitiesCommand(const EditorContext& context, Children roots)
	    : m_snapshot(std::make_unique<Snapshot>())
	{
		m_snapshot->roots = std::move(roots);
		const auto& registry = context.world.GetRegistry();
		auto subtree = m_snapshot->roots;
		eastl::unordered_set<ECS::Entity> visited;
		for (size_t index = 0; index < subtree.size(); ++index)
		{
			const ECS::Entity entity = subtree[index];
			if (!registry.valid(entity) || !visited.insert(entity).second)
				throw std::runtime_error("Cannot delete an invalid hierarchy");
			if (entity == context.cameraEntity ||
			    eastl::find(context.windowCameras.begin(), context.windowCameras.end(), entity) != context.windowCameras.end())
				throw std::runtime_error("Cannot delete a camera used by an editor window");

			if (const auto* hierarchy = registry.try_get<Hierarchy>(entity))
			{
				for (const ECS::Entity child : hierarchy->children)
				{
					if (!registry.valid(child)) continue;
					if (const auto* link = registry.try_get<Hierarchy>(child); link && link->parent == entity)
						subtree.push_back(child);
				}
			}
		}

		for (const auto root : m_snapshot->roots)
		{
			const auto* hierarchy = registry.try_get<Hierarchy>(root);
			if (!hierarchy || hierarchy->parent == ECS::NullEntity) continue;

			const auto parent = hierarchy->parent;
			const auto* parentHierarchy = registry.valid(parent) ? registry.try_get<Hierarchy>(parent) : nullptr;
			if (!parentHierarchy || visited.contains(parent))
				throw std::runtime_error("Cannot delete an invalid hierarchy");
			const auto& children = parentHierarchy->children;
			const auto position = eastl::find(children.begin(), children.end(), root);
			if (position == children.end() || eastl::find(position + 1, children.end(), root) != children.end())
				throw std::runtime_error("Cannot delete an invalid hierarchy");
			m_snapshot->parentLinks.push_back({root, parent, static_cast<size_t>(position - children.begin())});
		}
		eastl::sort(m_snapshot->parentLinks.begin(), m_snapshot->parentLinks.end(),
		            [](const ParentLink& a, const ParentLink& b) { return a.index < b.index; });

		m_snapshot->entities.reserve(subtree.size());
		for (const auto entity : subtree)
		{
			m_snapshot->entities.push_back({entity, {}});
			m_snapshot->entities.back().Capture(registry);
		}
	}

	DeleteEntitiesCommand::~DeleteEntitiesCommand() = default;

	void DeleteEntitiesCommand::Execute(ECS::World& world)
	{
		for (const auto root : m_snapshot->roots) world.DestroyEntity(root);
	}

	void DeleteEntitiesCommand::Undo(ECS::World& world)
	{
		auto& registry = world.GetRegistry();
		using EntityTraits = entt::entt_traits<ECS::Entity>;
		for (const auto& entry : m_snapshot->entities)
		{
			const auto current = EntityTraits::construct(entt::to_entity(entry.entity), registry.current(entry.entity));
			if (registry.valid(current)) throw std::runtime_error("Deleted entity handle is already in use");
		}

		eastl::unordered_map<ECS::Entity, Children> parentChildren;
		for (const auto& link : m_snapshot->parentLinks)
		{
			const auto* hierarchy = registry.valid(link.parent) ? registry.try_get<Hierarchy>(link.parent) : nullptr;
			if (!hierarchy) throw std::runtime_error("Cannot restore a deleted entity without its parent");
			auto& children = parentChildren.try_emplace(link.parent, hierarchy->children).first->second;
			if (link.index > children.size() || eastl::find(children.begin(), children.end(), link.child) != children.end())
				throw std::runtime_error("Cannot restore a deleted entity at its original position");
			children.insert(children.begin() + link.index, link.child);
		}

		Children created;
		created.reserve(m_snapshot->entities.size());
		try
		{
			for (const auto& entry : m_snapshot->entities)
			{
				const auto entity = registry.create(entry.entity);
				created.push_back(entity);
				if (entity != entry.entity) throw std::runtime_error("Could not restore a deleted entity handle");
			}
			for (const auto& entry : m_snapshot->entities) entry.Restore(registry);
		}
		catch (...)
		{
			for (auto it = created.rbegin(); it != created.rend(); ++it) registry.destroy(*it);
			throw;
		}

		for (auto& [parent, children] : parentChildren)
			registry.get<Hierarchy>(parent).children.swap(children);
	}
}
