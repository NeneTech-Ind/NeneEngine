// MultiSelectionTests.cpp

#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"
#include "Editor/Commands/DuplicateEntitiesCommand.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorEntityActions.h"
#include "Editor/EditorHistory.h"
#include "Editor/GroupTranslation.h"

#include <cstdlib>
#include <iostream>

namespace
{
	using namespace NeneEngine;
	using namespace NeneEngine::ECS;

	void Check(bool condition, const char* message)
	{
		if (condition) return;
		std::cerr << message << '\n';
		std::exit(EXIT_FAILURE);
	}

	Entity AddEntity(World& world, const char* name, Entity parent = NullEntity)
	{
		const Entity entity = world.CreateEntity(name);
		world.AddComponent<TransformComponent>(entity);
		world.AddComponent<HierarchyComponent>(entity).parent = parent;
		if (parent != NullEntity)
			world.GetRegistry().get<HierarchyComponent>(parent).children.push_back(entity);
		return entity;
	}

	void TestSelection()
	{
		World world;
		const Entity parent = AddEntity(world, "Parent");
		const Entity child = AddEntity(world, "Child", parent);
		const Entity grandchild = AddEntity(world, "Grandchild", child);
		const Entity peer = AddEntity(world, "Peer");
		EditorSelection selection;
		selection.Select(parent);
		selection.Add(parent);
		selection.Add(NullEntity);
		Check(selection.GetCount() == 1 && selection.Contains(parent), "Selection must contain each entity once");
		selection.Toggle(grandchild);
		Check(selection.GetActiveEntity() == grandchild, "The latest selected entity must become active");
		selection.Toggle(grandchild);
		Check(selection.GetActiveEntity() == parent, "Toggling off the active entity must restore the previous one");
		selection.Add(grandchild);
		selection.Add(peer);
		Check(selection.GetRoots(world.GetRegistry()) == eastl::vector<Entity>{parent, peer},
		      "A selected grandchild must be omitted even when its immediate parent is unselected");
		world.DestroyEntity(peer);
		selection.RemoveInvalid(world.GetRegistry());
		Check(selection.GetCount() == 2 && selection.GetActiveEntity() == grandchild,
		      "Removing destroyed handles must preserve the order of the surviving selection");
		selection.Remove(grandchild);
		Check(selection.GetActiveEntity() == parent, "Removing the active entity must update the active selection");
		selection.Clear();
		Check(selection.IsEmpty() && selection.GetActiveEntity() == NullEntity, "Clear must reset the active entity");
	}

