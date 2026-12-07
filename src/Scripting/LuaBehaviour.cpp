#include "Scripting/LuaBehaviour.h"

#include "Core/NeneLogger.h"
#include "Core/Profiler.h"
#include "Scripting/Bindings/ScriptEntity.h"
#include "Scripting/LuaInstructionLimit.h"

#include <EASTL/algorithm.h>
#include <EASTL/optional.h>
#include <EASTL/vector.h>
#include <sol/sol.hpp>
#include <type_traits>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		constexpr int kBehaviourInstructionLimit = 100'000;

		sol::table CopyBindings(const sol::table& source)
		{
			if (!source.valid()) return {};
			auto copy = sol::state_view(source.lua_state()).create_table();
			for (const auto& [key, value] : source)
				copy.raw_set(key, value);
			return copy;
		}

		class LuaTableSnapshot final
		{
		  public:
			explicit LuaTableSnapshot(const sol::table& root)
			{
				eastl::unordered_set<const void*> visited;
				const auto capture = [&](const sol::table& table)
				{
					if (!visited.insert(table.pointer()).second) return;
					m_tables.push_back({table, CopyBindings(table), table[sol::metatable_key].get<sol::object>()});
				};
				capture(root);
				for (size_t index = 0; index < m_tables.size(); ++index)
				{
					const auto bindings = m_tables[index].bindings;
					const auto metatable = m_tables[index].metatable;
					for (const auto& [key, value] : bindings)
					{
						if (key.get_type() == sol::type::table) capture(key.as<sol::table>());
						if (value.get_type() == sol::type::table) capture(value.as<sol::table>());
					}
					if (metatable.get_type() == sol::type::table) capture(metatable.as<sol::table>());
				}
			}

			void Restore()
			{
				for (auto& table : m_tables) table.original.clear();
				for (auto& table : m_tables)
				{
					for (const auto& [key, value] : table.bindings) table.original.raw_set(key, value);
					table.original[sol::metatable_key] = table.metatable;
				}
			}

		  private:
			struct Table
			{
				sol::table original;
				sol::table bindings;
				sol::object metatable;
			};
			eastl::vector<Table> m_tables;
		};

		int LookupBehaviourField(lua_State* state)
		{
			lua_pushvalue(state, 2);
			lua_rawget(state, lua_upvalueindex(1));
			if (!lua_isnil(state, -1))
			{
				if (!sol::stack::get<const ScriptEntity&>(state, -1).IsValid()) lua_pushnil(state);
				return 1;
			}
			lua_pop(state, 1);

			// Delegate everything else to the class's original __index.
			lua_pushliteral(state, "__index");
			lua_rawget(state, lua_upvalueindex(2));
			if (lua_isfunction(state, -1))
			{
				lua_pushvalue(state, 1);
				lua_pushvalue(state, 2);
				lua_call(state, 2, 1);
			}
			else if (!lua_isnil(state, -1))
			{
				lua_pushvalue(state, 2);
				lua_gettable(state, -2);
			}
			return 1;
		}

		int InvokeBehaviourCallback(lua_State* state)
		{
			// This runs inside the protected call, so Lua code in __index is covered by the same budget
			lua_pushvalue(state, 2);
			lua_gettable(state, 1);
			if (lua_isnil(state, -1)) return 0;
			if (!lua_isfunction(state, -1))
				return luaL_error(state, "'%s' must be a function", lua_tostring(state, 2));

			lua_remove(state, 2);
			lua_insert(state, 1);
			lua_call(state, lua_gettop(state) - 1, 0);
			return 0;
		}
	}

	struct LuaBehaviour::Impl
	{
		struct PreviousBehaviour
		{
			LuaScriptInstance script;
			LuaTableSnapshot fields;
			sol::table entityFields;
			bool faulted;
		};

		ECS::World& world;
		sol::table instance;
		sol::table entityFields;
		sol::protected_function invokeCallback;
		std::string scriptPath;
		LuaScriptInstance script;
		eastl::optional<PreviousBehaviour> previous;
		ECS::Entity entity = ECS::NullEntity;
		bool started = false;
		bool destroyed = false;
		bool faulted = false;

		explicit Impl(ECS::World& world) : world(world) {}

		void SetClass(const sol::table& scriptClass, const ScriptFieldSchema& schema)
		{
			if (!eastl::any_of(schema.begin(), schema.end(), [](const auto& field)
			    { return eastl::holds_alternative<ScriptEntityReference>(field.defaultValue); }))
			{
				instance[sol::metatable_key] = scriptClass;
				return;
			}

			sol::state_view lua{instance.lua_state()};
			auto metatable = lua.create_table();
			for (const auto& [key, value] : scriptClass) metatable.raw_set(key, value);
			entityFields.push();
			scriptClass.push();
			lua_pushcclosure(lua.lua_state(), &LookupBehaviourField, 2);
			metatable.raw_set("__index", sol::stack::pop<sol::function>(lua.lua_state()));
			instance[sol::metatable_key] = metatable;
		}

		void ClearField(const std::string& name)
		{
			instance.raw_set(name, sol::lua_nil);
			if (entityFields.valid()) entityFields.raw_set(name, sol::lua_nil);
		}

		void SetField(const ScriptFieldDefinition& definition, const eastl::map<std::string, ScriptFieldValue>& fields)
		{
			const auto field = fields.find(definition.name);
			const ScriptFieldValue* value = &definition.defaultValue;
			if (field != fields.end())
			{
				if (IsValidScriptFieldValue(definition, field->second))
					value = &field->second;
				else
					NENE_LOG_WARN("Script '{}': invalid value for field '{}'; using its default", scriptPath,
					              definition.name);
			}
			if (const auto* reference = eastl::get_if<ScriptEntityReference>(value))
			{
				instance.raw_set(definition.name, sol::lua_nil);
				if (!entityFields.valid()) entityFields = sol::state_view(instance.lua_state()).create_table();
				entityFields.raw_set(definition.name, ScriptEntity(world, reference->target));
				return;
			}

			if (entityFields.valid()) entityFields.raw_set(definition.name, sol::lua_nil);
			eastl::visit([&](const auto& fieldValue)
			{
				if constexpr (!std::is_same_v<std::decay_t<decltype(fieldValue)>, ScriptEntityReference>)
					instance.raw_set(definition.name, fieldValue);
			}, *value);
		}

		[[nodiscard]] bool CanInvoke() const { return !destroyed && !faulted; }

		void RestorePrevious()
		{
			script.reloadStatus->rejectedBehaviours.insert(entity);
			previous->fields.Restore();
			entityFields = std::move(previous->entityFields);
			faulted = previous->faulted;
			script = std::move(previous->script);
			previous.reset();
		}

		template <typename... Args> bool Invoke(std::string_view methodName, Args&&... args)
		{
			const int budget = script.instructionLimit.value_or(kBehaviourInstructionLimit);
			auto& modules = *script.moduleLoads;
			modules.importing = false;
			modules.importFailed = false;
			const auto result = [&]
			{
				const LuaInstructionLimit instructionLimit(instance.lua_state(), budget);
				return invokeCallback(instance, methodName, std::forward<Args>(args)...);
			}();
			if (!result.valid())
			{
				const sol::error error = result;
				NENE_LOG_ERROR("Script '{}', entity {}: '{}' failed (instruction limit {}): {}", scriptPath,
				               entt::to_integral(entity), methodName, budget, error.what());
				if (previous && !destroyed && methodName != "on_destroy" && (modules.importing || modules.importFailed))
				{
					RestorePrevious();
					return false;
				}
				faulted = true;
				return false;
			}
			if (previous && eastl::all_of(previous->script.moduleLoads->completed.begin(),
			                              previous->script.moduleLoads->completed.end(),
			                              [&](const auto& name) { return modules.completed.contains(name); }))
			{
				script.reloadStatus->rejectedBehaviours.erase(entity);
				if (previous->script.previousModules.valid()) previous->script.previousModules.clear();
				previous.reset();
			}
			return true;
		}
	};

	LuaBehaviour::LuaBehaviour(ECS::World& world, ECS::Entity entity, LuaScriptInstance script, std::string_view scriptPath,
	                           const eastl::map<std::string, ScriptFieldValue>& fields)
	    : m_impl(eastl::make_unique<Impl>(world))
	{
		m_impl->scriptPath = scriptPath;
		m_impl->entity = entity;
		sol::state_view lua{script.scriptClass.lua_state()};
		m_impl->instance = lua.create_table();
		m_impl->invokeCallback = sol::make_reference<sol::protected_function>(lua.lua_state(), &InvokeBehaviourCallback);
		// Initialize engine-owned fields without invoking a script's __newindex.
		for (const auto& definition : script.fieldSchema)
			m_impl->SetField(definition, fields);

		m_impl->instance.raw_set("entity", ScriptEntity(world, entity));
		m_impl->SetClass(script.scriptClass, script.fieldSchema);
		m_impl->script = std::move(script);
	}

	LuaBehaviour::~LuaBehaviour() = default;

	bool LuaBehaviour::HasStarted() const
	{
		return m_impl->started;
	}

	void LuaBehaviour::Reload(LuaScriptInstance script, const eastl::map<std::string, ScriptFieldValue>& fields)
	{
		if (script.previousModules.valid())
		{
			if (m_impl->script.previousModules.valid())
				for (const auto& [name, entry] : m_impl->script.previousModules)
					script.previousModules.raw_set(name, entry);
			for (const auto& [name, entry] : m_impl->script.moduleCache)
				if (!script.moduleCache.raw_get<sol::object>(name).valid())
					script.previousModules.raw_set(name, entry);
		}
		if (!m_impl->previous)
		{
			m_impl->previous.emplace(Impl::PreviousBehaviour{
			    m_impl->script, LuaTableSnapshot(m_impl->instance), m_impl->entityFields, m_impl->faulted});
			m_impl->entityFields = CopyBindings(m_impl->entityFields);
		}
		else if (m_impl->script.previousModules.valid())
			m_impl->script.previousModules.clear();

		const auto& previousSchema = m_impl->script.fieldSchema;
		const auto& fieldSchema = script.fieldSchema;
		for (const auto& previous : previousSchema)
		{
			if (previous.name != "entity" &&
			    eastl::none_of(fieldSchema.begin(), fieldSchema.end(),
			                   [&](const auto& field) { return field.name == previous.name; }))
				m_impl->ClearField(previous.name);
		}
		for (const auto& definition : fieldSchema)
		{
			if (definition.name == "entity") continue;
			const auto previous = eastl::find_if(previousSchema.begin(), previousSchema.end(),
			                                     [&](const auto& field) { return field.name == definition.name; });
			if (previous == previousSchema.end() || previous->defaultValue != definition.defaultValue ||
			    previous->minimum != definition.minimum || previous->maximum != definition.maximum ||
			    previous->options != definition.options)
				m_impl->SetField(definition, fields);
		}
		m_impl->SetClass(script.scriptClass, fieldSchema);
		m_impl->script = std::move(script);
		m_impl->faulted = false;
	}

	void LuaBehaviour::OnStart()
	{
		if (m_impl->started || !m_impl->CanInvoke()) return;

		NENE_PROFILE_SCOPE("on_start");
		NENE_PROFILE_ZONE_TEXT(m_impl->scriptPath.data(), m_impl->scriptPath.size());
		m_impl->started = m_impl->Invoke("on_start");
	}

	void LuaBehaviour::OnUpdate(float deltaTime)
	{
		if (!m_impl->started || !m_impl->CanInvoke()) return;

		NENE_PROFILE_SCOPE("on_update");
		NENE_PROFILE_ZONE_TEXT(m_impl->scriptPath.data(), m_impl->scriptPath.size());
		m_impl->Invoke("on_update", deltaTime);
	}

	void LuaBehaviour::OnDestroy()
	{
		if (m_impl->destroyed) return;

		NENE_PROFILE_SCOPE("on_destroy");
		NENE_PROFILE_ZONE_TEXT(m_impl->scriptPath.data(), m_impl->scriptPath.size());
		// Destroy callback is allowed to run after an earlier callback faulted
		m_impl->Invoke("on_destroy");
		m_impl->destroyed = true;
	}

	void LuaBehaviour::OnCollision(const sol::object& other, const glm::vec3& normal)
	{
		if (!m_impl->started) OnStart();
		if (!m_impl->CanInvoke()) return;

		NENE_PROFILE_SCOPE("on_collision");
		NENE_PROFILE_ZONE_TEXT(m_impl->scriptPath.data(), m_impl->scriptPath.size());
		m_impl->Invoke("on_collision", other, normal);
	}

} // namespace NeneEngine
