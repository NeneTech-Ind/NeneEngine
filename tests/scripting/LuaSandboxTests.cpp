#include "Core/JobSystem.h"
#include "Core/PathResolver.h"
#include "Core/ResourceLoadQueue.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/Components/ColliderComponent.h"
#include "ECS/Components/RigidbodyComponent.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Components/TransformComponent.h"
#include "ECS/Events/SceneRestoredEvent.h"
#include "ECS/PhysicsSettings.h"
#include "ECS/Systems/ISystem.h"
#include "ECS/Systems/PhysicsSystem.h"
#include "ECS/Systems/ScriptSystem.h"
#include "ECS/World.h"
#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"
#include "Editor/EditorPlayActions.h"
#include "Editor/EditorSceneLoader.h"
#include "Editor/EditorSceneSnapshot.h"
#include "Editor/EditorScriptActions.h"
#include "Editor/EditorScriptReloadFlow.h"
#include "Editor/InspectorScriptEdits.h"
#include "GameStates/GameStateMachine.h"
#include "GameStates/PlayState.h"
#include "Input/IInputHandler.h"
#include "Scene/Prefab/PrefabLibrary.h"
#include "Scene/RuntimeLevelLoader.h"
#include "Scene/SceneSerializer.h"
#include "Scripting/Bindings/ScriptEntity.h"
#include "Scripting/ScriptEngine.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <glm/vec3.hpp>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace
{
	using namespace NeneEngine;
	using namespace std::chrono_literals;
	namespace fs = std::filesystem;

	void Check(bool condition, std::string_view message)
	{
		if (!condition) throw std::runtime_error(std::string(message));
	}

	class TestAssets
	{
	  public:
		explicit TestAssets(const fs::path& directory = "assets/scripts")
		    : m_folder("sandbox_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())),
		      m_path(GetExecutableDirectory() / directory / m_folder)
		{
			Check(fs::create_directories(m_path), "Could not create private Lua test directory");
		}

		~TestAssets()
		{
			std::error_code error;
			fs::remove_all(m_path, error);
		}

		TestAssets(const TestAssets&) = delete;
		TestAssets& operator=(const TestAssets&) = delete;

		void Write(std::string_view name, std::string_view source)
		{
			const auto path = m_path / PathFromUtf8(name);
			std::ofstream file(path, std::ios::binary | std::ios::trunc);
			file << source;
			file.close();
			Check(static_cast<bool>(file), "Could not write Lua fixture");
			fs::last_write_time(path, m_writeTime += 2s);
		}

		[[nodiscard]] std::string Script(std::string_view name) const { return m_folder + "/" + std::string(name); }
		[[nodiscard]] std::string Module(std::string_view name) const { return m_folder + "." + std::string(name); }
		[[nodiscard]] const fs::path& Path() const { return m_path; }

	  private:
		std::string m_folder;
		fs::path m_path;
		fs::file_time_type m_writeTime = fs::file_time_type::clock::now();
	};

	class NoInput final : public IInputHandler
	{
	  public:
		bool IsKeyDown(KeyCode) const override { return false; }
		bool IsKeyPressed(KeyCode) const override { return false; }
		bool IsMouseButtonDown(int) const override { return false; }
		bool IsMouseButtonPressed(int) const override { return false; }
		glm::vec2 GetMousePosition() const override { return {}; }
		glm::vec2 GetMouseDelta() const override { return {}; }
		bool IsActionActive(std::string_view) const override { return false; }
		bool IsActionPressed(std::string_view) const override { return false; }
	};

	struct ScriptTest
	{
		TestAssets assets;
		JobSystem jobs;
		ResourceLoadQueue loads{jobs};
		ECS::World world;
		RuntimeLevelLoader levels{world, loads};
		PrefabLibrary prefabs{world, assets.Path()};
		NoInput input;
		ScriptEngine engine;

		ScriptTest()
		{
			jobs.Initialize(1);
			engine.Initialize(input, world, prefabs, loads,
			                  [this](std::string_view path) { return levels.Request(path, {}); });
			world.AddSystem(eastl::make_unique<ECS::ScriptSystem>(engine, world));
		}

		~ScriptTest()
		{
			world.NotifyPlayStopping();
			engine.Shutdown();
		}

		[[nodiscard]] ECS::Entity Actor(std::string_view name, std::string_view script,
		                                std::optional<int> limit = std::nullopt)
		{
			const auto entity = world.CreateEntity(std::string(name));
			(void)world.GetRegistry().get_or_emplace<ECS::TransformComponent>(entity);
			world.AddComponent<ECS::ScriptComponent>(entity, ECS::ScriptComponent{assets.Script(script), {}, limit});
			return entity;
		}

		[[nodiscard]] glm::vec3 Position(ECS::Entity entity)
		{
			return world.GetComponent<ECS::TransformComponent>(entity)->position;
		}

		void Tick() { world.Update(1.0f / 60.0f); }

		void WaitForReload()
		{
			const auto deadline = std::chrono::steady_clock::now() + 5s;
			while (engine.IsReloadPending() && std::chrono::steady_clock::now() < deadline)
			{
				loads.Pump();
				std::this_thread::sleep_for(1ms);
			}
			Check(!engine.IsReloadPending(), "Lua reload did not complete before the test deadline");
		}

		void Reload()
		{
			engine.ReloadChangedScripts();
			WaitForReload();
			Tick();
		}
	};

	std::string EnvironmentScript(int offset)
	{
		return "local offset = " + std::to_string(offset) + R"lua(
			assert(_G == _ENV)
			local count = 0
			local Actor = nene.Behaviour:extend()
			function Actor:on_start()
				self.starts = (self.starts or 0) + 1
			end
			function Actor:on_update()
				local name = self.entity:name()
				assert(nene.world.owner == nil or nene.world.owner == name)
				assert(math.owner == nil or math.owner == name)
				nene.world.owner, math.owner = name, name
				_G.frame = (_G.frame or 0) + 1
				count = count + 1
				self.updates = (self.updates or 0) + 1
				self.entity:set_position(nene.vec3(offset + _G.frame, count, 100 * self.starts + self.updates))
			end
			return Actor
		)lua";
	}

	void TestEditorScriptReload()
	{
		ScriptTest test;
		EditorScriptReloadFlow flow;
		const auto start = std::chrono::steady_clock::time_point{};
		test.assets.Write("actor.lua", EnvironmentScript(0));
		const auto actor = test.Actor("Actor", "actor.lua");
		test.Tick();
		Check(!test.engine.IsReloadPending(), "The initial script must be loaded before polling");

		test.assets.Write("actor.lua", EnvironmentScript(100));
		flow.PollChanges(test.engine, false, start);
		Check(!test.engine.IsReloadPending(), "Background polling must be skipped when editing is unavailable");
		flow.PollChanges(test.engine, true, start);
		Check(test.engine.IsReloadPending(), "The first background poll must queue a reload check");
		test.WaitForReload();
		test.Tick();
		Check(test.Position(actor).x == 101.0f, "Background polling must apply the edited script");

		test.assets.Write("actor.lua", EnvironmentScript(200));
		flow.PollChanges(test.engine, true, start + 499ms);
		Check(!test.engine.IsReloadPending(), "Background polling must wait for the full 500 ms interval");
		flow.PollChanges(test.engine, true, start + 500ms);
		Check(test.engine.IsReloadPending(), "Background polling must resume at the 500 ms boundary");
		test.WaitForReload();
		test.Tick();
		Check(test.Position(actor).x == 201.0f, "The next background poll must apply the new revision");

		const auto revision = test.engine.GetScriptRevision(test.assets.Script("actor.lua"));
		flow.RequestManualReload(test.engine, EditorMode::Edit);
		Check(flow.UpdateStatus(test.engine, 1.0).kind == EditorStatusKind::Muted,
		      "A pending manual reload must not report success");
		test.WaitForReload();
		flow.PollChanges(test.engine, true, start + 1s);
		Check(!test.engine.IsReloadPending(), "Polling must wait until the manual reload result is handled");
		const auto& success = flow.UpdateStatus(test.engine, 2.0);
		Check(success.kind == EditorStatusKind::Success && success.time == 2.0 &&
		          test.engine.GetScriptRevision(test.assets.Script("actor.lua")) > revision,
		      "Manual reload in Edit must reload even an unchanged script and report success");
		flow.PollChanges(test.engine, true, start + 1s);
		Check(test.engine.IsReloadPending(), "Polling must resume after the manual reload result is handled");
		test.WaitForReload();

		test.assets.Write("actor.lua", "local =");
		flow.RequestManualReload(test.engine, EditorMode::Play);
		test.WaitForReload();
		const auto& error = flow.UpdateStatus(test.engine, 3.0);
		Check(error.kind == EditorStatusKind::Danger && error.message.find("actor.lua") != std::string::npos,
		      "A manual reload in Play must report the failed script");
		Check(flow.UpdateStatus(test.engine, 4.0).time == 3.0, "A repeated error must keep its original timestamp");

		test.assets.Write("actor.lua", EnvironmentScript(300));
		flow.PollChanges(test.engine, true, start + 1500ms);
		Check(test.engine.IsReloadPending(), "A failed manual reload must not block recovery by polling");
		test.WaitForReload();
		test.Tick();
		Check(flow.UpdateStatus(test.engine, 5.0).kind == EditorStatusKind::Success &&
		          test.Position(actor).x == 301.0f,
		      "Fixing the script must update the running behaviour and replace the error with success");
	}

	void TestEditorPlayWaitsForScriptReload()
	{
		ScriptTest test;
		EditorScriptReloadFlow flow;
		Check(flow.PreparePlay(test.engine) && !flow.IsPlayPending() && !flow.ConsumeReadyPlay(test.engine),
		      "Play must start immediately when there are no scripts to reload");

		test.assets.Write("actor.lua", EnvironmentScript(0));
		const auto actor = test.Actor("Actor", "actor.lua");
		test.Tick();
		test.assets.Write("actor.lua", EnvironmentScript(100));
		Check(!flow.PreparePlay(test.engine) && flow.IsPlayPending() && !flow.ConsumeReadyPlay(test.engine),
		      "Play must wait for Lua reload to finish");
		test.WaitForReload();
		flow.PollChanges(test.engine, true, std::chrono::steady_clock::time_point{});
		Check(!test.engine.IsReloadPending(), "Background polling must wait while a Play request is pending");
		Check(flow.ConsumeReadyPlay(test.engine) && !flow.IsPlayPending() && !flow.ConsumeReadyPlay(test.engine),
		      "A ready Play request must be consumed exactly once");
		test.Tick();
		Check(test.Position(actor).x == 101.0f, "The new script must be active when Play becomes ready");

		test.assets.Write("actor.lua", EnvironmentScript(200));
		Check(!flow.PreparePlay(test.engine) && flow.IsPlayPending(), "A second Play request must wait for Lua again");
		flow.CancelPlay();
		Check(!flow.IsPlayPending() && test.engine.IsReloadPending(),
		      "Cancelling Play must clear the request while the Lua reload continues");
		test.WaitForReload();
		Check(!flow.ConsumeReadyPlay(test.engine), "Reload completion must not start a cancelled Play request");
	}

	void TestPausedFrameStepping()
	{
		ScriptTest test;
		test.assets.Write("step_counter.lua", R"lua(
			local Actor = nene.Behaviour:extend()
			function Actor:on_start()
				local p = self.entity:get_position()
				self.entity:set_position(nene.vec3(p.x + 1, p.y, p.z))
			end
			function Actor:on_update(dt)
				local p = self.entity:get_position()
				self.entity:set_position(nene.vec3(p.x, p.y + 1, dt))
			end
			return Actor
		)lua");
		const auto actor = test.Actor("Step counter", "step_counter.lua");
		test.world.GetRegistry().ctx().emplace<ECS::PhysicsSettings>(ECS::PhysicsSettings{false});
		test.world.AddSystem(eastl::make_unique<ECS::PhysicsSystem>(test.jobs));
		const auto body = test.world.CreateEntity("Moving body");
		test.world.AddComponent<ECS::TransformComponent>(body);
		test.world.AddComponent<ECS::ColliderComponent>(body);
		auto& rigidbody = test.world.AddComponent<ECS::RigidbodyComponent>(body);
		rigidbody.useGravity = false;
		rigidbody.velocity.x = 6.0f;

		GameStateMachine states;
		GameStateContext context{test.input, test.world, states, {}};
		states.PushState(eastl::make_unique<PlayState>(context));
		test.world.NotifyPlayStarted();
		states.TogglePause();
		constexpr float fixedStep = ECS::PhysicsSystem::FixedTimeStep;
		constexpr float frameDelta = fixedStep / 2.0f;

		for (int frame = 0; frame < 3; ++frame) states.Update(frameDelta);
		Check(states.IsPaused() && test.Position(body) == glm::vec3(0) && test.Position(actor) == glm::vec3(0),
		      "Paused frames must leave physics and Lua idle");

		states.RequestStep();
		Check(test.Position(body) == glm::vec3(0) && test.Position(actor) == glm::vec3(0),
		      "Requesting a step must wait for the gameplay update");
		states.Update(frameDelta);
		const auto firstPosition = test.Position(body);
		Check(states.IsPaused() && firstPosition.x > 0.0f && test.Position(actor) == glm::vec3(1, 1, fixedStep),
		      "One step must move the body and run one Lua update with the fixed delta");

		for (int frame = 0; frame < 3; ++frame) states.Update(frameDelta);
		Check(test.Position(body) == firstPosition && test.Position(actor) == glm::vec3(1, 1, fixedStep),
		      "Frames after a step must wait for the next request");

		states.RequestStep();
		states.Update(frameDelta);
		const auto secondPosition = test.Position(body);
		Check(states.IsPaused() && secondPosition.x > firstPosition.x &&
		          test.Position(actor) == glm::vec3(1, 2, fixedStep),
		      "A second step must advance physics and Lua without restarting the script");

		states.RequestStep();
		states.TogglePause();
		states.Update(frameDelta);
		Check(!states.IsPaused() && test.Position(body) == secondPosition &&
		          test.Position(actor) == glm::vec3(1, 3, frameDelta),
		      "Resume must discard the queued step and use the ordinary frame delta");

		states.TogglePause();
		states.RequestStep();
		test.world.NotifyPlayStopping();
		states.PopToBaseState();
		Check(!states.IsPaused(), "Stopping Play must remove the pause state");

		test.world.NotifyPlayStarted();
		states.TogglePause();
		for (int frame = 0; frame < 3; ++frame) states.Update(frameDelta);
		Check(states.IsPaused() && test.Position(body) == secondPosition &&
		          test.Position(actor) == glm::vec3(1, 3, frameDelta),
		      "A new Play session must start without the previous session's queued step");
	}

	void TestEnvironments()
	{
		ScriptTest test;
		test.assets.Write("actors.lua", EnvironmentScript(0));
		test.assets.Write("observer.lua", R"lua(
			local Actor = nene.Behaviour:extend()
			function Actor:on_update()
				assert(_G.frame == nil and nene.world.owner == nil and math.owner == nil)
				self.entity:set_position(nene.vec3(55, 0, 0))
			end
			return Actor
		)lua");
		const auto a = test.Actor("First", "actors.lua");
		const auto b = test.Actor("Second", "actors.lua");
		const auto observer = test.Actor("Observer", "observer.lua");
		const auto expect = [&](const glm::vec3& position, std::string_view failure)
		{
			Check(test.Position(a) == position && test.Position(b) == position, failure);
			Check(test.Position(observer).x == 55, "A different Lua file saw another entity's globals or API changes");
		};

		test.Tick();
		expect({1, 1, 101}, "Entities running the same file shared their Lua state on the first frame");
		test.Tick();
		expect({2, 2, 102}, "Globals, captured locals or API tables were shared across entities");
		test.assets.Write("actors.lua", EnvironmentScript(100));
		test.Reload();
		expect({101, 1, 103}, "Reload did not reset the environment and preserve self without rerunning on_start");
		test.assets.Write("actors.lua", "error('broken revision')");
		test.Reload();
		expect({102, 2, 104}, "A failed reload replaced the working environment");
		Check(test.engine.FindFailedScript() != nullptr, "Reload failure was not recorded");
		test.assets.Write("actors.lua", EnvironmentScript(200));
		test.Reload();
		expect({201, 1, 105}, "A corrected revision did not recover");
		Check(test.engine.FindFailedScript() == nullptr, "Recovery did not clear the reload failure");
		test.world.NotifyPlayStopping();
		test.Tick();
		expect({201, 1, 101}, "Stop/Play did not recreate script environments and self");
	}

	void TestSceneReplacementLifecycle()
	{
		ScriptTest test;
		test.assets.Write("actor.lua", R"lua(
			local Actor = nene.Behaviour:extend()
			function Actor:on_start()
				local position = self.entity:get_position()
				self.entity:set_position(nene.vec3(position.x, position.y + 1, position.z))
			end
			function Actor:on_update()
				local position = self.entity:get_position()
				assert(position.y == 1)
				self.entity:set_position(nene.vec3(position.x, position.y, position.z + 1))
			end
			function Actor:on_destroy()
				local position = self.entity:get_position()
				local increment = self.entity:name() == "Old" and 1 or 10
				self.entity:set_position(nene.vec3(position.x + increment, position.y, position.z))
			end
			return Actor
		)lua");

		const auto oldEntity = test.Actor("Old", "actor.lua");
		const ScriptEntity oldHandle(test.world, oldEntity);
		test.Tick();
		Check(test.Position(oldEntity) == glm::vec3(0, 1, 1), "Old behaviour did not start and update");

		ECS::World replacement;
		const auto newEntity = replacement.CreateEntity("New");
		Check(newEntity == oldEntity, "Scene lifecycle fixture must reuse the old entity ID");
		(void)replacement.GetRegistry().get_or_emplace<ECS::TransformComponent>(newEntity);
		const auto scriptPath = test.assets.Script("actor.lua");
		replacement.AddComponent<ECS::ScriptComponent>(newEntity, ECS::ScriptComponent{scriptPath, {}, std::nullopt});

		test.world.SwapSceneRegistry(replacement);
		Check(replacement.GetComponent<ECS::TransformComponent>(oldEntity)->position == glm::vec3(1, 1, 1),
		      "Old on_destroy must run exactly once with access to the old entity");
		Check(!oldHandle.IsValid(), "Old Lua entity handle must expire when the scene is replaced");
		Check(test.Position(newEntity) == glm::vec3(0), "New behaviour must wait for the next world update");

		test.Tick();
		Check(test.Position(newEntity) == glm::vec3(0, 1, 1), "New on_start must run before the first on_update");
		test.Tick();
		Check(test.Position(newEntity) == glm::vec3(0, 1, 2), "New on_start must run only once");
	}

	void TestEditorPlayTransitions()
	{
		ScriptTest test;
		test.assets.Write("play_transition.lua", R"lua(
			local Actor = nene.Behaviour:extend()
			function Actor:on_start()
				local position = self.entity:get_position()
				self.entity:set_position(nene.vec3(position.x, 10, position.z))
			end
			return Actor
		)lua");

		const auto actor = test.Actor("Editor actor", "play_transition.lua");
		EditorHistory history;
		EditorContext context{test.world, history};
		EditorSceneSnapshot snapshot;
		context.selection.Select(actor);

		auto& transform = *test.world.GetComponent<ECS::TransformComponent>(actor);
		const auto original = transform;
		transform.position.x = 1.0f;
		history.RecordComponentChange("First edit", actor, original, transform);
		const auto firstEdit = transform;
		transform.position.x = 2.0f;
		history.RecordComponentChange("Second edit", actor, firstEdit, transform);
		Check(history.Undo(test.world) && history.IsDirty(), "Play must start from a scene with Undo and Redo history");

		BeginEditorPlay(context, snapshot, test.levels);
		test.Tick();
		Check(test.Position(actor) == glm::vec3(1, 10, 0), "Lua must change the actor during Play");
		const auto runtimeEntity = test.world.CreateEntity("Runtime entity");
		context.selection.Add(runtimeEntity);
		Check(context.selection.GetActiveEntity() == runtimeEntity, "The runtime entity must be active before Stop");

		EndEditorPlay(context, snapshot, test.levels);
		Check(test.Position(actor) == glm::vec3(1, 0, 0), "Stop must restore the actor to its pre-Play transform");
		Check(!test.world.GetRegistry().valid(runtimeEntity), "Stop must remove entities created during Play");
		Check(context.selection.GetCount() == 1 && context.selection.GetActiveEntity() == actor,
		      "Stop must remove the runtime entity from selection and keep the editor actor selected");
		Check(history.IsDirty() && history.CanUndo() && history.CanRedo(),
		      "Stop must preserve the dirty state and both history stacks");
		Check(history.Undo(test.world) && test.Position(actor) == glm::vec3(0) && !history.IsDirty(),
		      "Undo after Stop must return to the saved state");
		Check(history.Redo(test.world) && test.Position(actor) == glm::vec3(1, 0, 0),
		      "Redo after Stop must restore the first edit");
		Check(history.Redo(test.world) && test.Position(actor) == glm::vec3(2, 0, 0) && history.IsDirty(),
		      "Redo after Stop must preserve the edit that was already undone before Play");
	}

	void TestEditorSceneLoading()
	{
		TestAssets assets("assets/scenes");
		ECS::World world;
		const auto original = world.CreateEntity("Original scene");
		ECS::World fixture;
		const auto actor = fixture.CreateEntity("Older scene");
		const auto olderPath = assets.Path() / "older.json";
		const auto latestPath = assets.Path() / "latest.json";
		const auto brokenPath = assets.Path() / "broken.json";
		SceneSerializer::SaveToFile(fixture, olderPath);
		fixture.GetComponent<ECS::TagComponent>(actor)->name = "Latest scene";
		SceneSerializer::SaveToFile(fixture, latestPath);
		assets.Write("broken.json", "{");

		JobSystem jobs;
		jobs.Initialize(1);
		ResourceLoadQueue loads(jobs);
		EditorSceneLoader loader;
		EditorSceneLoader::RequestToken readyToken;
		PreparedScene prepared;
		std::thread::id readyThread;
		int readyCount = 0;
		int errorCount = 0;
		std::string lastError;
		const auto onReady = [&](EditorSceneLoader::RequestToken token, PreparedScene scene)
		{
			++readyCount;
			readyThread = std::this_thread::get_id();
			readyToken = std::move(token);
			prepared = std::move(scene);
		};
		const auto onError = [&](const std::string& error)
		{
			++errorCount;
			lastError = error;
		};
		const auto drain = [&]
		{
			const auto deadline = std::chrono::steady_clock::now() + 5s;
			while (loads.GetPendingCount() != 0 && std::chrono::steady_clock::now() < deadline)
			{
				loads.Pump();
				std::this_thread::sleep_for(1ms);
			}
			Check(loads.GetPendingCount() == 0, "Editor scene load queue did not drain");
		};

		loader.Request(loads, brokenPath, world, onReady, onError);
		drain();
		Check(readyCount == 0 && errorCount == 1 && !lastError.empty(), "Invalid JSON must report a load error");

		loader.Request(loads, olderPath, world, onReady, onError);
		loader.Request(loads, brokenPath, world, onReady, onError);
		loader.Request(loads, latestPath, world, onReady, onError);
		drain();
		Check(readyCount == 1 && errorCount == 1 && prepared.world && !readyToken.expired(),
		      "Only the latest request may deliver a prepared scene or report an error");
		Check(readyThread == std::this_thread::get_id(), "The prepared scene must be delivered on the main thread");
		const auto tags = prepared.world->GetRegistry().view<const ECS::TagComponent>();
		Check(tags.size() == 1 && tags.get<const ECS::TagComponent>(tags.front()).name == "Latest scene",
		      "The prepared scene must contain the entity from the latest file");
		Check(world.GetComponent<ECS::TagComponent>(original)->name == "Original scene",
		      "Preparing a scene must leave the active world intact");

		loader.Request(loads, olderPath, world, onReady, onError);
		Check(readyToken.expired(), "A newer request must invalidate a token held for deferred application");
		loads.Pump(0);
		loader.Invalidate();
		drain();
		Check(readyCount == 1 && errorCount == 1, "Invalidating the loader must suppress queued completion");

		loads.Shutdown();
		loader.Request(loads, latestPath, world, onReady, onError);
		Check(readyCount == 1 && errorCount == 2 && lastError == "Resource loader is stopping",
		      "A stopped queue must report rejection without delivering a scene");
	}

	void TestRuntimeLevelLoading()
	{
		TestAssets assets("assets/scenes");
		ECS::World level;
		(void)level.CreateEntity("Loaded Level");
		SceneSerializer::SaveToFile(level, assets.Path() / "without_camera.json");
		const auto levelCamera = level.CreateEntity("Window Camera");
		auto& savedCamera = level.AddComponent<ECS::CameraComponent>(levelCamera);
		savedCamera.isPrimary = false;
		savedCamera.fovDegrees = 55.0f;
		savedCamera.aspectRatio = 1.0f;
		SceneSerializer::SaveToFile(level, assets.Path() / "valid.json");
		const auto extraCamera = level.CreateEntity("Extra Camera");
		auto& extra = level.AddComponent<ECS::CameraComponent>(extraCamera);
		extra.isPrimary = false;
		extra.fovDegrees = 30.0f;
		auto twoCameraScene = SceneSerializer::Serialize(level);
		assets.Write("two_cameras.json", twoCameraScene.dump());
		auto& entities = twoCameraScene.at("entities");
		std::reverse(entities.begin(), entities.end());
		assets.Write("two_cameras_reversed.json", twoCameraScene.dump());
		assets.Write("broken.json", "{");

		JobSystem jobs;
		jobs.Initialize(1);
		ResourceLoadQueue loads(jobs);
		ECS::World world;
		RuntimeLevelLoader loader(world, loads);
		const auto camera = world.CreateEntity("Window Camera");
		auto& windowCamera = world.AddComponent<ECS::CameraComponent>(camera);
		windowCamera.isPrimary = false;
		windowCamera.fovDegrees = 72.0f;
		windowCamera.aspectRatio = 1.5f;
		const auto sceneCamera = world.CreateEntity("Old Scene Camera");
		world.AddComponent<ECS::CameraComponent>(sceneCamera);
		const ECS::Entity windowCameras[] = {camera};
		const auto oldHandle = ScriptEntity(world, sceneCamera);
		const auto mainThread = std::this_thread::get_id();
		int replacements = 0;
		(void)world.GetEventBus().Subscribe<ECS::SceneRestoredEvent>([&](const ECS::SceneRestoredEvent& event)
		{
			Check(std::this_thread::get_id() == mainThread, "The runtime scene must be applied on the main thread");
			if (event.registryReplaced) ++replacements;
		});

		const auto drain = [&]
		{
			const auto deadline = std::chrono::steady_clock::now() + 5s;
			while (loads.GetPendingCount() != 0 && std::chrono::steady_clock::now() < deadline)
			{
				loads.Pump();
				std::this_thread::sleep_for(1ms);
			}
			Check(loads.GetPendingCount() == 0, "Runtime level queue did not drain");
		};
		const auto validPath = assets.Path().filename().string() + "/valid.json";
		const auto request = [&](std::string_view path) { return loader.Request(path, windowCameras); };
		Check(!request(validPath), "A load must require an active Play session");
		loader.BeginPlay();
		for (const auto* name : {"missing.json", "broken.json"})
		{
			Check(request(assets.Path().filename().string() + "/" + name), "Could not queue a level load");
			Check(!request(validPath), "A second request must be rejected while a load is pending");
			drain();
			Check(replacements == 0 && oldHandle.IsValid(), "A failed load must keep the current scene");
		}

		Check(request(validPath), "A load must be accepted after a failed attempt");
		loads.Pump(0);
		Check(replacements == 0 && oldHandle.IsValid(), "Submitting the job must leave the active scene intact");
		loader.EndPlay();
		loader.BeginPlay();
		drain();
		Check(replacements == 0 && oldHandle.IsValid(), "A completion from a stopped Play session must be ignored");

		Check(request(validPath), "The restarted Play session must be able to load a level");
		loads.Pump(0);
		windowCamera.aspectRatio = 2.0f;
		drain();
		Check(replacements == 1 && !oldHandle.IsValid(), "A successful load must replace the scene once");
		Check(world.HasComponent<ECS::CameraComponent>(camera) &&
		          world.GetComponent<ECS::CameraComponent>(camera)->fovDegrees == 55.0f &&
		          world.GetRegistry().view<ECS::CameraComponent>().size() == 1,
		      "Runtime loading must preserve the window camera ID and apply the new level's field of view");
		Check(world.GetComponent<ECS::CameraComponent>(camera)->aspectRatio == 2.0f,
		      "Runtime loading must preserve the current window aspect ratio if the window was resized during loading");
		bool foundLevel = false;
		for (const auto [entity, tag] : world.GetRegistry().view<const ECS::TagComponent>().each())
			if (tag.name == "Loaded Level") foundLevel = true;
		Check(foundLevel, "The requested level must be installed");

		Check(request(assets.Path().filename().string() + "/without_camera.json"),
		      "A level without a camera must be accepted");
		drain();
		const auto* retainedCamera = world.GetComponent<ECS::CameraComponent>(camera);
		Check(replacements == 2 && retainedCamera && retainedCamera->fovDegrees == 55.0f &&
		          retainedCamera->aspectRatio == 2.0f,
		      "A level without a camera must retain the existing window camera settings");

		for (const auto* name : {"two_cameras.json", "two_cameras_reversed.json"})
		{
			Check(request(assets.Script(name)), "A level with two cameras must be accepted");
			drain();
			const auto* matched = world.GetComponent<ECS::CameraComponent>(camera);
			const auto* tag = world.GetComponent<ECS::TagComponent>(camera);
			Check(matched && matched->fovDegrees == 55.0f && matched->aspectRatio == 2.0f &&
			          tag && tag->name == "Window Camera",
			      "Window camera name must take priority over scene entity order");
			Check(world.GetRegistry().view<ECS::CameraComponent>().size() == 2,
			      "The unmatched camera must remain in the loaded level");
		}
		Check(replacements == 4, "Both camera orders must load successfully");
	}

	void TestLuaLevelLoad()
	{
		ScriptTest test;
		TestAssets scenes("assets/scenes");
		const fs::path fileName{u8"\u0443\u0440\u043e\u0432\u0435\u043d\u044c.json"};
		const auto path = GenericPathToUtf8(scenes.Path().filename() / fileName);
		test.assets.Write("loaded_actor.lua", R"lua(
			local Actor = nene.Behaviour:extend()
			function Actor:on_start()
				local position = self.entity:get_position()
				self.entity:set_position(nene.vec3(position.x + 1, position.y, position.z))
			end
			function Actor:on_update()
				local position = self.entity:get_position()
				assert(position.x == 1)
				self.entity:set_position(nene.vec3(position.x, position.y + 1, position.z))
			end
			return Actor
		)lua");
		ECS::World nextLevel;
		const auto loadedActor = nextLevel.CreateEntity("Loaded from Lua");
		nextLevel.AddComponent<ECS::TransformComponent>(loadedActor);
		nextLevel.AddComponent<ECS::ScriptComponent>(
		    loadedActor, ECS::ScriptComponent{test.assets.Script("loaded_actor.lua"), {}, std::nullopt});
		SceneSerializer::SaveToFile(nextLevel, scenes.Path() / fileName);

		const auto expectLoadRejected = "local ok, err = pcall(nene.world.load_level, '" + path + "')\n" + R"lua(
			assert(not ok and tostring(err):find("cannot change the world during script loading", 1, true))
		)lua";
		test.assets.Write("level_module.lua", expectLoadRejected + "return true\n");
		test.assets.Write("load_level.lua", expectLoadRejected + "local path = '" + path + "'\nlocal module = '" +
		                                      test.assets.Module("level_module") + "'\n" + R"lua(
			local Actor = nene.Behaviour:extend()
			function Actor:on_update()
				assert(require(module))
				assert(nene.world.load_level(path) == true)
				assert(nene.world.load_level(path) == false)
				self.entity:set_position(nene.vec3(7, 0, 0))
			end
			function Actor:on_destroy()
				assert(self.entity:name() == "Level Loader")
				local position = self.entity:get_position()
				self.entity:set_position(nene.vec3(position.x + 1, 0, 0))
				nene.world.stop_play()
			end
			return Actor
		)lua");

		const auto actor = test.Actor("Level Loader", "load_level.lua");
		const ScriptEntity oldEntity(test.world, actor);
		struct ReplacementProbe final : ECS::ISystem
		{
			ECS::Entity actor;
			int replacements = 0;

			explicit ReplacementProbe(ECS::Entity entity) : actor(entity) {}
			void Update(ECS::World&, float) override {}
			void OnSceneReplacing(ECS::World& world) override
			{
				const auto* transform = world.GetComponent<ECS::TransformComponent>(actor);
				Check(transform && transform->position.x == 8.0f,
				      "Old on_destroy must run exactly once before the registry swap");
				++replacements;
			}
		};
		auto probe = eastl::make_unique<ReplacementProbe>(actor);
		const auto& observed = *probe;
		test.world.AddSystem(std::move(probe));

		const auto drain = [&]
		{
			const auto deadline = std::chrono::steady_clock::now() + 5s;
			while (test.loads.GetPendingCount() != 0 && std::chrono::steady_clock::now() < deadline)
			{
				test.loads.Pump();
				std::this_thread::sleep_for(1ms);
			}
			Check(test.loads.GetPendingCount() == 0, "The Lua level load queue did not drain");
		};
		test.levels.BeginPlay();
		test.Tick();
		Check(oldEntity.IsValid() && test.Position(actor).x == 7.0f,
		      "Lua must reject loads during script and module initialization and finish on_update after queuing a load");
		Check(test.loads.GetPendingCount() == 1, "Lua must queue exactly one level load");

		test.loads.Pump(0);
		test.levels.EndPlay();
		test.world.NotifyPlayStopping();
		drain();
		Check(observed.replacements == 0 && oldEntity.IsValid() && test.Position(actor).x == 8.0f,
		      "Stop must destroy the active behaviour and discard the level it requested");

		test.levels.BeginPlay();
		test.world.NotifyPlayStarted();
		test.Tick();
		Check(test.loads.GetPendingCount() == 1, "A restarted Lua behaviour must be able to request a level again");
		drain();
		Check(observed.replacements == 1 && !oldEntity.IsValid(), "The level requested from Lua must be applied once");
		Check(test.world.ConsumePlayStopRequest(), "The old on_destroy stop_play request must survive the level swap");
		Check(!test.world.ConsumePlayStopRequest(), "The editor must be able to consume the Stop request once");
		const auto tags = test.world.GetRegistry().view<const ECS::TagComponent>();
		Check(tags.size() == 1 && tags.get<const ECS::TagComponent>(tags.front()).name == "Loaded from Lua",
		      "Lua must load the level addressed by its UTF-8 path");
		const auto newActor = tags.front();
		Check(test.Position(newActor) == glm::vec3(0), "The new behaviour must wait for the next game update");
		test.Tick();
		Check(test.Position(newActor) == glm::vec3(1, 1, 0), "New on_start must precede its first on_update");
		test.Tick();
		Check(test.Position(newActor) == glm::vec3(1, 2, 0), "New on_start must run exactly once");
	}

	void TestModules()
	{
		ScriptTest test;
		const auto writeCounter = [&](int offset, std::string_view initializer = {})
		{
			test.assets.Write("counter.lua", std::string(initializer) + "local offset = " + std::to_string(offset) + R"lua(
				local count = 0
				return { offset = offset, bump = function()
					count = count + 1
					return count
				end }
			)lua");
		};
		writeCounter(10);
		test.assets.Write("outer.lua", "return require('" + test.assets.Module("counter") + "')");
		test.assets.Write("actors.lua", "local module = '" + test.assets.Module("outer") + R"lua('
			local Actor = nene.Behaviour:extend()
			function Actor:on_update()
				local exports = require(module)
				assert(rawequal(exports, require(module)))
				exports.writes = (exports.writes or 0) + 1
				self.entity:set_position(nene.vec3(exports.offset + exports.bump(), exports.writes, 0))
			end
			return Actor
		)lua");
		const auto a = test.Actor("First import", "actors.lua");
		const auto b = test.Actor("Second import", "actors.lua");
		const auto expect = [&](const glm::vec3& position, std::string_view failure)
		{
			Check(test.Position(a) == position && test.Position(b) == position, failure);
		};
		test.Tick();
		expect({11, 1, 0}, "Module exports or module closures were shared across entities");
		test.Tick();
		expect({12, 2, 0}, "Repeated require did not preserve the instance's module state");
		writeCounter(20);
		test.Reload();
		expect({21, 1, 0}, "A change to a nested module first loaded from a callback was missed");
		test.assets.Write("counter.lua", "error('broken module')");
		test.Reload();
		expect({22, 2, 0}, "A failed module reload replaced the working instance");
		const auto later = test.Actor("Late import", "actors.lua");
		test.Tick();
		Check(test.Position(later) == glm::vec3(21, 1, 0), "A new instance lost access to the working module revision");
		test.assets.Write("offset.lua", "return 30");
		writeCounter(30, "assert(require('" + test.assets.Module("offset") + "') == 30)\n");
		test.Reload();
		expect({31, 1, 0}, "Reload did not recover after discovering a new transitive import");
		Check(test.Position(later) == glm::vec3(31, 1, 0) && test.engine.FindFailedScript() == nullptr,
		      "Module recovery did not reach all instances");
	}

	void TestUnicodeScriptPaths()
	{
		ScriptTest test;
		const auto folder = GenericPathToUtf8(fs::path{u8"\u65E5"});
		const auto actorFile = folder + "/actor_" + folder + ".lua";
		const auto moduleFile = folder + "/module_" + folder + ".lua";
		const auto moduleName = test.assets.Module(folder + ".module_" + folder);
		fs::create_directory(test.assets.Path() / PathFromUtf8(folder));
		test.assets.Write(moduleFile, "return 10");
		test.assets.Write(actorFile, "local offset = require('" + moduleName + R"lua(')
			local Actor = nene.Behaviour:extend()
			function Actor:on_update()
				self.entity:set_position(nene.vec3(offset, 0, 0))
			end
			return Actor
		)lua");
		(void)test.Actor("Unicode script", actorFile);

		TestAssets scenes("assets/scenes");
		const auto scenePath = scenes.Path() / "unicode_script.json";
		SceneSerializer::SaveToFile(test.world, scenePath);
		SceneSerializer::LoadFromFile(scenePath, test.world);
		const auto scripts = test.world.GetRegistry().view<ECS::ScriptComponent>();
		Check(scripts.size() == 1, "The scene must restore its script component");
		const auto actor = *scripts.begin();
		Check(scripts.get<ECS::ScriptComponent>(actor).scriptPath == test.assets.Script(actorFile),
		      "The saved scene must preserve the UTF-8 script path");
		test.Tick();
		Check(test.Position(actor).x == 10, "A script and module under a Unicode path must load");

		test.assets.Write(moduleFile, "return 20");
		test.Reload();
		Check(test.Position(actor).x == 20, "Changes to a module under a Unicode path must reload");
	}

	void TestInspectorScriptFieldEdit()
	{
		ScriptTest test;
		test.assets.Write("editable_fields.lua", R"lua(
			local Demo = nene.Behaviour:extend()
			Demo.fields = { count = 3 }
			Demo.field_metadata = { count = { type = "int", min = 0, max = 10 } }
			return Demo
		)lua");
		const auto entity = test.Actor("Editable fields", "editable_fields.lua");
		auto& script = test.world.GetRegistry().get<ECS::ScriptComponent>(entity);
		const auto path = PathFromUtf8(script.scriptPath);
		const auto* schema = test.engine.LoadFieldSchema(path);
		Check(schema && schema->size() == 1 && schema->front().name == "count", "Initial field schema must load");
		EditorHistory history;
		ScriptFieldEdit edit{entity, script.scriptPath, test.engine.GetScriptRevision(path), "count", 3, 99};
		Check(ApplyScriptFieldEdit(test.world, history, test.engine, edit) == ScriptFieldEditResult::KeepDraft &&
		          script.fields.empty() && !history.CanUndo(),
		      "Invalid input against an unchanged schema must leave the draft editable");

		edit.value = 7;
		Check(ApplyScriptFieldEdit(test.world, history, test.engine, edit) == ScriptFieldEditResult::ClearDraft &&
		          eastl::get<int>(script.fields.at("count")) == 7,
		      "A valid script field edit must apply its override and clear the draft");
		Check(history.Undo(test.world) && script.fields.empty() && !history.CanUndo(),
		      "Undo must restore the default in one step");
		Check(history.Redo(test.world) && eastl::get<int>(script.fields.at("count")) == 7,
		      "Redo must restore the override");
		history.Clear();

		edit.before = 7;
		edit.value = 8;
		test.assets.Write("editable_fields.lua", R"lua(
			local Demo = nene.Behaviour:extend()
			Demo.fields = { replacement = true }
			return Demo
		)lua");
		test.Reload();
		schema = test.engine.GetFieldSchema(path);
		Check(schema && schema->size() == 1 && schema->front().name == "replacement" &&
		          test.engine.GetScriptRevision(path) != edit.scriptRevision,
		      "Hot reload must replace the schema");
		Check(ApplyScriptFieldEdit(test.world, history, test.engine, edit) == ScriptFieldEditResult::ClearDraft &&
		          eastl::get<int>(script.fields.at("count")) == 7 && !history.CanUndo(),
		      "A draft for a removed field must be discarded without changing history or the existing override");
	}

	void TestInspectorScriptEditSwitchesTargets()
	{
		ScriptTest test;
		test.assets.Write("edit_targets.lua", R"lua(
			local Demo = nene.Behaviour:extend()
			Demo.fields = { count = 3, enabled = false }
			Demo.field_metadata = { count = { type = "int" } }
			return Demo
		)lua");
		const auto first = test.Actor("First", "edit_targets.lua");
		const auto second = test.Actor("Second", "edit_targets.lua");
		const auto& firstScript = test.world.GetRegistry().get<ECS::ScriptComponent>(first);
		const auto& secondScript = test.world.GetRegistry().get<ECS::ScriptComponent>(second);
		const auto scriptPath = firstScript.scriptPath;
		const auto path = PathFromUtf8(scriptPath);
		Check(test.engine.LoadFieldSchema(path) != nullptr, "The script field schema must load");
		const auto revision = test.engine.GetScriptRevision(path);
		EditorHistory history;
		EditorContext context{test.world, history};
		InspectorScriptEdits edits;

		edits.Update(context, test.engine, first, scriptPath, revision, "count", 3, 5);
		edits.Update(context, test.engine, first, scriptPath, revision, "count", 3, 7);
		const auto* draft = edits.GetDraftValue(first, scriptPath, "count");
		Check(draft && eastl::get<int>(*draft) == 7 && firstScript.fields.empty() && !history.CanUndo(),
		      "Repeated updates must change only the draft until editing finishes");
		Check(!edits.GetDraftValue(first, "different.lua", "count") &&
		          !edits.GetDraftValue(first, scriptPath, "enabled") &&
		          !edits.GetDraftValue(second, scriptPath, "count"),
		      "The draft must be visible only for its entity, script path and field");

		edits.Update(context, test.engine, first, scriptPath, revision, "enabled", false, true);
		Check(eastl::get<int>(firstScript.fields.at("count")) == 7 && !firstScript.fields.contains("enabled") &&
		          edits.GetDraftValue(first, scriptPath, "enabled"),
		      "Editing a new field must commit the old draft and keep the new draft pending");

		edits.Update(context, test.engine, second, scriptPath, revision, "enabled", false, true);
		Check(eastl::get<bool>(firstScript.fields.at("enabled")) && secondScript.fields.empty() &&
		          !edits.HasDraftFor(first) && edits.HasDraftFor(second),
		      "Editing the same field on a different entity must finish the previous entity's draft");

		edits.Finish(context, test.engine);
		edits.Finish(context, test.engine);
		Check(!edits.HasDraftFor(second) && eastl::get<bool>(secondScript.fields.at("enabled")),
		      "Finishing must apply the draft to its entity and clear it");
		Check(history.Undo(test.world) && secondScript.fields.empty() && firstScript.fields.size() == 2,
		      "The last undo must affect only the second entity");
		Check(history.Undo(test.world) && !firstScript.fields.contains("enabled") &&
		          eastl::get<int>(firstScript.fields.at("count")) == 7,
		      "The next undo must restore the first entity's other field");
		Check(history.Undo(test.world) && firstScript.fields.empty() && !history.CanUndo(),
		      "Repeated updates to the initial field must produce a single undo entry");
	}

	void TestInspectorScriptEditDiscardTransitions()
	{
		ScriptTest test;
		constexpr auto file = "edit_discard.lua";
		test.assets.Write(file, R"lua(
			local Demo = nene.Behaviour:extend()
			Demo.fields = { count = 3 }
			Demo.field_metadata = { count = { type = "int", min = 0, max = 10 } }
			return Demo
		)lua");
		const auto entity = test.Actor("Editable fields", file);
		const auto& script = test.world.GetRegistry().get<ECS::ScriptComponent>(entity);
		const auto scriptPath = script.scriptPath;
		const auto path = PathFromUtf8(scriptPath);
		Check(test.engine.LoadFieldSchema(path) != nullptr, "The bounded script field schema must load");
		const auto revision = test.engine.GetScriptRevision(path);
		EditorHistory history;
		EditorContext context{test.world, history};
		InspectorScriptEdits edits;

		edits.Update(context, test.engine, entity, scriptPath, revision, "count", 3, 99);
		edits.Finish(context, test.engine);
		const auto* draft = edits.GetDraftValue(entity, scriptPath, "count");
		Check(draft && eastl::get<int>(*draft) == 99 && script.fields.empty() && !history.CanUndo(),
		      "An invalid draft must remain editable while its schema revision is current");

		test.assets.Write(file, R"lua(
			local Demo = nene.Behaviour:extend()
			Demo.fields = { count = 3 }
			Demo.field_metadata = { count = { type = "int", min = 0, max = 5 } }
			return Demo
		)lua");
		test.Reload();
		const auto newRevision = test.engine.GetScriptRevision(path);
		Check(newRevision != revision, "Reload must update the script revision");
		edits.FinishOnRevisionChange(context, test.engine, scriptPath, newRevision);
		Check(!edits.HasDraftFor(entity) && script.fields.empty() && !history.CanUndo(),
		      "A now-stale invalid draft must be cleared without creating an undo entry");

		edits.Update(context, test.engine, entity, scriptPath, newRevision, "count", 3, 4);
		context.mode = EditorMode::Play;
		edits.Finish(context, test.engine);
		Check(!edits.HasDraftFor(entity) && script.fields.empty() && !history.CanUndo(),
		      "Finishing a valid draft in Play Mode must discard it");

		context.mode = EditorMode::Edit;
		edits.Update(context, test.engine, entity, scriptPath, newRevision, "count", 3, 4);
		edits.Clear();
		edits.Finish(context, test.engine);
		Check(!edits.HasDraftFor(entity) && script.fields.empty() && !history.CanUndo(),
		      "Clearing transient state on scene load must discard the draft without committing it");
	}

	void TestScriptFieldsAndTagsSerialization()
	{
		const auto components = nlohmann::json::parse(R"json({
			"Tag": {"name": "Tagged actor", "tags": ["zeta", "alpha", "zeta"]},
			"ScriptComponent": {
				"scriptPath": "actor.lua",
				"fields": {
					"active": {"type": "bool", "value": true},
					"count": {"type": "int", "value": 4},
					"speed": {"type": "float", "value": 1.5},
					"mode": {"type": "string", "value": "walk"},
					"offset": {"type": "vec3", "value": {"x": 1, "y": 2, "z": 3}}
				}
			}
		})json");
		auto expectedTag = components.at("Tag");
		expectedTag["tags"] = {"alpha", "zeta"};
		const auto checkComponents = [&](const nlohmann::json& written)
		{
			Check(written.at("Tag") == expectedTag, "Tags must remain a sorted, unique JSON array");
			Check(written.at("ScriptComponent") == components.at("ScriptComponent"),
			      "Script fields must retain their names, types and values in JSON");
		};

		TestAssets assets("assets/scenes");
		const auto scenePath = assets.Path() / "tagged.json";
		const nlohmann::json entity{{"id", 1}, {"components", components}};
		const nlohmann::json scene{{"version", SceneSerializer::CurrentVersion}, {"entities", {entity}}};
		assets.Write("tagged.json", scene.dump());
		ECS::World world;
		SceneSerializer::LoadFromFile(scenePath, world);
		SceneSerializer::SaveToFile(world, scenePath);
		checkComponents(SceneSerializer::ReadFromFile(scenePath).at("entities").at(0).at("components"));

		const nlohmann::json prefab{{"components", components}};
		assets.Write("tagged.prefab.json", prefab.dump());
		PrefabLibrary prefabs(world, assets.Path());
		const auto instance = prefabs.Instantiate("tagged");
		const auto saved = prefabs.CreateFromEntity("round_trip", instance);
		const auto document = SceneSerializer::ReadFromFile(assets.Path() / saved);
		checkComponents(document.at("entities").at(0).at("components"));
	}

	void TestInstructionLimits()
	{
		ScriptTest test;
		constexpr int lowLimit = 1'000;
		constexpr int highLimit = 100'000;
		const std::string work = "local sum = 0; for i = 1, 5000 do sum = sum + i end\n";
		test.assets.Write("init.lua", work + EnvironmentScript(0));
		test.assets.Write("work.lua", work + "return true");
		test.assets.Write("callback.lua", "local module = '" + test.assets.Module("work") + R"lua('
			local Actor = nene.Behaviour:extend()
			function Actor:on_update()
				pcall(require, module)
				self.entity:set_position(nene.vec3(10, 0, 0))
			end
			return Actor
		)lua");
		test.assets.Write("reload.lua", EnvironmentScript(0));
		const auto initLow = test.Actor("Low initialization budget", "init.lua", lowLimit);
		const auto initHigh = test.Actor("High initialization budget", "init.lua", highLimit);
		const auto callbackLow = test.Actor("Low callback budget", "callback.lua", lowLimit);
		const auto callbackHigh = test.Actor("High callback budget", "callback.lua", highLimit);
		const auto reload = test.Actor("Existing behaviour", "reload.lua", lowLimit);
		test.Tick();
		Check(test.Position(initLow).x == 0 && test.Position(initHigh).x == 1,
		      "Initialization did not obey the instance limit");
		Check(test.Position(callbackLow).x == 0 && test.Position(callbackHigh).x == 10,
		      "Loading a module inside a callback did not consume the caller's budget");
		test.assets.Write("reload.lua", work + EnvironmentScript(100));
		test.Reload();
		Check(test.Position(reload) == glm::vec3(2, 2, 102), "A limit error during reload discarded the working instance");
		for (const auto entity : {initLow, callbackLow, reload})
			test.world.GetComponent<ECS::ScriptComponent>(entity)->instructionLimit = highLimit;
		test.Tick();
		Check(test.Position(initLow).x == 1 && test.Position(callbackLow).x == 10 &&
		          test.Position(reload) == glm::vec3(101, 1, 103),
		      "Raising the limit did not retry failed initialization or recover a faulted callback");

		(void)test.Actor("Default budget", "reload.lua");
		const auto file = test.assets.Path() / "scene.json";
		SceneSerializer::SaveToFile(test.world, file);
		ECS::World restored;
		SceneSerializer::LoadFromFile(file, restored);
		int defaults = 0;
		int configured = 0;
		for (const auto [entity, script] : restored.GetRegistry().view<const ECS::ScriptComponent>().each())
		{
			(void)entity;
			if (!script.instructionLimit) ++defaults;
			if (script.instructionLimit == highLimit) ++configured;
		}
		Check(defaults == 1 && configured == 5, "Scene round trip lost a limit or changed a legacy default");

		(void)test.prefabs.CreateFromEntity("configured", reload);
		const auto fromPrefab = test.prefabs.Instantiate("configured");
		Check(test.world.GetComponent<ECS::ScriptComponent>(fromPrefab)->instructionLimit == highLimit,
		      "Prefab round trip lost its configured limit");

		auto invalid = SceneSerializer::ReadFromFile(file);
		auto& component = invalid["entities"][0]["components"]["ScriptComponent"];
		for (const auto& value : {nlohmann::json(0), nlohmann::json(-1), nlohmann::json(1.5),
		                          nlohmann::json("1000"), nlohmann::json(nullptr),
		                          nlohmann::json(static_cast<std::uint64_t>((std::numeric_limits<int>::max)()) + 1)})
		{
			component["instructionLimit"] = value;
			bool rejected = false;
			try
			{
				(void)SceneSerializer::Prepare(invalid);
			}
			catch (const std::runtime_error& error)
			{
				rejected = std::string_view(error.what()).find("instructionLimit") != std::string_view::npos;
			}
			Check(rejected, "Scene accepted an invalid instructionLimit");
		}
	}

	void TestLazyModuleCallbackContext()
	{
		ScriptTest test;
		const auto writeModule = [&](int multiplier)
		{
			test.assets.Write("runtime_module.lua",
			                  "_G.moduleFactor = assert(_G.factor, 'missing callback context')\nreturn _G.moduleFactor * " +
			                      std::to_string(multiplier));
		};
		writeModule(10);
		test.assets.Write("runtime_actor.lua", "local module = '" + test.assets.Module("runtime_module") + R"lua('
			local Actor = nene.Behaviour:extend()
			function Actor:on_update()
				_G.factor = self.entity:name() == "First" and 2 or 3
				local value = require(module)
				assert(_G.moduleFactor == _G.factor and _G.failedWrite == nil)
				self.entity:set_position(nene.vec3(value, 0, 0))
			end
			return Actor
		)lua");
		const auto first = test.Actor("First", "runtime_actor.lua");
		const auto second = test.Actor("Second", "runtime_actor.lua");
		test.Tick();
		Check(test.Position(first).x == 20 && test.Position(second).x == 30,
		      "The lazy module did not read each callback's globals");
		writeModule(20);
		test.Reload();
		Check(test.Position(first).x == 40 && test.Position(second).x == 60,
		      "Reload tried to run a lazy module outside its callback context");
		test.assets.Write("runtime_module.lua", "_G.failedWrite = true; error('broken contextual module')");
		test.Reload();
		Check(test.Position(first).x == 40 && test.Position(second).x == 60,
		      "A failed lazy import lost the previous module value");
		Check(test.engine.FindFailedScript() != nullptr, "A lazy-module fallback was not reported");
		const auto newcomer = test.Actor("New", "runtime_actor.lua");
		test.Tick();
		Check(test.Position(newcomer).x == 60, "A new actor could not load the previous working bytecode");
		writeModule(30);
		test.Reload();
		Check(test.Position(first).x == 60 && test.Position(second).x == 90 && test.Position(newcomer).x == 90,
		      "A corrected lazy module did not reach existing and new actors");
		Check(test.engine.FindFailedScript() == nullptr, "Successful module recovery kept a stale error");
	}

	std::string ReloadActor(const TestAssets& assets, int offset)
	{
		return "local offset = " + std::to_string(offset) + "\nlocal module = '" +
		       assets.Module("runtime_module") + R"lua('
			local Actor = nene.Behaviour:extend()
			function Actor:on_update()
				_G.factor = self.entity:name() == "Low" and 2 or 3
				self.frames = (self.frames or 0) + 1
				self.entity:set_position(nene.vec3(require(module) + offset, self.frames, 0))
			end
			return Actor
		)lua";
	}

	void TestLazyReloadInstructionLimit()
	{
		ScriptTest test;
		test.assets.Write("runtime_module.lua", "return assert(_G.factor) * 10");
		test.assets.Write("actor.lua", ReloadActor(test.assets, 0));
		const auto low = test.Actor("Low", "actor.lua", 4'000);
		const auto high = test.Actor("High", "actor.lua", 100'000);
		test.Tick();
		Check(test.Position(low) == glm::vec3(20, 1, 0) && test.Position(high) == glm::vec3(30, 1, 0),
		      "Actors did not load the working module");
		test.assets.Write("runtime_module.lua",
		                  "local total = 0; for i=1,20000 do total=total+i end; return assert(_G.factor) * 20");
		test.Reload();
		Check(test.Position(low) == glm::vec3(20, 1, 0), "The old callback ran in the failed update frame");
		Check(test.engine.FindFailedScript() != nullptr, "A failed lazy reload did not surface in the editor");
		test.Tick();
		Check(test.Position(low) == glm::vec3(20, 2, 0) && test.Position(high) == glm::vec3(60, 3, 0),
		      "The budget error did not roll back just the affected actor");
		test.world.GetComponent<ECS::ScriptComponent>(low)->instructionLimit = 100'000;
		test.Tick();
		Check(test.Position(low) == glm::vec3(40, 3, 0), "Raising the limit did not retry the pending revision");
		Check(test.engine.FindFailedScript() == nullptr, "A successful retry left a stale budget failure");
		test.assets.Write("runtime_module.lua", "return assert(_G.factor) * 30");
		test.Reload();
		Check(test.Position(low).x == 60 && test.Position(high).x == 90 && test.engine.FindFailedScript() == nullptr,
		      "A fixed module did not reach both actors");
	}

	void TestReloadWithoutModulesKeepsLatestRevision()
	{
		ScriptTest test;
		test.assets.Write("actor.lua", EnvironmentScript(0));
		const auto actor = test.Actor("Actor", "actor.lua");
		test.Tick();
		test.assets.Write("actor.lua", EnvironmentScript(100));
		test.Reload();
		Check(test.Position(actor) == glm::vec3(101, 1, 102), "The module-free revision did not become active");

		test.assets.Write("broken.lua", "error('broken lazy module')");
		test.assets.Write("actor.lua", "local module = '" + test.assets.Module("broken") + R"lua('
			local Actor = nene.Behaviour:extend()
			function Actor:on_update() require(module) end
			return Actor
		)lua");
		test.Reload();
		Check(test.engine.FindFailedScript() != nullptr, "The failed lazy import was not reported");
		test.Tick();
		Check(test.Position(actor) == glm::vec3(102, 2, 103),
		      "A failed reload must restore the latest working revision and self, not an older backup");

		test.assets.Write("actor.lua", EnvironmentScript(200));
		test.Reload();
		Check(test.Position(actor) == glm::vec3(201, 1, 104) && test.engine.FindFailedScript() == nullptr,
		      "A corrected revision did not recover after the rollback");
	}

	void TestNestedStateRollback()
	{
		ScriptTest test;
		test.assets.Write("actor.lua", R"lua(
			local Actor = nene.Behaviour:extend()
			local retained
			function Actor:on_start()
				local key = {}
				local state = { count = 1, removed = 7 }
				state.self, state.owner, state[key] = state, self, key
				setmetatable(state, { marker = 3 })
				self.state, self.alias, self.key = state, state, key
				retained = state
			end
			function Actor:on_update()
				assert(self.state == retained and self.alias == retained)
				assert(retained.self == retained and retained.owner == self and retained[self.key] == self.key)
				assert(retained.count == 1 and retained.removed == 7 and retained.added == nil)
				assert(getmetatable(retained).marker == 3)
				self.entity:set_position(nene.vec3(retained.count, retained.removed, getmetatable(retained).marker))
			end
			return Actor
		)lua");
		const auto actor = test.Actor("Actor", "actor.lua");
		test.Tick();
		Check(test.Position(actor) == glm::vec3(1, 7, 3), "Nested state fixture did not initialize");

		test.assets.Write("broken.lua", "error('broken lazy module')");
		test.assets.Write("actor.lua", "local module = '" + test.assets.Module("broken") + R"lua('
			local Actor = nene.Behaviour:extend()
			function Actor:on_update()
				self.state.count, self.state.removed, self.state.added = 99, nil, true
				self.state.self, self.state.owner, self.state[self.key] = nil, nil, false
				getmetatable(self.state).marker = 99
				setmetatable(self.state, {})
				self.state = {}
				require(module)
			end
			return Actor
		)lua");
		test.Reload();
		Check(test.engine.FindFailedScript() != nullptr, "The nested-state reload failure was not reported");
		test.world.GetComponent<ECS::TransformComponent>(actor)->position = {};
		test.Tick();
		Check(test.Position(actor) == glm::vec3(1, 7, 3),
		      "Rollback must restore nested values, aliases, cycles, table keys, metatables and closure references");
	}

	void TestCombinedLazyReloadFailure()
	{
		ScriptTest test;
		test.assets.Write("runtime_module.lua", "return assert(_G.factor) * 10");
		test.assets.Write("actor.lua", ReloadActor(test.assets, 0));
		const auto actor = test.Actor("Low", "actor.lua");
		test.Tick();
		Check(test.Position(actor) == glm::vec3(20, 1, 0), "Actor did not load the original script and module");
		test.assets.Write("actor.lua", ReloadActor(test.assets, 5));
		test.assets.Write("runtime_module.lua", "error('broken lazy module')");
		test.Reload();
		test.Tick();
		Check(test.Position(actor) == glm::vec3(20, 2, 0) && test.engine.FindFailedScript() != nullptr,
		      "The actor did not restore its working script, self, and module");
		test.assets.Write("runtime_module.lua", "return assert(_G.factor) * 20");
		test.Reload();
		Check(test.Position(actor) == glm::vec3(45, 3, 0) && test.engine.FindFailedScript() == nullptr,
		      "The corrected module did not recover the changed behaviour in Play");
	}
}

int main()
{
	try
	{
		TestEnvironments();
		TestPausedFrameStepping();
		TestSceneReplacementLifecycle();
		TestEditorPlayTransitions();
		TestEditorScriptReload();
		TestEditorPlayWaitsForScriptReload();
		TestEditorSceneLoading();
		TestRuntimeLevelLoading();
		TestLuaLevelLoad();
		TestModules();
		TestUnicodeScriptPaths();
		TestInspectorScriptFieldEdit();
		TestInspectorScriptEditSwitchesTargets();
		TestInspectorScriptEditDiscardTransitions();
		TestScriptFieldsAndTagsSerialization();
		TestLazyModuleCallbackContext();
		TestLazyReloadInstructionLimit();
		TestReloadWithoutModulesKeepsLatestRevision();
		TestNestedStateRollback();
		TestCombinedLazyReloadFailure();
		TestInstructionLimits();
		std::cout << "Lua sandbox tests passed\n";
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << "Lua sandbox tests failed: " << error.what() << '\n';
		return 1;
	}
}