	void TestTranslation()
	{
		World world;
		auto& registry = world.GetRegistry();
		const Entity parentA = AddEntity(world, "Parent A");
		const Entity parentB = AddEntity(world, "Parent B");
		const Entity first = AddEntity(world, "First", parentA);
		const Entity child = AddEntity(world, "Child", first);
		const Entity second = AddEntity(world, "Second", parentB);
		registry.get<TransformComponent>(parentA) = {
		    {1, 2, 3}, glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1)), {2, 3, 4}};
		registry.get<TransformComponent>(parentB) = {
		    {-4, 6, 2}, glm::angleAxis(glm::radians(-45.0f), glm::vec3(0, 1, 0)), {1, 5, 2}};
		registry.get<TransformComponent>(first).position = {2, 1, 0};
		registry.get<TransformComponent>(child).position = {0, 2, 1};
		registry.get<TransformComponent>(second).position = {-3, 0, 1};

		const auto worldPosition = [&](Entity entity, Entity parent, Entity grandparent = NullEntity)
		{
			const auto model = [&](Entity object) { return registry.get<TransformComponent>(object).GetModelMatrix(); };
			const glm::mat4 parentWorld = grandparent == NullEntity ? model(parent) : model(grandparent) * model(parent);
			return glm::vec3((parentWorld * model(entity))[3]);
		};
		const glm::vec3 firstBefore = worldPosition(first, parentA);
		const glm::vec3 childBefore = worldPosition(child, first, parentA);
		const glm::vec3 secondBefore = worldPosition(second, parentB);
		const glm::vec3 childLocal = registry.get<TransformComponent>(child).position;
		const auto checkOffset = [&](const glm::vec3& offset)
		{
			Check(glm::length(worldPosition(first, parentA) - firstBefore - offset) < 1e-4f, "First root has wrong offset");
			Check(glm::length(worldPosition(second, parentB) - secondBefore - offset) < 1e-4f, "Second root has wrong offset");
			Check(glm::length(worldPosition(child, first, parentA) - childBefore - offset) < 1e-4f,
			      "Child must inherit offset once");
			Check(registry.get<TransformComponent>(child).position == childLocal, "Child local position must stay fixed");
		};

		EditorSelection selection;
		selection.Select(first);
		selection.Add(child);
		selection.Add(second);
		GroupTranslation translation;
		EditorHistory history;
		Check(translation.Begin(world, selection, NullEntity), "Group translation must accept valid transforms");
		translation.Record(world, history);
		Check(!history.CanUndo(), "A gesture without movement must not create history");
		translation.Apply(world, {1, 2, 3});
		const glm::vec3 offset(4, -2, 3);
		translation.Apply(world, offset);
		checkOffset(offset);
		translation.Record(world, history);
		Check(history.Undo(world) && !history.CanUndo(), "One undo must restore the group");
		checkOffset(glm::vec3(0));
		Check(history.Redo(world) && !history.CanRedo(), "One redo must restore the displacement");
		checkOffset(offset);
	}

	void TestDuplication()
	{
		World world;
		EditorHistory history;
		EditorContext context{world, history};
		auto& registry = world.GetRegistry();
		const Entity parent = AddEntity(world, "Parent");
		const Entity root = AddEntity(world, "Root", parent);
		const Entity child = AddEntity(world, "Child", root);
		const Entity peer = AddEntity(world, "Peer");
		const Entity external = AddEntity(world, "External");
		registry.get<TransformComponent>(root).position = {1, 2, 3};
		auto& script = world.AddComponent<ScriptComponent>(child);
		script.scriptPath = "test.lua";
		script.fields.emplace("internal", ScriptEntityReference{peer});
		script.fields.emplace("external", ScriptEntityReference{external});
		context.selection.Select(root);
		context.selection.Add(child);
		context.selection.Add(peer);

		DuplicateSelection(context);
		const auto copies = context.selection.GetEntities();
		Check(copies.size() == 3 && copies[0] != root && copies[1] != child && copies[2] != peer,
		      "Duplication must select the corresponding new entities");
		const auto& copiedRoot = registry.get<HierarchyComponent>(copies[0]);
		Check(copiedRoot.parent == parent && copiedRoot.children == eastl::vector<Entity>{copies[1]},
		      "A selected child must appear once under the copied root, beside the original subtree");
		Check(registry.get<HierarchyComponent>(parent).children.size() == 2, "External parent must own both roots");
		Check(registry.get<TransformComponent>(copies[0]).position == glm::vec3(1, 2, 3), "Copy must retain position");
		const auto& fields = registry.get<ScriptComponent>(copies[1]).fields;
		Check(eastl::get<ScriptEntityReference>(fields.at("internal")).target == copies[2] &&
		          eastl::get<ScriptEntityReference>(fields.at("external")).target == external,
		      "References across copied roots must be remapped and external references retained");
		Check(history.Undo(world) && !history.CanUndo(), "Duplication must create one history entry");
		for (Entity copy : copies) Check(!registry.valid(copy), "Undo must remove every copy");
		Check(registry.valid(root) && registry.valid(child) && registry.valid(peer), "Undo must preserve the originals");
		Check(history.Redo(world), "Redo must restore the duplicated group");
		for (Entity copy : copies) Check(registry.valid(copy), "Redo must restore copy handles");
	}

	void TestDeletion()
	{
		World world;
		EditorHistory history;
		EditorContext context{world, history};
		auto& registry = world.GetRegistry();
		const Entity externalParent = AddEntity(world, "External parent");
		const Entity first = AddEntity(world, "First sibling", externalParent);
		const Entity parent = AddEntity(world, "Parent", externalParent);
		const Entity child = AddEntity(world, "Child", parent);
		const Entity middle = AddEntity(world, "Middle sibling", externalParent);
		const Entity peer = AddEntity(world, "Peer", externalParent);
		const Entity last = AddEntity(world, "Last sibling", externalParent);
		auto& script = world.AddComponent<ScriptComponent>(child);
		script.fields.emplace("internal", ScriptEntityReference{peer});
		script.fields.emplace("external", ScriptEntityReference{middle});
		world.AddComponent<ScriptComponent>(middle).fields.emplace("deleted", ScriptEntityReference{child});
		struct DestructionCount
		{
			void OnDestroy() { ++value; }
			int value = 0;
		} destroyed;
		entt::scoped_connection observer =
		    registry.on_destroy<TagComponent>().connect<&DestructionCount::OnDestroy>(destroyed);
		context.selection.Select(peer);
		context.selection.Add(child);
		context.selection.Add(parent);
		TransformComponent before{}, after{};
		after.position.x = 2;
		registry.replace<TransformComponent>(peer, after);
		history.RecordComponentChange("Move", peer, before, after);
		history.MarkSaved();
		DeleteSelection(context);
		Check(destroyed.value == 3 && !registry.valid(parent) && !registry.valid(child) && !registry.valid(peer),
		      "Every selected subtree must be removed exactly once");
		Check(registry.get<HierarchyComponent>(externalParent).children == eastl::vector<Entity>{first, middle, last},
		      "Deleted roots must be detached");
		Check(context.selection.IsEmpty() && history.IsDirty(), "Deletion must clear the removed selection and dirty the scene");
		Check(history.Undo(world) && !history.IsDirty(), "Undo must restore the saved position");
		Check(registry.valid(parent) && registry.valid(child) && registry.valid(peer),
		      "Undo must restore the original entity handles");
		Check(registry.get<HierarchyComponent>(externalParent).children ==
		          eastl::vector<Entity>{first, parent, middle, peer, last},
		      "Undo must restore sibling order independently of selection order");
		Check(registry.get<HierarchyComponent>(parent).children == eastl::vector<Entity>{child} &&
		          registry.get<HierarchyComponent>(child).parent == parent &&
		          registry.get<HierarchyComponent>(parent).parent == externalParent,
		      "Undo must restore both sides of hierarchy links");
		const auto& fields = registry.get<ScriptComponent>(child).fields;
		Check(eastl::get<ScriptEntityReference>(fields.at("internal")).target == peer &&
		          eastl::get<ScriptEntityReference>(fields.at("external")).target == middle &&
		          eastl::get<ScriptEntityReference>(registry.get<ScriptComponent>(middle).fields.at("deleted")).target ==
		              child,
		      "Undo must restore internal, outgoing and incoming references");
		Check(registry.get<TransformComponent>(peer).position == after.position,
		      "Undo must restore the component values at deletion");
		Check(history.Undo(world) && registry.get<TransformComponent>(peer).position == before.position,
		      "Undo must also apply the earlier component edit to the restored handle");
		Check(history.Redo(world) && registry.get<TransformComponent>(peer).position == after.position,
		      "Redo must apply the earlier component edit to the restored handle");
		Check(history.Redo(world) && destroyed.value == 6 && !registry.valid(parent) && !registry.valid(child) &&
		          !registry.valid(peer),
		      "Redo must remove the same subtrees exactly once");
		Check(history.Undo(world) && registry.valid(child) && !history.IsDirty(),
		      "A second undo must restore the same subtree and saved position");
	}

	void TestDeletionUndoWithReusedHandle()
	{
		World world;
		EditorHistory history;
		EditorContext context{world, history};
		auto& registry = world.GetRegistry();
		const Entity parent = AddEntity(world, "Parent");
		const Entity root = AddEntity(world, "Root", parent);
		const Entity child = AddEntity(world, "Child", root);
		context.selection.Select(root);
		DeleteSelection(context);

		const auto hint = entt::entt_traits<Entity>::construct(entt::to_entity(child), registry.current(child));
		const Entity occupant = registry.create(hint);
		Check(occupant == hint && occupant != child, "Test must reuse the deleted slot with a new version");
		Check(!history.Undo(world) && history.CanUndo() && !history.CanRedo(),
		      "A failed undo must keep the deletion in the undo stack");
		Check(registry.valid(occupant) && !registry.valid(root) && !registry.valid(child) &&
		          registry.get<HierarchyComponent>(parent).children.empty(),
		      "A failed undo must preserve the occupant and leave the subtree detached");
		world.DestroyEntity(occupant);
		Check(history.Undo(world) && registry.valid(root) && registry.valid(child),
		      "Undo must succeed once the slot becomes available");
	}

	void TestEmptySelection()
	{
		World world;
		EditorHistory history;
		EditorContext context{world, history};
		const Entity existing = AddEntity(world, "Existing");
		GroupTranslation translation;
		Check(!translation.Begin(world, context.selection, NullEntity), "Empty selection must not begin a gesture");
		translation.Apply(world, {1, 2, 3});
		translation.Record(world, history);
		DuplicateSelection(context);
		DeleteSelection(context);
		Check(world.GetRegistry().valid(existing) && !history.IsDirty() && !history.CanUndo(),
		      "Actions on an empty selection must leave the scene and history intact");
	}
}

int main()
{
	TestSelection();
	TestTranslation();
	TestDuplication();
	TestDeletion();
	TestDeletionUndoWithReusedHandle();
	TestEmptySelection();
}
