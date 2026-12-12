#include "ECS/Systems/ScriptSystem.h"

#include "Core/PathResolver.h"
#include "Core/Profiler.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/Events/CollisionEvent.h"
#include "ECS/World.h"
#include "Scripting/Bindings/ScriptEntity.h"
#include "Scripting/LuaBehaviour.h"
#include "Scripting/ScriptEngine.h"

#include <EASTL/unordered_map.h>
#include <cstdint>
#include <optional>
#include <sol/sol.hpp>
#include <string>
#include <utility>

namespace NeneEngine::ECS
{
	struct ScriptSystem::Impl
	{
		struct RuntimeBehaviour
		{
			std::string scriptPath;
			std::uint64_t attemptedRevision;
			std::optional<int> attemptedLimit;
			lua_State* luaState = nullptr;
			eastl::unique_ptr<LuaBehaviour> behaviour;
		};

		struct FailedScript
		{
			std::string path;
			std::uint64_t revision;
			std::optional<int> instructionLimit;
		};

		ScriptEngine& scriptEngine;
		World& world;
		eastl::unordered_map<Entity, RuntimeBehaviour> behaviours;
		eastl::unordered_map<Entity, FailedScript> failedScripts;
		DelegateHandle collisionSubscription;
		std::uint64_t scriptCacheGeneration = 0;

		Impl(ScriptEngine& engine, World& ecsWorld) : scriptEngine(engine), world(ecsWorld)
		{
			collisionSubscription = world.GetEventBus().Subscribe<CollisionEvent>(
			    [this](const CollisionEvent& event) { OnCollision(event); });
		}

		~Impl()
		{
			world.GetEventBus().Unsubscribe(collisionSubscription);
			ClearBehaviours();
		}

		eastl::unique_ptr<LuaBehaviour> CreateBehaviour(Entity entity, const ScriptComponent& component,
		                                                LuaScriptInstance instance)
		{
			return eastl::make_unique<LuaBehaviour>(world, entity, std::move(instance), component.scriptPath,
			                                        component.fields);
		}

		void ReloadBehaviourIfChanged(Entity entity, const ScriptComponent& component, RuntimeBehaviour& runtime)
		{
			const auto scriptPath = PathFromUtf8(component.scriptPath);
			const auto revision = scriptEngine.GetScriptRevision(scriptPath);
			if (runtime.attemptedRevision == revision && runtime.attemptedLimit == component.instructionLimit) return;
			runtime.attemptedRevision = revision;
			runtime.attemptedLimit = component.instructionLimit;
			LuaScriptInstance instance;
			if (!scriptEngine.InstantiateScript(scriptPath, instance, component.instructionLimit, entity)) return;

			auto& behaviour = runtime.behaviour;
			if (behaviour->HasStarted())
				behaviour->Reload(std::move(instance), component.fields);
			else
			{
				auto replacement = CreateBehaviour(entity, component, std::move(instance));
				behaviour->OnDestroy();
				behaviour = std::move(replacement);
				behaviour->OnStart();
			}
		}

