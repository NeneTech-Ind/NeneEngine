// DuplicateEntitiesCommand.cpp

#include "Editor/Commands/DuplicateEntitiesCommand.h"

#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/World.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"
#include "Editor/EditorSelection.h"

#include <EASTL/unique_ptr.h>
#include <stdexcept>
#include <utility>

namespace NeneEngine
{
	void DuplicateSelection(EditorContext& context, ECS::Entity clickedEntity)
	{
		if (!context.CanEdit()) return;

		context.selection.RemoveInvalid(context.world.GetRegistry());
		EditorSelection clickedSelection;
		if (clickedEntity != ECS::NullEntity && !context.selection.Contains(clickedEntity))
			clickedSelection.Select(clickedEntity);
		const auto& selection = clickedSelection.IsEmpty() ? context.selection : clickedSelection;
		if (selection.IsEmpty()) return;

		try
		{
			auto command = eastl::make_unique<DuplicateEntitiesCommand>(context.world, selection);
			const auto* duplicate = command.get();
			context.history.Execute(std::move(command), context.world);
			context.selection.Clear();
			for (const ECS::Entity copy : duplicate->GetSelectedCopies()) context.selection.Add(copy);
		}
		catch (const std::exception& exception)
		{
			context.SetStatus(EditorStatusKind::Danger, exception.what());
		}
	}

	DuplicateEntitiesCommand::DuplicateEntitiesCommand(const ECS::World& world, const EditorSelection& selection)
	{
		const auto& registry = world.GetRegistry();
		m_roots = selection.GetRoots(registry);
		if (m_roots.empty()) throw std::runtime_error("No valid selection to duplicate");

		EntitySerializationMap ids;
		m_sources = m_roots;
		for (size_t index = 0; index < m_sources.size(); ++index)
		{
			const ECS::Entity entity = m_sources[index];
			if (!ids.emplace(entity, entt::to_integral(entity)).second)
				throw std::runtime_error("Selected hierarchy contains a repeated entity");

			if (const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity))
			{
				for (const ECS::Entity child : hierarchy->children)
				{
					const auto* childHierarchy = registry.valid(child)
					                                 ? registry.try_get<ECS::HierarchyComponent>(child)
					                                 : nullptr;
					if (childHierarchy == nullptr || childHierarchy->parent != entity)
						throw std::runtime_error("Selected hierarchy contains an invalid child link");
					m_sources.push_back(child);
				}
			}
		}

		for (const ECS::Entity entity : selection.GetEntities())
		{
			if (ids.find(entity) != ids.end()) m_selectedSources.push_back(entity);
		}

		const auto addExternal = [&](ECS::Entity entity)
		{
			if (registry.valid(entity) && ids.emplace(entity, entt::to_integral(entity)).second)
				m_externalEntities.emplace(entt::to_integral(entity), entity);
		};
		for (const ECS::Entity entity : m_sources)
		{
			if (const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(entity))
				addExternal(hierarchy->parent);
			if (const auto* script = registry.try_get<ECS::ScriptComponent>(entity))
			{
				for (const auto& field : script->fields)
				{
					if (const auto* reference = eastl::get_if<ScriptEntityReference>(&field.second))
						addExternal(reference->target);
				}
			}
		}
		for (const ECS::Entity entity : m_sources) m_records.push_back(SerializeEntity(world, entity, ids));
	}

	void DuplicateEntitiesCommand::Execute(ECS::World& world)
	{
		auto& registry = world.GetRegistry();
		auto ids = m_externalEntities;
		for (auto& entry : ids)
		{
			if (!registry.valid(entry.second)) entry.second = ECS::NullEntity;
		}

		EntityDeserializationMap copies;
		eastl::vector<ECS::Entity> created;
		eastl::vector<ECS::Entity> selected;
		created.reserve(m_sources.size());
		selected.reserve(m_selectedSources.size());
		try
		{
			for (const ECS::Entity source : m_sources)
			{
				const auto id = entt::to_integral(source);
				const auto expected = m_copies.find(id);
				if (expected != m_copies.end() && registry.valid(expected->second))
					throw std::runtime_error("Duplicate entity handle already exists");
				const ECS::Entity entity = expected == m_copies.end() ? registry.create() : registry.create(expected->second);
				created.push_back(entity);
				if (expected != m_copies.end() && entity != expected->second)
					throw std::runtime_error("Could not restore a duplicate entity handle");
				ids.emplace(id, entity);
				copies.emplace(id, entity);
			}
			for (const auto& record : m_records) DeserializeEntity(record, world, ids);

			for (const ECS::Entity root : m_roots)
			{
				const ECS::Entity copy = copies.at(entt::to_integral(root));
				if (auto* tag = registry.try_get<ECS::TagComponent>(copy)) tag->name += " Copy";
				if (const auto* hierarchy = registry.try_get<ECS::HierarchyComponent>(copy);
				    hierarchy != nullptr && hierarchy->parent != ECS::NullEntity)
				{
					auto* parent = registry.try_get<ECS::HierarchyComponent>(hierarchy->parent);
					if (parent == nullptr) throw std::runtime_error("Duplicate parent is missing its hierarchy");
					parent->children.push_back(copy);
				}
			}
			for (const ECS::Entity source : m_selectedSources) selected.push_back(copies.at(entt::to_integral(source)));
		}
		catch (...)
		{
			for (auto it = created.rbegin(); it != created.rend(); ++it) world.DestroyEntity(*it);
			throw;
		}
		m_copies = std::move(copies);
		m_selectedCopies = std::move(selected);
	}

	void DuplicateEntitiesCommand::Undo(ECS::World& world)
	{
		for (const ECS::Entity source : m_roots) world.DestroyEntity(m_copies.at(entt::to_integral(source)));
	}
}
