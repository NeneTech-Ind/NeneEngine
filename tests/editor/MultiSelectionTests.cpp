// MultiSelectionTests.cpp

#include "ECS/Components/HierarchyComponent.h"
#include "ECS/Components/MeshRendererComponent.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/World.h"
#include "Editor/Commands/DuplicateEntitiesCommand.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorEntityActions.h"
#include "Editor/EditorHistory.h"
#include "Editor/EditorPanelState.h"
#include "Editor/EditorSceneActions.h"
#include "Editor/EditorSceneSnapshot.h"
#include "Editor/EditorUnsavedSceneFlow.h"
#include "Editor/GroupTranslation.h"
#include "Editor/HierarchyMotionTracker.h"
#include "Editor/HierarchyReparentDrag.h"
#include "Editor/HierarchyTreeQueries.h"
#include "Editor/InspectorComponentEdits.h"
#include "Editor/InspectorMaterialEdits.h"
#include "Editor/ViewportTransformEdit.h"
#include "EditorTitleBar.h"
#include "Scene/SceneSerializer.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <imgui.h>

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

	void TestSelectionRange()
	{
		World world;
		const Entity first = AddEntity(world, "First visible row");
		const Entity middle = AddEntity(world, "Middle visible row");
		const Entity last = AddEntity(world, "Last visible row");
		const Entity hidden = AddEntity(world, "Hidden row");
		const eastl::vector<Entity> rows{first, middle, last};
		EditorSelection selection;
		selection.Select(hidden);

		Check(selection.SelectRange(rows, first, last), "A forward range with visible endpoints must succeed");
		Check(selection.GetEntities() == eastl::vector<Entity>{first, middle, last} &&
		          selection.GetActiveEntity() == last,
		      "A forward range must replace the selection and make its last row active");

		Check(selection.SelectRange(rows, last, first), "A reverse range with visible endpoints must succeed");
		Check(selection.GetEntities() == eastl::vector<Entity>{last, middle, first} &&
		          selection.GetActiveEntity() == first,
		      "A reverse range must follow the order from anchor to target and make the target active");

		Check(selection.SelectRange(rows, middle, middle), "A range with coincident endpoints must succeed");
		Check(selection.GetEntities() == eastl::vector<Entity>{middle} && selection.GetActiveEntity() == middle,
		      "Coincident endpoints must select only their shared row");

		selection.Add(last);
		Check(!selection.SelectRange(rows, hidden, first), "A range with a hidden anchor must fail");
		Check(selection.GetEntities() == eastl::vector<Entity>{middle, last} && selection.GetActiveEntity() == last,
		      "A missing anchor must preserve the selection and its active entity");
		Check(!selection.SelectRange(rows, first, hidden), "A range with a hidden target must fail");
		Check(selection.GetEntities() == eastl::vector<Entity>{middle, last} && selection.GetActiveEntity() == last,
		      "A missing target must preserve the selection and its active entity");
	}

	void TestHierarchyRoots()
	{
		World world;
		auto& registry = world.GetRegistry();
		const Entity root = AddEntity(world, "Root");
		const Entity child = AddEntity(world, "Child", root);
		const Entity withoutHierarchy = world.CreateEntity("Without hierarchy");
		const Entity removedParent = AddEntity(world, "Removed parent");
		const Entity orphan = AddEntity(world, "Orphan");
		registry.destroy(removedParent);
		registry.get<HierarchyComponent>(orphan).parent = removedParent;

		Check(GetValidParent(registry, child) == root, "A live parent must be returned");
		Check(GetValidParent(registry, orphan) == NullEntity, "A destroyed parent must be treated as absent");

		eastl::vector<Entity> roots{child};
		CollectHierarchyRoots(registry, roots);
		Check(roots == eastl::vector<Entity>{root, withoutHierarchy, orphan},
		      "Root collection must replace prior results and sort roots by entity, including orphaned entities");
	}

	void TestHierarchyAncestors()
	{
		World world;
		const auto& registry = world.GetRegistry();
		const Entity root = AddEntity(world, "Root");
		const Entity parent = AddEntity(world, "Parent", root);
		const Entity child = AddEntity(world, "Child", parent);

		eastl::vector<Entity> ancestors;
		CollectHierarchyAncestors(registry, child, ancestors);
		Check(ancestors == eastl::vector<Entity>{parent, root}, "Ancestors must be ordered from nearest to farthest");

		CollectHierarchyAncestors(registry, root, ancestors);
		Check(ancestors.empty(), "Collecting ancestors of a root must clear prior results");

		constexpr size_t expectedDepth = 64;
		eastl::vector<Entity> chain{root};
		for (size_t depth = 0; depth <= expectedDepth; ++depth)
			chain.push_back(AddEntity(world, "Nested entity", chain.back()));

		CollectHierarchyAncestors(registry, chain.back(), ancestors);
		Check(ancestors.size() == expectedDepth, "Ancestor collection must stop at 64 levels");
		for (size_t i = 0; i < ancestors.size(); ++i)
			Check(ancestors[i] == chain[chain.size() - 2 - i], "The depth limit must retain the nearest ancestors");
	}

	void TestHierarchyMotionTracking()
	{
		World world;
		auto& registry = world.GetRegistry();
		const Entity entity = AddEntity(world, "Moving entity");
		auto& transform = registry.get<TransformComponent>(entity);
		HierarchyMotionTracker tracker;

		tracker.Update(registry, true, 1.0);
		Check(!tracker.IsMoving(entity, 1.0), "The first transform sample must not count as motion");

		transform.position.x = 2.0f;
		tracker.Update(registry, true, 2.0);
		Check(tracker.IsMoving(entity, 2.0), "A position change must mark the entity as moving");
		tracker.Update(registry, true, 2.29);
		Check(tracker.IsMoving(entity, 2.29), "The motion indicator must persist for the hold interval");
		tracker.Update(registry, true, 2.31);
		Check(!tracker.IsMoving(entity, 2.31), "An unchanged transform must not extend the 0.3-second hold");

		transform.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0));
		tracker.Update(registry, true, 3.0);
		Check(tracker.IsMoving(entity, 3.0), "A rotation change must mark the entity as moving");
		transform.rotation = -transform.rotation;
		tracker.Update(registry, true, 3.31);
		Check(!tracker.IsMoving(entity, 3.31), "Equivalent quaternions must not restart the motion indicator");

		transform.scale.y = 2.0f;
		tracker.Update(registry, true, 4.0);
		Check(tracker.IsMoving(entity, 4.0), "A scale change must mark the entity as moving");
		tracker.Update(registry, false, 4.01);
		Check(!tracker.IsMoving(entity, 4.01), "Leaving Play must clear an active indicator immediately");

		transform.position.y = 3.0f;
		tracker.Update(registry, true, 4.02);
		Check(!tracker.IsMoving(entity, 4.02), "Reentering Play must start with a fresh baseline");

		transform.position.y = 4.0f;
		tracker.Update(registry, true, 5.0);
		Check(tracker.IsMoving(entity, 5.0), "The tracker must detect motion again after reentering Play");
		registry.destroy(entity);
		tracker.Update(registry, true, 5.01);
		Check(!tracker.IsMoving(entity, 5.01), "A deleted entity must lose its active indicator immediately");
	}

	void TestHierarchyReparentDragDelivery()
	{
		World world;
		const Entity source = AddEntity(world, "Dragged row");
		const Entity target = AddEntity(world, "Drop target");
		const Entity fallbackTarget = AddEntity(world, "Fallback target");
		constexpr uint64_t sceneGeneration = 2;
		constexpr float threshold = 5.0f;
		HierarchyReparentDrag drag;

		drag.BeginFrame(false);
		drag.Deliver(source, target, sceneGeneration - 1, sceneGeneration);
		Check(!drag.EndFrame(false), "A payload from another scene must not request reparenting");

		for (const bool deliverFirst : {true, false})
		{
			drag.BeginFrame(false);
			drag.Press(source, {0.0f, 0.0f});
			if (deliverFirst) drag.Deliver(source, target, sceneGeneration, sceneGeneration);
			drag.ReleaseOver(fallbackTarget, {6.0f, 0.0f}, threshold);
			if (!deliverFirst) drag.Deliver(source, target, sceneGeneration, sceneGeneration);

			const auto change = drag.EndFrame(false);
			Check(change && change->entity == source && change->parent == target,
			      "A delivered drop must be the sole request regardless of row traversal order");

			drag.BeginFrame(false);
			Check(!drag.EndFrame(false), "A delivered drop must not be repeated in a later frame");
		}
	}

	void TestHierarchyReparentDragRelease()
	{
		World world;
		const Entity source = AddEntity(world, "Pressed row");
		const Entity target = AddEntity(world, "Release target");
		constexpr float threshold = 5.0f;
		HierarchyReparentDrag drag;

		drag.BeginFrame(false);
		drag.Press(source, {0.0f, 0.0f});
		drag.ReleaseOver(target, {4.0f, 0.0f}, threshold);
		Check(!drag.EndFrame(false), "Movement below the drag threshold must not request reparenting");

		drag.BeginFrame(false);
		drag.Press(source, {0.0f, 0.0f});
		drag.ReleaseOver(source, {6.0f, 0.0f}, threshold);
		Check(!drag.EndFrame(false), "Releasing over the pressed row must not request reparenting");

		drag.BeginFrame(false);
		drag.Press(source, {0.0f, 0.0f});
		Check(!drag.EndFrame(true), "Pressing a row must not request reparenting");
		drag.BeginFrame(false);
		drag.ReleaseOver(target, {3.0f, 4.0f}, threshold);
		const auto change = drag.EndFrame(false);
		Check(change && change->entity == source && change->parent == target,
		      "A release without a payload must use the pressed row at the drag threshold");

		drag.BeginFrame(false);
		drag.ReleaseOver(target, {6.0f, 0.0f}, threshold);
		Check(!drag.EndFrame(false), "Releasing the mouse must clear the pressed row");

		drag.BeginFrame(false);
		drag.Press(source, {0.0f, 0.0f});
		Check(!drag.EndFrame(true), "Keeping the mouse held must not request reparenting");
		drag.BeginFrame(true);
		drag.ReleaseOver(target, {6.0f, 0.0f}, threshold);
		Check(!drag.EndFrame(false), "Cancelling a drag must discard the pressed row before release");
	}

	void TestUnsavedSceneFlowSave()
	{
		using Action = EditorUnsavedSceneFlow::SceneAction;
		using Decision = EditorUnsavedSceneFlow::Decision;
		EditorUnsavedSceneFlow flow;

		Check(flow.Request(Action::Load, false) == Action::Load && !flow.HasPendingAction(),
		      "Opening a scene without unsaved changes must proceed immediately");
		Check(flow.Request(Action::Exit, false) == Action::Exit && !flow.HasPendingAction(),
		      "Exiting without unsaved changes must proceed immediately");

		Check(flow.Request(Action::Load, true) == Action::None && flow.HasPendingAction(),
		      "Opening a scene with unsaved changes must wait for confirmation");
		Check(flow.Request(Action::Exit, false) == Action::None && flow.HasPendingAction(),
		      "A second request must not run while confirmation is pending");

		Check(!flow.Resolve(Decision::SaveFailed) && flow.HasPendingAction() && flow.GetSaveError().empty(),
		      "Cancelling the file picker must leave confirmation open without an error");
		Check(!flow.Resolve(Decision::SaveFailed, "Could not write scene") &&
		          flow.HasPendingAction() && flow.GetSaveError() == "Could not write scene",
		      "A failed save must retain the pending action and expose the error");

		const auto action = flow.Resolve(Decision::Saved);
		Check(action && *action == Action::Load && !flow.HasPendingAction() && flow.GetSaveError().empty(),
		      "A successful retry must clear the error and resume the original action");
		Check(!flow.Resolve(Decision::Saved), "A completed action must not run again");
	}

	void TestUnsavedSceneFlowDiscardAndCancel()
	{
		using Action = EditorUnsavedSceneFlow::SceneAction;
		using Decision = EditorUnsavedSceneFlow::Decision;
		EditorUnsavedSceneFlow flow;

		Check(flow.Request(Action::Exit, true) == Action::None && flow.HasPendingAction(),
		      "Exiting with unsaved changes must wait for confirmation");
		Check(!flow.Resolve(Decision::SaveFailed, "Could not write scene"), "A failed save must not resolve the exit");
		const auto cancelled = flow.Resolve(Decision::Cancel);
		Check(cancelled && *cancelled == Action::None && !flow.HasPendingAction() && flow.GetSaveError().empty(),
		      "Cancel must close confirmation without exiting and clear the save error");

		Check(flow.Request(Action::Exit, true) == Action::None && flow.HasPendingAction(),
		      "A new exit request must be accepted after cancellation");
		const auto discarded = flow.Resolve(Decision::Discard);
		Check(discarded && *discarded == Action::Exit && !flow.HasPendingAction(),
		      "Discard must close confirmation and resume the pending exit");
	}

	void TestApplyEditorScene()
	{
		World world;
		EditorHistory history;
		EditorContext context{world, history};
		EditorSceneSnapshot snapshot;
		const Entity original = AddEntity(world, "Original entity");
		context.selection.Select(original);
		context.sceneGeneration = 7;

		auto& transform = world.GetRegistry().get<TransformComponent>(original);
		const auto originalTransform = transform;
		transform.position.x = 1.0f;
		history.RecordComponentChange("First edit", original, originalTransform, transform);
		const auto firstEdit = transform;
		transform.position.x = 2.0f;
		history.RecordComponentChange("Second edit", original, firstEdit, transform);
		Check(history.Undo(world) && history.CanUndo() && history.CanRedo() && history.IsDirty(),
		      "The original scene must have undo and redo entries before replacement");
		snapshot.Capture(world, {});

		bool ranPendingAsset = false;
		context.pendingAssets.push_back([&ranPendingAsset] { ranPendingAsset = true; });

		World replacement;
		(void)AddEntity(replacement, "Replacement entity");
		const auto prepared = SceneSerializer::Prepare(SceneSerializer::Serialize(replacement));
		ApplyEditorScene(prepared, context, snapshot);

		const auto checkReplacement = [&]
		{
			const auto tags = world.GetRegistry().view<const TagComponent>();
			Check(tags.size() == 1 && tags.get<const TagComponent>(tags.front()).name == "Replacement entity",
			      "The active world must contain the replacement scene");
		};
		checkReplacement();
		Check(context.sceneGeneration == 8, "Applying the scene must advance its generation exactly once");
		Check(context.selection.IsEmpty() && context.selection.GetActiveEntity() == NullEntity,
		      "Applying the scene must clear selection and the active entity");
		Check(!history.CanUndo() && !history.CanRedo() && !history.IsDirty(),
		      "Applying the scene must clear undo and redo and mark the new scene clean");
		Check(context.pendingAssets.empty() && !ranPendingAsset,
		      "Applying the scene must discard deferred asset operations without running them");

		snapshot.Restore(world);
		checkReplacement();
	}

	void TestSaveEditorScene()
	{
		World world;
		EditorHistory history;
		EditorContext context{world, history};
		const Entity entity = AddEntity(world, "Saved entity");
		auto& transform = world.GetRegistry().get<TransformComponent>(entity);
		const auto original = transform;
		transform.position.x = 1.0f;
		history.RecordComponentChange("First edit", entity, original, transform);
		const auto saved = transform;
		transform.position.x = 2.0f;
		history.RecordComponentChange("Second edit", entity, saved, transform);
		Check(history.Undo(world) && history.IsDirty(), "The scene must have unsaved edits before saving");

		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		const auto directory = std::filesystem::temp_directory_path() / ("nene_editor_save_" + std::to_string(stamp));
		Check(std::filesystem::create_directory(directory), "Could not create a private scene test directory");
		const auto path = directory / "scene.json";
		SaveEditorScene(path, context);

		World reloaded;
		SceneSerializer::LoadFromFile(path, reloaded);
		const auto tags = reloaded.GetRegistry().view<const TagComponent>();
		Check(tags.size() == 1 && tags.get<const TagComponent>(tags.front()).name == "Saved entity",
		      "The saved file must contain the active scene entity");
		Check(reloaded.GetRegistry().get<TransformComponent>(tags.front()).position.x == 1.0f,
		      "The saved file must contain the edit at the current history position");
		Check(!history.IsDirty() && history.CanUndo() && history.CanRedo(),
		      "Saving must mark the current history position clean and keep Undo and Redo");
		Check(history.Undo(world) && transform.position.x == 0.0f && history.IsDirty(),
		      "Undo away from the saved edit must make the scene dirty");
		Check(history.Redo(world) && transform.position.x == 1.0f && !history.IsDirty(),
		      "Redo back to the saved edit must make the scene clean");
		Check(history.Redo(world) && transform.position.x == 2.0f && history.IsDirty(),
		      "Redo beyond the saved edit must make the scene dirty");

		const auto invalidPath = directory / "missing" / "scene.json";
		bool saveFailed = false;
		try
		{
			SaveEditorScene(invalidPath, context);
		}
		catch (const std::runtime_error&)
		{
			saveFailed = true;
		}
		Check(saveFailed && !std::filesystem::exists(invalidPath),
		      "Saving into a missing directory must report the write error");
		Check(history.IsDirty(), "A write error must leave the unsaved edit dirty");
		Check(history.Undo(world) && transform.position.x == 1.0f && !history.IsDirty(),
		      "A write error must preserve the previous saved position");
		std::filesystem::remove(path);
		std::filesystem::remove(directory);
	}

	class TestEditorPanel final : public IEditorPanel
	{
	  public:
		explicit TestEditorPanel(EditorDockSlot slot) : m_slot(slot) {}

		[[nodiscard]] const char* GetName() const override { return "Test Panel"; }
		[[nodiscard]] const char* GetIcon() const override { return "*"; }
		[[nodiscard]] EditorDockSlot GetDefaultDockSlot() const override { return m_slot; }
		void Draw(EditorContext&) override {}

	  private:
		EditorDockSlot m_slot;
	};

	void TestEditorPanelVisibilityAndFocus()
	{
		EditorPanelState panels;
		panels.Add(eastl::make_unique<TestEditorPanel>(EditorDockSlot::Left));
		panels.Add(eastl::make_unique<TestEditorPanel>(EditorDockSlot::Left), false);
		panels.Add(eastl::make_unique<TestEditorPanel>(EditorDockSlot::Right));
		panels.Add(eastl::make_unique<TestEditorPanel>(EditorDockSlot::Center));
		auto entries = panels.Entries();
		auto& left = entries[0];
		auto& peer = entries[1];
		auto& right = entries[2];
		auto& viewport = entries[3];

		Check(panels.IsVisible(left) && !panels.IsVisible(peer) && panels.IsVisible(right),
		      "Panel visibility must start from each panel's default open state");
		panels.SetSidebarVisible(EditorDockSlot::Left, false);
		Check(left.isOpen && !panels.IsVisible(left) && !panels.IsVisible(peer) && panels.IsVisible(right) &&
		          panels.IsVisible(viewport),
		      "Hiding the left sidebar must hide only its panels without closing them");
		left.SetFocusRequested(true);
		panels.SetSidebarVisible(EditorDockSlot::Left, true);
		Check(panels.IsVisible(left) && left.ConsumeFocusRequest() && !left.ConsumeFocusRequest(),
		      "Showing the sidebar again must allow the remembered tab to consume focus once");

		panels.SetSidebarVisible(EditorDockSlot::Left, false);
		left.SetFocusRequested(true);
		right.SetFocusRequested(true);
		panels.TogglePanel(peer);
		Check(panels.IsSidebarVisible(EditorDockSlot::Left) && panels.IsVisible(peer) && panels.IsVisible(left),
		      "Opening a panel in a hidden sidebar must show the sidebar and preserve its other open panels");
		Check(!left.ConsumeFocusRequest() && peer.ConsumeFocusRequest() && !peer.ConsumeFocusRequest() &&
		          right.ConsumeFocusRequest(),
		      "The reopened panel must take focus once, replacing only requests in its own sidebar");

		panels.TogglePanel(peer);
		Check(!peer.isOpen && !panels.IsVisible(peer) && panels.IsVisible(left) && !peer.ConsumeFocusRequest(),
		      "Toggling an open panel must close it without hiding its sidebar or requesting focus");
		panels.SetSidebarVisible(EditorDockSlot::Right, false);
		Check(!panels.IsVisible(right) && panels.IsVisible(left) && panels.IsVisible(viewport),
		      "Hiding the right sidebar must leave the left sidebar and viewport visible");
	}

	void TestEditorPanelPendingEditCommit()
	{
		EditorPanelState panels;
		panels.Add(eastl::make_unique<TestEditorPanel>(EditorDockSlot::Right));
		auto& inspector = panels.Entries().front();

		Check(!inspector.UpdateDrawn(false), "A panel that has never been drawn must not request an edit commit");
		Check(!inspector.UpdateDrawn(true) && !inspector.UpdateDrawn(true),
		      "A panel that stays visible must not request an edit commit");
		panels.SetSidebarVisible(EditorDockSlot::Right, false);
		Check(!panels.IsVisible(inspector) && inspector.UpdateDrawn(false) && !inspector.UpdateDrawn(false),
		      "Hiding a drawn panel must request an edit commit once");

		panels.SetSidebarVisible(EditorDockSlot::Right, true);
		Check(panels.IsVisible(inspector) && !inspector.UpdateDrawn(true) && inspector.UpdateDrawn(false) &&
		          !inspector.UpdateDrawn(false),
		      "Collapsing a reopened panel must request a new edit commit once");

		inspector.isOpen = false;
		Check(inspector.UpdateDrawn(true) && !inspector.UpdateDrawn(false),
		      "Closing a panel on the frame it draws must request an edit commit once");
	}

	void TestEditorPanelPlayFocusAndReset()
	{
		EditorPanelState panels;
		panels.Add(eastl::make_unique<TestEditorPanel>(EditorDockSlot::Right));
		panels.Add(eastl::make_unique<TestEditorPanel>(EditorDockSlot::Bottom), false);
		auto entries = panels.Entries();
		auto& inspector = entries[0];
		auto& console = entries[1];
		Check(!panels.IsPlayViewportFocused() && !panels.IsPlayConsoleVisible(),
		      "The focused Play layout and its console must start closed");

		panels.SetPlayViewportFocused(true);
		panels.SetPlayConsoleVisible(true);
		Check(!console.isOpen, "Showing the focused Play console must not open the workspace console");
		panels.SetPlayConsoleVisible(false);
		Check(panels.IsPlayViewportFocused() && !panels.IsPlayConsoleVisible(),
		      "Closing the focused Play console must preserve viewport focus mode");

		console.OpenAndFocus();
		Check(panels.IsVisible(console) && console.ConsumeFocusRequest() && !console.ConsumeFocusRequest(),
		      "Opening the workspace console must request focus exactly once");
		panels.SetSidebarVisible(EditorDockSlot::Right, false);
		panels.SetPlayConsoleVisible(true);
		panels.ResetPlayFocus();
		Check(!panels.IsPlayViewportFocused() && !panels.IsPlayConsoleVisible() && !panels.IsVisible(inspector) &&
		          panels.IsVisible(console),
		      "Leaving focused Play mode must preserve the workspace layout");

		console.SetFocusRequested(true);
		panels.ResetWorkspace();
		Check(panels.IsVisible(inspector) && !panels.IsVisible(console) && !console.ConsumeFocusRequest(),
		      "Resetting the workspace must restore default visibility and discard pending focus requests");
	}

	void TestEditorTitleBarBounds()
	{
		EditorTitleBar titleBar;
		Check(titleBar.HitTest(0, 0) == WindowHitArea::Client, "An empty title bar must not capture hits");
		titleBar.SetFrameBounds({-100, 30}, {200, 60});
		Check(titleBar.HitTest(-100, 30) == WindowHitArea::Caption &&
		          titleBar.HitTest(199, 59) == WindowHitArea::Caption,
		      "The top-left and last interior pixels of the title bar must be draggable");
		Check(titleBar.HitTest(-101, 30) == WindowHitArea::Client &&
		          titleBar.HitTest(0, 29) == WindowHitArea::Client &&
		          titleBar.HitTest(200, 45) == WindowHitArea::Client &&
		          titleBar.HitTest(0, 60) == WindowHitArea::Client,
		      "Points outside the title bar, including its right and bottom edges, must remain client hits");

		titleBar.AddMenuRange(-80, -40);
		titleBar.AddInteractiveRect({0, 36}, {20, 54});
		Check(titleBar.HitTest(-80, 30) == WindowHitArea::Client &&
		          titleBar.HitTest(-41, 59) == WindowHitArea::Client &&
		          titleBar.HitTest(-40, 45) == WindowHitArea::Caption,
		      "The menu range must be interactive across the title bar height up to its right edge");
		Check(titleBar.HitTest(0, 36) == WindowHitArea::Client && titleBar.HitTest(19, 53) == WindowHitArea::Client &&
		          titleBar.HitTest(20, 45) == WindowHitArea::Caption && titleBar.HitTest(10, 54) == WindowHitArea::Caption,
		      "Interactive rectangles must exclude their right and bottom edges");

		titleBar.SetFrameBounds({-100, 30}, {200, 60});
		Check(titleBar.HitTest(-80, 45) == WindowHitArea::Caption && titleBar.HitTest(10, 45) == WindowHitArea::Caption,
		      "A new frame must discard menu and control rectangles from the previous frame");
	}

	void TestEditorTitleBarMaximizeButtonPriority()
	{
		EditorTitleBar titleBar;
		titleBar.SetFrameBounds({0, 30}, {200, 60});
		titleBar.AddInteractiveRect({100, 30}, {200, 60});
		titleBar.SetMaximizeButtonBounds({130, 32}, {165, 58});
		Check(titleBar.HitTest(130, 32) == WindowHitArea::MaximizeButton &&
		          titleBar.HitTest(164, 57) == WindowHitArea::MaximizeButton,
		      "The maximize button must take priority over an overlapping interactive rectangle");
		Check(titleBar.HitTest(129, 32) == WindowHitArea::Client && titleBar.HitTest(165, 32) == WindowHitArea::Client &&
		          titleBar.HitTest(140, 58) == WindowHitArea::Client,
		      "Button-strip hits outside the maximize rectangle must remain client hits");

		titleBar.SetFrameBounds({0, 30}, {150, 60});
		Check(titleBar.HitTest(155, 40) == WindowHitArea::Client,
		      "Title bar bounds must take priority over a maximize rectangle that extends outside them");
		titleBar.SetMaximizeButtonBounds({105, 32}, {125, 58});
		Check(titleBar.HitTest(105, 32) == WindowHitArea::MaximizeButton &&
		          titleBar.HitTest(140, 40) == WindowHitArea::Caption,
		      "Updating the maximize button bounds must replace the previous rectangle");
	}

	void TestInspectorComponentEdits()
	{
		World world;
		EditorHistory history;
		InspectorComponentEdits edits;
		auto& registry = world.GetRegistry();
		const Entity entity = AddEntity(world, "Edited entity");
		auto& transform = registry.get<TransformComponent>(entity);
		auto& mesh = world.AddComponent<MeshRendererComponent>(entity);
		struct UpdateCounter
		{
			int count = 0;
			void OnUpdate(entt::registry&, Entity) { ++count; }
		};
		UpdateCounter transformUpdates, meshUpdates;
		auto transformConnection = registry.on_update<TransformComponent>().connect<&UpdateCounter::OnUpdate>(transformUpdates);
		auto meshConnection = registry.on_update<MeshRendererComponent>().connect<&UpdateCounter::OnUpdate>(meshUpdates);
		const char* transformLabel = "Transform";

		const auto beforeDrag = transform;
		transform.position.x = 2.0f;
		edits.RecordFrame(world, history, entity, transformLabel, beforeDrag, transform,
		                  {.activated = true, .changed = true});
		const auto beforeNextFrame = transform;
		transform.position.x = 4.0f;
		edits.RecordFrame(world, history, entity, transformLabel, beforeNextFrame, transform, {.changed = true});
		Check(transformUpdates.count == 2 && !history.CanUndo(), "Inspector drag must patch each frame without recording undo yet");
		edits.RecordFrame(world, history, entity, transformLabel, transform, transform, {.deactivatedAfterEdit = true});
		Check(transformUpdates.count == 2, "Ending an unchanged drag frame must not patch the transform again");
		Check(history.Undo(world) && !history.CanUndo() && transform.position == beforeDrag.position,
		      "A drag must undo to the value before activation in one step");
		Check(history.Redo(world) && transform.position.x == 4.0f, "Redo must restore the final drag value");

		const auto beforeToggle = mesh;
		mesh.visible = false;
		edits.RecordFrame(world, history, entity, "Mesh", beforeToggle, mesh, {.changedInstantly = true});
		Check(meshUpdates.count == 1 && history.Undo(world) && mesh.visible,
		      "A visibility toggle must patch the mesh and immediately support undo");
		Check(history.Redo(world) && !mesh.visible, "Redo must reapply the visibility change");

		const auto beforeClear = transform;
		transform.position.x = 8.0f;
		edits.RecordFrame(world, history, entity, transformLabel, beforeClear, transform,
		                  {.activated = true, .changed = true});
		edits.Clear();
		edits.RecordFrame(world, history, entity, transformLabel, transform, transform, {.deactivatedAfterEdit = true});
		Check(history.Undo(world) && mesh.visible && transform.position.x == 8.0f,
		      "Clearing a pending inspector edit must discard its snapshot");
		transformConnection.release();
		meshConnection.release();
	}

	void TestInspectorPendingEditCommit()
	{
		World world;
		EditorHistory history;
		InspectorComponentEdits edits;
		const Entity entity = AddEntity(world, "Edited entity");
		auto& tag = world.GetRegistry().get<TagComponent>(entity);
		const char* label = "Tag";
		const auto before = tag;

		edits.RecordFrame(world, history, entity, label, before, tag, {.activated = true});
		edits.CommitPending(world, history);
		Check(!history.CanUndo(), "Committing an activated but unchanged field must not add history");

		tag.name = "Saved name";
		edits.RecordFrame(world, history, entity, label, before, tag, {.changed = true});
		edits.CommitPending(world, history);
		history.MarkSaved();
		edits.CommitPending(world, history);
		Check(history.CanUndo() && !history.IsDirty(), "Repeated commits must not dirty the saved scene");

		const auto saved = tag;
		tag.name = "Continued edit";
		edits.RecordFrame(world, history, entity, label, saved, tag, {.changed = true});
		edits.CommitPending(world, history);
		edits.RecordFrame(world, history, entity, label, tag, tag, {.deactivatedAfterEdit = true});
		Check(history.Undo(world) && tag.name == saved.name && !history.IsDirty(),
		      "Editing after a save must undo to the saved value without a duplicate entry on deactivation");
		Check(history.Undo(world) && tag.name == before.name && !history.CanUndo(),
		      "An edit committed while active must still undo to its original value");
		Check(history.Redo(world) && history.Redo(world) && tag.name == "Continued edit",
		      "Redo must restore both committed segments");
	}

	void TestInspectorMaterialTintUndo()
	{
		World world;
		EditorHistory history;
		InspectorMaterialEdits edits;
		const Entity entity = AddEntity(world, "Edited material");
		auto& material = world.AddComponent<MeshRendererComponent>(entity);
		material.texturePath = "stone.dds";
		material.shaderPath = "mesh.hlsl";
		const auto original = material.tint;

		material.tint = {0.5f, 0.75f, 1.0f, 1.0f};
		edits.UpdateTint(world, history, entity, original, true, false);
		const auto intermediate = material.tint;
		const glm::vec4 finalTint{0.25f, 0.5f, 0.75f, 0.5f};
		material.tint = finalTint;
		edits.UpdateTint(world, history, entity, intermediate, true, false);
		Check(material.tint == finalTint && !history.CanUndo(),
		      "A live tint edit must update the component without adding history until it finishes");

		edits.UpdateTint(world, history, entity, finalTint, false, true);
		edits.CommitPending(world, history);
		Check(history.Undo(world) && material.tint == original && !history.CanUndo(),
		      "A continuous tint edit must undo to the original RGBA value in one step");
		Check(material.texturePath == "stone.dds" && material.shaderPath == "mesh.hlsl",
		      "Undoing a tint edit must preserve the assigned texture and shader");
		Check(history.Redo(world) && material.tint == finalTint && material.texturePath == "stone.dds" &&
		          material.shaderPath == "mesh.hlsl",
		      "Redo must restore the final tint and preserve the assigned texture and shader");
	}

	void TestInspectorMaterialTintPendingCommit()
	{
		World world;
		EditorHistory history;
		InspectorMaterialEdits edits;
		const Entity first = AddEntity(world, "First material");
		const Entity second = AddEntity(world, "Second material");
		auto& firstMaterial = world.AddComponent<MeshRendererComponent>(first);
		auto& secondMaterial = world.AddComponent<MeshRendererComponent>(second);
		const auto original = firstMaterial.tint;
		const auto secondOriginal = secondMaterial.tint;
		const glm::vec4 savedTint{0.5f, 1.0f, 1.0f, 1.0f};
		firstMaterial.tint = savedTint;
		edits.UpdateTint(world, history, first, original, true, false);
		edits.CommitPending(world, history);
		history.MarkSaved();
		edits.CommitPending(world, history);
		Check(!history.IsDirty(), "Committing an unchanged active tint again must not dirty the saved scene");

		firstMaterial.tint.r = 0.25f;
		edits.UpdateTint(world, history, first, savedTint, true, false);
		secondMaterial.tint.b = 0.5f;
		edits.UpdateTint(world, history, second, secondOriginal, true, true);
		Check(history.Undo(world) && secondMaterial.tint == secondOriginal && firstMaterial.tint.r == 0.25f,
		      "Undoing an immediate edit must affect only its own entity");
		Check(history.Undo(world) && firstMaterial.tint == savedTint && !history.IsDirty(),
		      "Switching entities must commit the previous edit from its last saved tint");
		Check(history.Undo(world) && firstMaterial.tint == original && !history.CanUndo(),
		      "The original tint must be restored without duplicate undo entries");
	}

	void TestInspectorMaterialTintDiscard()
	{
		World world;
		EditorHistory history;
		InspectorMaterialEdits edits;
		const Entity entity = AddEntity(world, "Edited material");
		auto& material = world.AddComponent<MeshRendererComponent>(entity);
		const auto original = material.tint;
		const glm::vec4 changedTint{0.5f, 0.5f, 0.5f, 1.0f};

		material.tint = changedTint;
		edits.UpdateTint(world, history, entity, original, true, false);
		material.tint = original;
		edits.UpdateTint(world, history, entity, changedTint, true, true);
		Check(!history.CanUndo(), "Returning the tint to its original value must not add history");

		material.tint = changedTint;
		edits.UpdateTint(world, history, entity, original, true, false);
		edits.Clear();
		edits.CommitPending(world, history);
		Check(!history.CanUndo(), "Clearing the tint edit must discard its pending history entry");

		material.tint = original;
		edits.UpdateTint(world, history, entity, changedTint, true, false);
		world.RemoveComponent<MeshRendererComponent>(entity);
		edits.CommitPending(world, history);
		Check(!history.CanUndo(), "A removed material component must not create a tint undo entry");
		edits.Clear();

		world.AddComponent<MeshRendererComponent>(entity).tint = changedTint;
		edits.UpdateTint(world, history, entity, original, true, false);
		world.DestroyEntity(entity);
		edits.CommitPending(world, history);
		Check(!history.CanUndo(), "A destroyed entity must not create a tint undo entry");
	}

	void TestViewportTransformEdit()
	{
		World world;
		EditorSelection selection;
		EditorHistory history;
		ViewportTransformEdit edit;
		const Entity parent = AddEntity(world, "Parent");
		const Entity child = AddEntity(world, "Child", parent);
		auto& parentTransform = world.GetRegistry().get<TransformComponent>(parent);
		auto& childTransform = world.GetRegistry().get<TransformComponent>(child);
		parentTransform.position = {2, 0, 0};
		parentTransform.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1));
		parentTransform.scale = {2, 2, 2};
		selection.Select(child);

		auto frame = edit.PrepareFrame(world, selection, NullEntity);
		Check(frame.has_value(), "A selected child transform must support manipulation");
		frame->worldMatrix[3] += glm::vec4(0, 4, 0, 0);
		edit.Apply(world, *frame, GizmoOperation::Translate);
		edit.UpdateUsage(world, history, true, true);
		selection.Select(parent);
		frame = edit.PrepareFrame(world, selection, NullEntity);
		Check(frame && edit.IsActive() && !history.CanUndo(), "Ongoing gestures must retain their target and defer undo");
		frame->worldMatrix[3] += glm::vec4(0, 2, 0, 0);
		edit.Apply(world, *frame, GizmoOperation::Translate);
		Check(glm::length(childTransform.position - glm::vec3(3, 0, 0)) < 0.001f &&
		          parentTransform.position == glm::vec3(2, 0, 0),
		      "World translation must convert to parent-local coordinates and keep the original target");
		edit.UpdateUsage(world, history, false, true);
		edit.UpdateUsage(world, history, false, true);
		Check(history.Undo(world) && !history.CanUndo() && childTransform.position == glm::vec3(0),
		      "Finishing a multi-frame gesture must record exactly one undo");
		Check(history.Redo(world) && glm::length(childTransform.position - glm::vec3(3, 0, 0)) < 0.001f,
		      "Redo must restore the final position");

		selection.Select(child);
		auto local = childTransform;
		local.rotation = glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 1, 0));
		frame = edit.PrepareFrame(world, selection, NullEntity);
		Check(frame.has_value(), "Rotation must prepare a frame for the child");
		frame->worldMatrix = frame->parentWorld * local.GetModelMatrix();
		edit.Apply(world, *frame, GizmoOperation::Rotate);
		edit.UpdateUsage(world, history, true, true);
		edit.UpdateUsage(world, history, false, true);
		Check(glm::abs(glm::dot(childTransform.rotation, local.rotation)) > 0.999f &&
		          childTransform.scale == glm::vec3(1),
		      "Rotation must apply only the local rotation");
		local.scale = {2, 3, 4};
		frame = edit.PrepareFrame(world, selection, NullEntity);
		Check(frame.has_value(), "Scaling must prepare a frame for the child");
		frame->worldMatrix = frame->parentWorld * local.GetModelMatrix();
		edit.Apply(world, *frame, GizmoOperation::Scale);
		edit.UpdateUsage(world, history, true, true);
		edit.UpdateUsage(world, history, false, true);
		Check(glm::length(childTransform.scale - local.scale) < 0.001f && history.Undo(world) &&
		          childTransform.scale == glm::vec3(1),
		      "Scaling must apply local scale and undo it independently");

		history.Clear();
		selection.Add(parent);
		frame = edit.PrepareFrame(world, selection, NullEntity);
		Check(frame && edit.IsGroupTranslation(selection), "Selecting parent and child must enable group translation");
		const auto childPosition = childTransform.position;
		frame->worldMatrix[3] += glm::vec4(4, 0, 0, 0);
		edit.Apply(world, *frame, GizmoOperation::Translate);
		edit.UpdateUsage(world, history, true, true);
		edit.UpdateUsage(world, history, false, true);
		Check(parentTransform.position == glm::vec3(6, 0, 0) && childTransform.position == childPosition,
		      "Group translation must move a selected hierarchy only once");
		Check(history.Undo(world) && !history.CanUndo() && parentTransform.position == glm::vec3(2, 0, 0),
		      "Group translation must undo in one step");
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

	void TestReparenting()
	{
		World world;
		EditorHistory history;
		EditorContext context{world, history};
		auto& registry = world.GetRegistry();
		const Entity parent = AddEntity(world, "Parent");
		const Entity first = AddEntity(world, "First sibling", parent);
		const Entity moved = AddEntity(world, "Moved", parent);
		const Entity last = AddEntity(world, "Last sibling", parent);
		const Entity descendant = AddEntity(world, "Descendant", moved);
		const Entity target = AddEntity(world, "Target");
		const Entity targetChild = AddEntity(world, "Target child", target);
		registry.get<TransformComponent>(target).position.x = 20;
		registry.get<TransformComponent>(moved).position.x = 2;
		registry.get<TransformComponent>(descendant).position.x = 3;
		world.AddComponent<MeshRendererComponent>(descendant);
		const auto& visibility = world.GetVisibilityRegistry();
		const auto checkPosition = [&](float x)
		{
			world.SyncVisibility();
			const auto* bounds = visibility.FindBounds(descendant);
			Check(bounds && bounds->has_value() && ((*bounds)->min.x + (*bounds)->max.x) * 0.5f == x,
			      "Descendant bounds must reflect the current parent transform");
			Check(registry.get<TransformComponent>(moved).position.x == 2, "Reparenting must preserve local transforms");
		};
		const auto checkParent = [&](Entity expected)
		{
			Check(registry.get<HierarchyComponent>(moved).parent == expected &&
			          registry.get<HierarchyComponent>(descendant).parent == moved,
			      "Only the moved root must change parent");
		};

		checkPosition(5);
		ReparentEntity(context, moved, target);
		checkParent(target);
		checkPosition(25);
		Check(registry.get<HierarchyComponent>(parent).children == eastl::vector<Entity>{first, last} &&
		          registry.get<HierarchyComponent>(target).children == eastl::vector<Entity>{targetChild, moved},
		      "The move must update both parent lists");

		context.selection.Select(moved);
		DeleteSelection(context);
		Check(history.Undo(world) && registry.valid(descendant), "Undo must restore the moved subtree after deletion");
		checkParent(target);
		Check(history.Undo(world) && !history.CanUndo(), "Undo must then restore the original parent");
		checkParent(parent);
		checkPosition(5);
		Check(registry.get<HierarchyComponent>(parent).children == eastl::vector<Entity>{first, moved, last} &&
		          registry.get<HierarchyComponent>(target).children == eastl::vector<Entity>{targetChild},
		      "Undo must restore the original sibling position");
		ReparentEntity(context, moved, parent);
		Check(history.CanRedo() && !history.CanUndo() && !history.IsDirty(), "A no-op must keep the redo chain");
		Check(history.Redo(world) && history.Redo(world) && !registry.valid(moved) && !registry.valid(descendant),
		      "Redo must move the subtree and delete it again");
		Check(history.Undo(world), "Undo deletion before moving the subtree to the root");
		ReparentEntity(context, moved, NullEntity);
		checkParent(NullEntity);
		Check(history.Undo(world), "Move to Root must be undoable");
		checkParent(target);
		Check(history.Redo(world), "Move to Root must be redoable");
		checkParent(NullEntity);
	}

	void TestReparentingWithoutHierarchy()
	{
		World world;
		EditorHistory history;
		EditorContext context{world, history};
		auto& registry = world.GetRegistry();
		const Entity child = world.CreateEntity();
		const Entity parent = world.CreateEntity();
		ReparentEntity(context, child, parent);
		Check(registry.get<HierarchyComponent>(child).parent == parent &&
		          registry.get<HierarchyComponent>(parent).children == eastl::vector<Entity>{child},
		      "A valid move must add missing hierarchy components");
		Check(history.Undo(world) && !registry.all_of<HierarchyComponent>(child) &&
		          !registry.all_of<HierarchyComponent>(parent),
		      "Undo must remove hierarchy components created by the move");
		Check(history.Redo(world), "Redo must support entities that originally had no hierarchy component");
		ReparentEntity(context, parent, child);
		Check(context.status.kind == EditorStatusKind::Danger && registry.get<HierarchyComponent>(child).parent == parent &&
		          registry.get<HierarchyComponent>(parent).parent == NullEntity,
		      "A move to a descendant must be rejected before any changes");
		ReparentEntity(context, child, child);
		Check(registry.get<HierarchyComponent>(child).parent == parent, "An entity cannot be its own parent");
		ReparentEntity(context, child, world.CreateEntity());
		Check(history.Undo(world), "A second valid move must append one history entry");
		context.mode = EditorMode::Play;
		ReparentEntity(context, child, NullEntity);
		Check(history.CanRedo() && registry.get<HierarchyComponent>(child).parent == parent,
		      "A move in Play mode must preserve the hierarchy and the redo stack");
		Check(history.Undo(world) && !history.CanUndo(), "Rejected changes must not create history entries");
	}
}

int main()
{
	TestSelection();
	TestSelectionRange();
	TestHierarchyRoots();
	TestHierarchyAncestors();
	TestHierarchyMotionTracking();
	TestHierarchyReparentDragDelivery();
	TestHierarchyReparentDragRelease();
	TestUnsavedSceneFlowSave();
	TestUnsavedSceneFlowDiscardAndCancel();
	TestApplyEditorScene();
	TestSaveEditorScene();
	TestEditorPanelVisibilityAndFocus();
	TestEditorPanelPendingEditCommit();
	TestEditorPanelPlayFocusAndReset();
	TestEditorTitleBarBounds();
	TestEditorTitleBarMaximizeButtonPriority();
	TestInspectorComponentEdits();
	TestInspectorPendingEditCommit();
	TestInspectorMaterialTintUndo();
	TestInspectorMaterialTintPendingCommit();
	TestInspectorMaterialTintDiscard();
	TestTranslation();
	TestViewportTransformEdit();
	TestDuplication();
	TestDeletion();
	TestDeletionUndoWithReusedHandle();
	TestEmptySelection();
	TestReparenting();
	ImGui::CreateContext();
	TestReparentingWithoutHierarchy();
	ImGui::DestroyContext();
}