		void Update(float deltaTime)
		{
			NENE_PROFILE_SCOPE("ScriptSystem Update");
			const auto currentGeneration = scriptEngine.GetScriptCacheGeneration();
			const bool scriptsChanged = std::exchange(scriptCacheGeneration, currentGeneration) != currentGeneration;
			auto& registry = world.GetRegistry();
			auto view = registry.view<ScriptComponent>();
			for (const Entity entity : view)
			{
				const ScriptComponent& component = view.get<ScriptComponent>(entity);
				auto runtime = behaviours.find(entity);
				if (runtime != behaviours.end() && runtime->second.scriptPath != component.scriptPath)
				{
					DestroyBehaviour(entity);
					runtime = behaviours.end();
				}

				if (component.scriptPath.empty())
				{
					failedScripts.erase(entity);
					continue;
				}

				if (runtime == behaviours.end())
				{
					const auto failed = failedScripts.find(entity);
					const bool wasFailed = failed != failedScripts.end() && failed->second.path == component.scriptPath &&
					                       failed->second.instructionLimit == component.instructionLimit;
					if (wasFailed && !scriptsChanged) continue;

					const auto scriptPath = PathFromUtf8(component.scriptPath);
					if (wasFailed && failed->second.revision == scriptEngine.GetScriptRevision(scriptPath)) continue;
					LuaScriptInstance instance;
					if (!scriptEngine.InstantiateScript(scriptPath, instance, component.instructionLimit, entity))
					{
						failedScripts.insert_or_assign(
						    entity, FailedScript{component.scriptPath, scriptEngine.GetScriptRevision(scriptPath),
						                         component.instructionLimit});
						continue;
					}

					auto* luaState = instance.scriptClass.lua_state();
					RuntimeBehaviour newRuntime{component.scriptPath, scriptEngine.GetScriptRevision(scriptPath),
					                            component.instructionLimit, luaState,
					                            CreateBehaviour(entity, component, std::move(instance))};
					runtime = behaviours.emplace(entity, std::move(newRuntime)).first;
					failedScripts.erase(entity);
					runtime->second.behaviour->OnStart();
				}
				else if (scriptsChanged || runtime->second.attemptedLimit != component.instructionLimit)
					ReloadBehaviourIfChanged(entity, component, runtime->second);

				runtime->second.behaviour->OnUpdate(deltaTime);
			}

			for (auto runtime = behaviours.begin(); runtime != behaviours.end();)
			{
				const Entity entity = runtime->first;
				const auto* component = registry.try_get<ScriptComponent>(entity);
				if (registry.valid(entity) && component != nullptr &&
				    component->scriptPath == runtime->second.scriptPath)
				{
					++runtime;
					continue;
				}

				if (runtime->second.behaviour != nullptr) runtime->second.behaviour->OnDestroy();
				runtime = behaviours.erase(runtime);
			}

			for (auto failed = failedScripts.begin(); failed != failedScripts.end();)
			{
				const auto* component = registry.try_get<ScriptComponent>(failed->first);
				if (registry.valid(failed->first) && component != nullptr &&
				    component->scriptPath == failed->second.path)
					++failed;
				else
					failed = failedScripts.erase(failed);
			}
		}

		void OnCollision(const CollisionEvent& event)
		{
			if (event.entityA == event.entityB) return;

			auto first = behaviours.find(event.entityA);
			if (first != behaviours.end() && world.GetRegistry().valid(event.entityA))
			{
				sol::state_view lua{first->second.luaState};
				sol::object other = sol::make_object(lua, ScriptEntity(world, event.entityB));
				first->second.behaviour->OnCollision(other, event.normal);
			}

			auto second = behaviours.find(event.entityB);
			if (second != behaviours.end() && world.GetRegistry().valid(event.entityB))
			{
				sol::state_view lua{second->second.luaState};
				sol::object other = sol::make_object(lua, ScriptEntity(world, event.entityA));
				second->second.behaviour->OnCollision(other, -event.normal);
			}
		}

		void DestroyBehaviour(Entity entity)
		{
			const auto runtime = behaviours.find(entity);
			if (runtime == behaviours.end()) return;

			if (runtime->second.behaviour != nullptr) runtime->second.behaviour->OnDestroy();
			behaviours.erase(runtime);
			failedScripts.erase(entity);
		}

		void ClearBehaviours()
		{
			for (auto& entry : behaviours)
			{
				auto& runtime = entry.second;
				if (runtime.behaviour != nullptr) runtime.behaviour->OnDestroy();
			}
			behaviours.clear();
			failedScripts.clear();
		}
	};

	ScriptSystem::ScriptSystem(ScriptEngine& scriptEngine, World& world)
	    : m_impl(eastl::make_unique<Impl>(scriptEngine, world))
	{
	}

	ScriptSystem::~ScriptSystem() = default;

	void ScriptSystem::Update(World& world, float deltaTime)
	{
		(void)world;
		m_impl->Update(deltaTime);
	}

	void ScriptSystem::OnSceneReplacing(World& world)
	{
		(void)world;
		m_impl->ClearBehaviours();
	}

	void ScriptSystem::OnSceneRestored(World& world)
	{
		(void)world;
		m_impl->ClearBehaviours();
	}

	void ScriptSystem::OnPlayStopping(World& world)
	{
		(void)world;
		m_impl->ClearBehaviours();
	}

	void ScriptSystem::OnEntityDestroying(World& world, Entity entity)
	{
		(void)world;
		m_impl->DestroyBehaviour(entity);
	}

} // namespace NeneEngine::ECS
