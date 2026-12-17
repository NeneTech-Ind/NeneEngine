// ReparentEntityCommand.cpp

#include "Editor/Commands/ReparentEntityCommand.h"

#include "ECS/Components/HierarchyComponent.h"
#include "ECS/World.h"

#include <EASTL/algorithm.h>
#include <EASTL/unordered_set.h>
#include <stdexcept>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		using Hierarchy = ECS::HierarchyComponent;

		const Hierarchy* FindHierarchy(const entt::registry& registry, ECS::Entity entity)
		{
			if (entity == ECS::NullEntity) return nullptr;
			if (!registry.valid(entity)) throw std::runtime_error("The hierarchy contains a missing entity");
			return registry.try_get<Hierarchy>(entity);
		}

		void ValidateParent(const entt::registry& registry, ECS::Entity entity, ECS::Entity parent)
		{
			eastl::unordered_set<ECS::Entity> visited;
			for (auto ancestor = parent; ancestor != ECS::NullEntity;)
			{
				if (ancestor == entity || !visited.insert(ancestor).second)
					throw std::runtime_error("Changing parent would create a hierarchy cycle");
				const auto* hierarchy = FindHierarchy(registry, ancestor);
				ancestor = hierarchy ? hierarchy->parent : ECS::NullEntity;
			}
		}
	}

	ReparentEntityCommand::ReparentEntityCommand(const ECS::World& world, ECS::Entity entity, ECS::Entity parent)
	    : m_entity(entity)
	{
		const auto& registry = world.GetRegistry();
		if (!registry.valid(entity)) throw std::runtime_error("Cannot move a missing entity");
		const auto* hierarchy = FindHierarchy(registry, entity);
		m_hadHierarchy = hierarchy != nullptr;
		if (hierarchy) m_before.parent = hierarchy->parent;
		if (m_before.parent == parent) throw std::runtime_error("The entity already has that parent");
		if (m_before.parent != ECS::NullEntity)
		{
			const auto* previous = FindHierarchy(registry, m_before.parent);
			if (!previous) throw std::runtime_error("The previous parent is missing its hierarchy");
			const auto position = eastl::find(previous->children.begin(), previous->children.end(), entity);
			if (position == previous->children.end())
				throw std::runtime_error("The previous parent is missing its child");
			m_before.index = static_cast<size_t>(position - previous->children.begin());
		}
		const auto* destination = FindHierarchy(registry, parent);
		m_parentHadHierarchy = destination != nullptr;
		m_after = {parent, destination ? destination->children.size() : 0};
	}

	void ReparentEntityCommand::Execute(ECS::World& world)
	{
		Move(world, m_before, m_after, false);
	}

	void ReparentEntityCommand::Undo(ECS::World& world)
	{
		Move(world, m_after, m_before, true);
	}

	void ReparentEntityCommand::Move(ECS::World& world, Location from, Location to, bool undo) const
	{
		auto& registry = world.GetRegistry();
		if (!registry.valid(m_entity)) throw std::runtime_error("Cannot move a missing entity");
		ValidateParent(registry, m_entity, to.parent);
		const auto* hierarchy = FindHierarchy(registry, m_entity);
		const auto* source = FindHierarchy(registry, from.parent);
		const auto* destination = FindHierarchy(registry, to.parent);
		if ((hierarchy ? hierarchy->parent : ECS::NullEntity) != from.parent ||
		    (from.parent != ECS::NullEntity &&
		     (!source || from.index >= source->children.size() || source->children[from.index] != m_entity ||
		      eastl::count(source->children.begin(), source->children.end(), m_entity) != 1)) ||
		    (destination && (to.index > destination->children.size() ||
		                     eastl::find(destination->children.begin(), destination->children.end(), m_entity) !=
		                         destination->children.end())) ||
		    (to.parent != ECS::NullEntity && !destination && to.index != 0))
			throw std::runtime_error("Cannot move an entity with inconsistent hierarchy links");

		if (to.parent != ECS::NullEntity)
		{
			if (destination)
			{
				auto& children = registry.get<Hierarchy>(to.parent).children;
				children.reserve(children.size() + 1);
				if (!hierarchy) registry.emplace<Hierarchy>(m_entity);
			}
			else
			{
				Hierarchy newParent;
				newParent.children.reserve(1);
				registry.emplace<Hierarchy>(to.parent, std::move(newParent));
				try
				{
					if (!hierarchy) registry.emplace<Hierarchy>(m_entity);
				}
				catch (...)
				{
					registry.remove<Hierarchy>(to.parent);
					throw;
				}
			}
		}

		if (from.parent != ECS::NullEntity)
		{
			auto& children = registry.get<Hierarchy>(from.parent).children;
			children.erase(children.begin() + from.index);
			if (undo && !m_parentHadHierarchy && children.empty()) registry.remove<Hierarchy>(from.parent);
		}
		if (to.parent != ECS::NullEntity)
		{
			auto& children = registry.get<Hierarchy>(to.parent).children;
			children.insert(children.begin() + to.index, m_entity);
		}

		if (undo && !m_hadHierarchy && registry.get<Hierarchy>(m_entity).children.empty())
			registry.remove<Hierarchy>(m_entity);
		else
			registry.patch<Hierarchy>(m_entity, [to](Hierarchy& link) { link.parent = to.parent; });
	}
}
