#include "Scripting/ScriptEngine.h"

#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "Core/Profiler.h"
#include "Core/ResourceLoadQueue.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/World.h"
#include "Scripting/Bindings/BehaviourBindings.h"
#include "Scripting/Bindings/EntityBindings.h"
#include "Scripting/Bindings/InputBindings.h"
#include "Scripting/Bindings/LogBindings.h"
#include "Scripting/Bindings/ScriptEntity.h"
#include "Scripting/Bindings/VectorBindings.h"
#include "Scripting/Bindings/WorldBindings.h"
#include "Scripting/LuaBehaviour.h"
#include "Scripting/LuaInstructionLimit.h"
#include "Scripting/ScriptExecutionContext.h"
#include "Scripting/ScriptReloadJob.h"

#include <EASTL/algorithm.h>
#include <EASTL/optional.h>
#include <EASTL/sort.h>
#include <EASTL/unordered_map.h>
#include <EASTL/unordered_set.h>
#include <EASTL/vector.h>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <sol/sol.hpp>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		constexpr int kConsoleInstructionLimit = 100'000;
		constexpr int kScriptLoadInstructionLimit = 1'000'000;

#ifndef NDEBUG
		void StartLuaDebugger(sol::state& lua)
		{
			char enabled[2]{};
			std::size_t size = 0;
			if (getenv_s(&size, enabled, sizeof(enabled), "LOCAL_LUA_DEBUGGER_VSCODE") != 0 ||
			    std::string_view(enabled) != "1")
				return;

			lua.open_libraries(sol::lib::debug, sol::lib::io, sol::lib::os, sol::lib::coroutine);
			const auto result = lua.safe_script(R"lua(
				local path = assert(os.getenv("LOCAL_LUA_DEBUGGER_FILEPATH"), "Lua debugger path is missing")
				local debugger = assert(loadfile(path, "t"))()
				package.loaded["lldebugger"] = debugger
				debugger.start()
			)lua", sol::script_pass_on_error);
			if (!result.valid())
			{
				const sol::error error = result;
				NENE_LOG_WARN("Could not start the Lua debugger: {}", error.what());
			}
		}
#endif

		int TraceLuaError(lua_State* state)
		{
			const char* message = lua_tostring(state, 1);
			luaL_traceback(state, state, message != nullptr ? message : "Lua raised a non-string error", 1);
			return 1;
		}

		bool IsValidScriptPath(const std::filesystem::path& path)
		{
			return !path.empty() && !path.has_root_path() && *path.begin() != "..";
		}

		sol::object CopyScriptFields(sol::state_view lua, ECS::World* world, const ECS::ScriptComponent& script,
		                             const ScriptFieldSchema& schema)
		{
			auto fields = lua.create_table();
			for (const auto& field : schema)
			{
				const auto saved = script.fields.find(field.name);
				const auto& value = saved != script.fields.end() && IsValidScriptFieldValue(field, saved->second)
				                        ? saved->second
				                        : field.defaultValue;
				eastl::visit([&](const auto& fieldValue)
				{
					if constexpr (std::is_same_v<std::decay_t<decltype(fieldValue)>, ScriptEntityReference>)
					{
						if (world && world->GetRegistry().valid(fieldValue.target))
							fields.raw_set(field.name, ScriptEntity(*world, fieldValue.target));
					}
					else
						fields.raw_set(field.name, fieldValue);
				}, value);
			}
			return fields;
		}

		void MergeReloadOptions(ScriptReloadOptions& destination, ScriptReloadOptions source)
		{
			destination.forceAll |= source.forceAll;
			for (auto& path : source.targets)
			{
				if (eastl::find(destination.targets.begin(), destination.targets.end(), path) == destination.targets.end())
					destination.targets.push_back(std::move(path));
			}
		}

		eastl::optional<ScriptFieldValue> ReadFieldValue(const sol::object& value)
		{
			switch (value.get_type())
			{
			case sol::type::boolean:
				return value.as<bool>();
			case sol::type::string:
				return value.as<std::string>();
			case sol::type::number:
			{
				lua_State* luaState = value.lua_state();
				value.push();
				const bool isInteger = lua_isinteger(luaState, -1) != 0;
				lua_pop(luaState, 1);
				if (isInteger)
				{
					const auto number = value.as<lua_Integer>();
					if (std::in_range<int>(number)) return static_cast<int>(number);
					return eastl::nullopt;
				}

				const auto number = value.as<lua_Number>();
				if (std::isfinite(number) && std::abs(number) <= (std::numeric_limits<float>::max)())
					return static_cast<float>(number);
				return eastl::nullopt;
			}
			case sol::type::userdata:
				if (value.is<glm::vec3>()) return value.as<glm::vec3>();
				return eastl::nullopt;
			default:
				return eastl::nullopt;
			}
		}

		eastl::optional<ScriptFieldSchema> ReadFieldSchema(const sol::table& scriptClass, std::string_view fileName)
		{
			const auto fields = scriptClass.raw_get<sol::object>("fields");
			ScriptFieldSchema schema;
			if (fields != sol::nil && fields.get_type() != sol::type::table)
			{
				NENE_LOG_ERROR("Script '{}': fields must be a table", fileName);
				return eastl::nullopt;
			}

			if (fields != sol::nil)
			{
				for (const auto& [key, value] : fields.as<sol::table>())
				{
					if (key.get_type() != sol::type::string)
					{
						NENE_LOG_ERROR("Script '{}': field names must be strings", fileName);
						return eastl::nullopt;
					}

					auto name = key.as<std::string>();
					auto defaultValue = ReadFieldValue(value);
					if (!defaultValue || !IsValidScriptFieldValue({name, *defaultValue}, *defaultValue))
					{
						NENE_LOG_ERROR("Script '{}': invalid default value for field '{}'", fileName, name);
						return eastl::nullopt;
					}
					schema.push_back({std::move(name), std::move(*defaultValue)});
				}
			}

			const auto metadata = scriptClass.raw_get<sol::object>("field_metadata");
			if (metadata != sol::nil)
			{
				if (metadata.get_type() != sol::type::table)
				{
					NENE_LOG_ERROR("Script '{}': field_metadata must be a table", fileName);
					return eastl::nullopt;
				}
				for (const auto& [key, value] : metadata.as<sol::table>())
				{
					if (key.get_type() != sol::type::string || value.get_type() != sol::type::table)
					{
						NENE_LOG_ERROR("Script '{}': invalid field metadata entry", fileName);
						return eastl::nullopt;
					}
					const auto name = key.as<std::string>();
					const auto spec = value.as<sol::table>();
					const auto type = spec.raw_get<sol::object>("type");
					auto it = eastl::find_if(schema.begin(), schema.end(), [&](const auto& f) { return f.name == name; });
					if (type.get_type() == sol::type::string && type.as<std::string>() == "entity")
					{
						if (it != schema.end() || name == "entity" || spec.raw_get<sol::object>("min") != sol::nil ||
						    spec.raw_get<sol::object>("max") != sol::nil ||
						    spec.raw_get<sol::object>("options") != sol::nil)
						{
							NENE_LOG_ERROR("Script '{}': invalid entity field '{}'", fileName, name);
							return eastl::nullopt;
						}
						schema.push_back({name, ScriptEntityReference{}});
						continue;
					}
					if (it == schema.end())
					{
						NENE_LOG_ERROR("Script '{}': metadata refers to unknown field '{}'", fileName, name);
						return eastl::nullopt;
					}
					const char* expected[] = {"bool", "int", "float", "string", "vec3"};
					if (type.get_type() != sol::type::string ||
					    (type.as<std::string>() != expected[it->defaultValue.index()] &&
					     !(type.as<std::string>() == "enum" && eastl::holds_alternative<std::string>(it->defaultValue))))
					{
						NENE_LOG_ERROR("Script '{}': invalid type for field '{}'", fileName, name);
						return eastl::nullopt;
					}
					const auto min = spec.raw_get<sol::object>("min");
					const auto max = spec.raw_get<sol::object>("max");
					if (min != sol::nil || max != sol::nil)
					{
						if (min == sol::nil || max == sol::nil || min.get_type() != sol::type::number ||
						    max.get_type() != sol::type::number)
							return eastl::nullopt;
						if (eastl::holds_alternative<int>(it->defaultValue))
						{
							auto low = ReadFieldValue(min), high = ReadFieldValue(max);
							if (!low || !high || !eastl::holds_alternative<int>(*low) || !eastl::holds_alternative<int>(*high) ||
							    eastl::get<int>(*low) >= eastl::get<int>(*high)) return eastl::nullopt;
							it->minimum = *low;
							it->maximum = *high;
						}
						else if (eastl::holds_alternative<float>(it->defaultValue))
						{
							const double low = min.as<double>(), high = max.as<double>();
							if (!std::isfinite(low) || !std::isfinite(high) || low >= high ||
							    std::abs(low) > (std::numeric_limits<float>::max)() ||
							    std::abs(high) > (std::numeric_limits<float>::max)() ||
							    static_cast<float>(low) >= static_cast<float>(high)) return eastl::nullopt;
							it->minimum = static_cast<float>(low);
							it->maximum = static_cast<float>(high);
						}
						else return eastl::nullopt;
					}
					const auto options = spec.raw_get<sol::object>("options");
					if (type.as<std::string>() == "enum")
					{
						if (options.get_type() != sol::type::table) return eastl::nullopt;
						const auto list = options.as<sol::table>();
						const auto count = list.size();
						if (count == 0) return eastl::nullopt;
						for (size_t i = 1; i <= count; ++i)
						{
							const auto option = list.raw_get<sol::object>(i);
							if (option.get_type() != sol::type::string) return eastl::nullopt;
							auto text = option.as<std::string>();
							if (eastl::find(it->options.begin(), it->options.end(), text) != it->options.end()) return eastl::nullopt;
							it->options.push_back(std::move(text));
						}
						size_t actual = 0;
						for (const auto& entry : list) { (void)entry; ++actual; }
						if (actual != count) return eastl::nullopt;
					}
					else if (options != sol::nil) return eastl::nullopt;
					if (!IsValidScriptFieldValue(*it, it->defaultValue)) return eastl::nullopt;
				}
			}

			eastl::sort(schema.begin(), schema.end(), [](const auto& left, const auto& right) { return left.name < right.name; });
			return schema;
		}
	}

	struct ScriptEngine::Impl : eastl::enable_shared_from_this<Impl>
	{
		using ModuleChunks = eastl::unordered_map<std::string, eastl::shared_ptr<const PreparedScriptChunk>>;
		struct ModuleDependencies
		{
			ModuleChunks chunks;
			ModuleChunks workingChunks;
			ModuleChunks previousChunks;
			eastl::shared_ptr<LuaReloadStatus> reloadStatus = eastl::make_shared<LuaReloadStatus>();
		};

		struct ScriptAsset
		{
			PreparedScriptChunk chunk;
			ScriptFieldSchema fieldSchema;
			std::uint64_t revision;
			eastl::shared_ptr<ModuleDependencies> modules;
		};

		struct TrackedScript
		{
			eastl::optional<ScriptAsset> loaded;
			ScriptWriteTime lastAttemptedWriteTime;
			bool loadFailed = false;
			eastl::vector<std::string> failedModules;
			int validationInstructionLimit = kScriptLoadInstructionLimit;
		};

		struct ActiveReload
		{
			ModuleChunks prepared;
			eastl::vector<std::string> missingModules;
		};

		explicit Impl(ResourceLoadQueue& loads) : resourceLoads(loads) {}

		ResourceLoadQueue& resourceLoads;
		ScriptExecutionContext execution;
		// Destroy Lua function references before the interpreter.
		sol::state lua;
		sol::protected_function populateEnvironment;
		sol::protected_function executeConsoleCommand;
		sol::protected_function requireConsoleModule;
		eastl::weak_ptr<const ECS::WorldLifetime> worldLifetime;
		std::filesystem::path scriptsRoot;
		std::string moduleSearchPath;
		eastl::unordered_map<std::filesystem::path, TrackedScript, std::hash<std::filesystem::path>> scripts;
		eastl::unordered_map<std::string, TrackedScriptModule> modules;
		ModuleChunks moduleChunks;
		eastl::unordered_set<std::string> consoleModules;
		eastl::optional<ScriptReloadOptions> queuedReload;
		ActiveReload* activeReload = nullptr;
		std::uint64_t scriptCacheGeneration = 0;
		std::uint64_t sourceGeneration = 0;
		unsigned int moduleDiscoveryPasses = 0;
		bool reloadInFlight = false;
		eastl::optional<LuaScriptInstance> EvaluateScript(const PreparedScriptChunk& prepared,
		                                                 const eastl::shared_ptr<ModuleDependencies>& dependencies,
		                                                 int budget, ECS::Entity entity = ECS::NullEntity);
		void ApplyScript(const std::filesystem::path& path, TrackedScript& script, PreparedScriptChunk chunk,
		                 ScriptFieldSchema schema, eastl::shared_ptr<ModuleDependencies> dependencies, bool isReload);
		void RecordFailedScript(TrackedScript& script, const ModuleDependencies& dependencies);
		const ScriptAsset* EnsureScriptLoaded(const std::filesystem::path& path, int budget,
		                                      ECS::Entity entity = ECS::NullEntity);
		void RequestReload(ScriptReloadOptions options);
		void StartReload(ScriptReloadOptions options);
		void FinishReload(ScriptReloadOptions options, ScriptReloadResult result, std::uint64_t generation);
		void ApplyReload(ScriptReloadResult& result, ScriptReloadOptions options);
		void FailReload(const std::string& error);
		std::tuple<sol::object, std::string> LoadModule(const std::string& name, const sol::environment& environment,
		                                               ModuleDependencies& dependencies, bool useWorking);
		void ReloadConsoleModules(const ModuleChunks& prepared);
	};

	ScriptEngine::ScriptEngine() = default;
	ScriptEngine::~ScriptEngine() = default;

	void ScriptEngine::Initialize(const IInputHandler& input, ECS::World& world, PrefabLibrary& prefabs,
	                              ResourceLoadQueue& loads, eastl::function<bool(std::string_view)> requestLevelLoad)
	{
		if (m_impl) return;

		auto impl = eastl::make_shared<Impl>(loads);
		impl->worldLifetime = world.GetLifetime();
		const std::filesystem::path relativeRoot{"assets/scripts"};
		impl->scriptsRoot = ResolveFromExecutionRoots(relativeRoot, true);
		if (impl->scriptsRoot.empty()) impl->scriptsRoot = GetExecutableDirectory() / relativeRoot;

		auto& lua = impl->lua;
		lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table, sol::lib::package);
		sol::protected_function::set_default_handler(sol::object(lua.lua_state(), sol::in_place, &TraceLuaError));
		sol::table package = lua["package"];
		const auto modulesRoot = impl->scriptsRoot / "modules";
		impl->moduleSearchPath = GenericPathToUtf8(impl->scriptsRoot / "?.lua") + ";" +
		                         GenericPathToUtf8(impl->scriptsRoot / "?" / "init.lua") + ";" +
		                         GenericPathToUtf8(modulesRoot / "?.lua") + ";" +
		                         GenericPathToUtf8(modulesRoot / "?" / "init.lua");
		package["path"] = impl->moduleSearchPath;
		// Keep require available for Lua modules and exclude native library loading
		package["loadlib"] = sol::nil;
		package["cpath"] = "";
		sol::table searchers = package["searchers"];
		searchers[3] = sol::nil;
		searchers[4] = sol::nil;
		impl->requireConsoleModule = lua.globals().raw_get<sol::protected_function>("require");
		const auto trackConsoleModules = lua.safe_script(R"lua(
			local search = package.searchers[2]
			return function(recordModule)
				package.searchers[2] = function(name)
					local loader, path = search(name)
					if type(loader) == "function" then recordModule(name, path) end
					return loader, path
				end
			end
		)lua").get<sol::protected_function>();
		const auto tracked = trackConsoleModules([engine = impl.get()](const std::string& name, const std::string& path)
		{
			engine->consoleModules.insert(name);
			if (engine->modules.try_emplace(name, TrackedScriptModule{path, ReadScriptWriteTime(path)}).second)
				++engine->sourceGeneration;
		});
		if (!tracked.valid()) throw tracked.get<sol::error>();

		auto nene = lua.create_named_table("nene");
		BindVectorApi(nene);
		BindBehaviourApi(nene);
		BindInputApi(nene, input);
		BindLogApi(nene);
		BindEntityApi(nene, impl->execution);
		BindWorldApi(nene, world, prefabs, impl->execution, std::move(requestLevelLoad));
		auto worldApi = nene.get<sol::table>("world");
		worldApi.set_function("get_script_fields", sol::protect([this](sol::this_state state, const ScriptEntity& entity)
		                          {
		                          sol::state_view lua(state);
		                          if (!entity.IsValid()) return sol::make_object(lua, sol::nil);
		                          auto& world = entity.GetWorld();
		                          const auto* script = world.GetComponent<ECS::ScriptComponent>(entity.GetId());
		                          const auto* schema = script ? GetFieldSchema(PathFromUtf8(script->scriptPath)) : nullptr;
		                          if (!schema) return sol::make_object(lua, sol::nil);
		                          return CopyScriptFields(lua, &world, *script, *schema);
		                          }));

		const auto populateEnvironment = lua.safe_script(R"lua(
			local function copy(source)
				local result = {}
				for key, value in next, source do result[key] = value end
				return result
			end

			local base = {
				assert = assert, error = error, getmetatable = function(value)
					-- Primitive values and engine userdata can have shared metatables.
					if type(value) == "table" then return getmetatable(value) end
				end,
				ipairs = ipairs, next = next, pairs = pairs, pcall = pcall, print = print,
				rawequal = rawequal, rawget = rawget, rawlen = rawlen, rawset = rawset,
				select = select, setmetatable = setmetatable, tonumber = tonumber,
				tostring = tostring, type = type, xpcall = xpcall, _VERSION = _VERSION,
			}
			local libraries = { math = copy(math), string = copy(string), table = copy(table) }
			local api = {
				Behaviour = copy(nene.Behaviour),
				input = copy(nene.input),
				log = copy(nene.log),
				world = copy(nene.world),
				Entity = {},
			}
			for _, name in ipairs({
				"is_valid", "name", "get_position", "set_position", "get_rotation",
				"set_rotation", "get_velocity", "set_velocity", "is_grounded",
			}) do
				api.Entity[name] = nene.Entity[name]
			end
			local vector = nene.vec3
			return function(environment, loadModule, recordLoaded, canUsePrevious, reportFallback, beginImport, endImport)
				for name, value in next, base do environment[name] = value end
				for name, library in next, libraries do environment[name] = copy(library) end
				environment._G = environment
				local bindings = {}
				for name, namespace in next, api do bindings[name] = copy(namespace) end
				bindings.Behaviour.__index = bindings.Behaviour
				bindings.vec3 = function(...) return vector(...) end
				environment.nene = bindings
				local loaded, loading, previous = {}, {}, {}
				local requestLevelLoad = bindings.world.load_level
				bindings.world.load_level = function(path)
					if next(loading) then error("nene.world.load_level cannot change the world during script loading", 2) end
					return requestLevelLoad(path)
				end
				local pending, usePrevious, runtime = nil, false, false

				local function changesSince(before)
					local changes = {}
					for key, value in next, environment do
						if not rawequal(value, before[key]) then changes[key] = { value } end
					end
					for key in next, before do
						if rawget(environment, key) == nil then changes[key] = {} end
					end
					return changes
				end

				local function load(name, rollbackGlobals)
					if pending[name] and pending[name].exports then return pending[name].exports end
					if not usePrevious and loaded[name] and loaded[name].exports then return loaded[name].exports end
					if loading[name] then error("Circular Lua module dependency: " .. name, 2) end
					local loader, detail = loadModule(name, environment, usePrevious)
					if not loader then error(detail, 2) end
					local before = copy(environment)
					loading[name] = true
					local ok, result = pcall(loader, name, detail)
					loading[name] = nil
					if not ok then
						if rollbackGlobals then
							for key in next, changesSince(before) do rawset(environment, key, before[key]) end
						end
						error(result, 2)
					end
					if result == nil then result = true end
					pending[name] = { exports = result, globals = changesSince(before) }
					return result, detail
				end

				local function requireModule(name)
					if type(name) ~= "string" or name == "" then
						error("Expected a game Lua module name", 2)
					end
					if pending then return load(name) end
					if loaded[name] and loaded[name].exports then
						if runtime then endImport(name, true) end
						return loaded[name].exports
					end

					-- Publish the cache entries only after the entire import succeeds.
					if runtime then beginImport() end
					pending = {}
					local ok, result, detail = pcall(load, name, true)
					local originalError = result
					if not ok and runtime and canUsePrevious(name) then
						pending = {}
						usePrevious = true
						local cached = previous[name]
						if cached and cached.exports then
							for key, value in next, cached.globals do rawset(environment, key, value[1]) end
							ok, result, detail = true, cached.exports, nil
							pending[name] = cached
						else
							ok, result, detail = pcall(load, name, true)
						end
						if ok then reportFallback(name, originalError) end
					end
					local completed, restored = pending, usePrevious
					pending, usePrevious = nil, false
					if not ok then
						if runtime then endImport(name, false) end
						error(originalError, 2)
					end
					for module, entry in next, completed do
						loaded[module] = entry
						previous[module] = nil
						if not restored then recordLoaded(module) end
					end
					if runtime then endImport(name, true) end
					return result, detail
				end
				environment.require = requireModule
				return function() runtime = true end, loaded, previous
			end
		)lua");
		impl->populateEnvironment = populateEnvironment.get<sol::protected_function>();

		const auto consoleCommand = lua.safe_script(R"lua(
			local environment = setmetatable({}, { __index = _G })

			local function format_values(...)
				local values = table.pack(...)
				for index = 1, values.n do
					values[index] = tostring(values[index])
				end
				return table.concat(values, "\t", 1, values.n)
			end

			environment.print = function(...)
				nene.log.info(format_values(...))
			end

			return function(command, selected_fields)
				rawset(environment, "selected_fields", selected_fields)
				local chunk = load("return " .. command, "=Console", "t", environment)
				if not chunk then
					local message
					chunk, message = load(command, "=Console", "t", environment)
					if not chunk then error(message, 0) end
				end

				local values = table.pack(chunk())
				if values.n > 0 then
					return format_values(table.unpack(values, 1, values.n))
				end
			end
		)lua");
		impl->executeConsoleCommand = consoleCommand.get<sol::protected_function>();

#ifndef NDEBUG
		StartLuaDebugger(lua);
#endif

		m_impl = std::move(impl);
		NENE_LOG_INFO("Script engine initialized");
	}

	void ScriptEngine::Shutdown()
	{
		if (!m_impl) return;
		if (const auto lifetime = m_impl->worldLifetime.lock(); lifetime && lifetime->world)
			lifetime->world->NotifyPlayStopping();
		m_impl.reset();
		NENE_LOG_INFO("Script engine shut down");
	}

	void ScriptEngine::ExecuteConsoleCommand(std::string_view command, const ECS::ScriptComponent* selectedScript)
	{
		if (command.find_first_not_of(" \t\r\n") == std::string_view::npos) return;
		if (!m_impl)
		{
			NENE_LOG_ERROR("Cannot execute Lua command: script engine is not initialized");
			return;
		}

		NENE_PROFILE_SCOPE("Lua Console Command");
		auto& lua = m_impl->lua;
		sol::object selectedFields = sol::make_object(lua, sol::nil);
		const auto* schema = selectedScript ? GetFieldSchema(PathFromUtf8(selectedScript->scriptPath)) : nullptr;
		if (schema != nullptr)
		{
			const auto lifetime = m_impl->worldLifetime.lock();
			selectedFields = CopyScriptFields(lua, lifetime ? lifetime->world : nullptr, *selectedScript, *schema);
		}

		NENE_LOG_INFO("> {}", command);
		const LuaInstructionLimit instructionLimit(lua.lua_state(), kConsoleInstructionLimit);
		const auto result = m_impl->executeConsoleCommand(command, selectedFields);
		if (!result.valid())
		{
			const sol::error error = result;
			NENE_LOG_ERROR("{}", error.what());
			return;
		}
		if (result.return_count() > 0) NENE_LOG_INFO("{}", result.get<std::string>());
	}

	bool ScriptEngine::InstantiateScript(const std::filesystem::path& path, LuaScriptInstance& instance,
	                                     std::optional<int> instructionLimit, ECS::Entity entity)
	{
		if (!m_impl)
		{
			NENE_LOG_ERROR("Cannot load script '{}': script engine is not initialized", GenericPathToUtf8(path));
			return false;
		}
		const int budget = instructionLimit.value_or(kScriptLoadInstructionLimit);
		if (budget <= 0)
		{
			NENE_LOG_ERROR("Script '{}', entity {}: initialization requires a positive instruction limit",
			               GenericPathToUtf8(path), entt::to_integral(entity));
			return false;
		}
		const auto* loaded = m_impl->EnsureScriptLoaded(path, budget, entity);
		if (!loaded) return false;
		auto evaluated = m_impl->EvaluateScript(loaded->chunk, loaded->modules, budget, entity);
		if (!evaluated) return false;
		evaluated->instructionLimit = instructionLimit;
		instance = std::move(*evaluated);
		return true;
	}

	const ScriptFieldSchema* ScriptEngine::LoadFieldSchema(const std::filesystem::path& path,
	                                                      std::optional<int> instructionLimit)
	{
		const auto* loaded =
		    m_impl ? m_impl->EnsureScriptLoaded(path, instructionLimit.value_or(kScriptLoadInstructionLimit)) : nullptr;
		return loaded ? &loaded->fieldSchema : nullptr;
	}

	void ScriptEngine::ReloadScript(const std::filesystem::path& path)
	{
		if (!m_impl) return;
		auto key = path.lexically_normal();
		if (!IsValidScriptPath(key)) return;
		if (m_impl->scripts.try_emplace(key).second) ++m_impl->sourceGeneration;
		m_impl->RequestReload({false, {std::move(key)}});
	}

	void ScriptEngine::ReloadAll()
	{
		if (!m_impl) return;
		NENE_LOG_INFO("Reloading tracked Lua scripts");
		m_impl->RequestReload({true, {}});
	}

	void ScriptEngine::ReloadChangedScripts()
	{
		if (m_impl) m_impl->RequestReload({});
	}

	void ScriptEngine::PollScriptChanges()
	{
		if (!IsReloadPending()) ReloadChangedScripts();
	}

	bool ScriptEngine::IsReloadPending() const
	{
		return m_impl && m_impl->reloadInFlight;
	}

	const std::filesystem::path* ScriptEngine::FindFailedScript() const
	{
		if (!m_impl) return nullptr;

		const std::filesystem::path* failedPath = nullptr;
		for (const auto& [path, script] : m_impl->scripts)
		{
			const auto* status = script.loaded ? script.loaded->modules->reloadStatus.get() : nullptr;
			const bool failed = script.loadFailed ||
			                    (status && (status->usedModuleFallback || !status->rejectedBehaviours.empty()));
			if (failed && (failedPath == nullptr || path < *failedPath)) failedPath = &path;
		}
		return failedPath;
	}

	std::uint64_t ScriptEngine::GetScriptRevision(const std::filesystem::path& path) const
	{
		if (!m_impl) return 0;
		const auto it = m_impl->scripts.find(path.lexically_normal());
		return it != m_impl->scripts.end() && it->second.loaded ? it->second.loaded->revision : 0;
	}

	std::uint64_t ScriptEngine::GetScriptCacheGeneration() const
	{
		return m_impl ? m_impl->scriptCacheGeneration : 0;
	}

	const ScriptFieldSchema* ScriptEngine::GetFieldSchema(const std::filesystem::path& path) const
	{
		if (!m_impl) return nullptr;
		const auto it = m_impl->scripts.find(path.lexically_normal());
		if (it == m_impl->scripts.end() || !it->second.loaded) return nullptr;
		return &it->second.loaded->fieldSchema;
	}

	const ScriptEngine::Impl::ScriptAsset* ScriptEngine::Impl::EnsureScriptLoaded(
	    const std::filesystem::path& path, int budget, ECS::Entity entity)
	{
		const auto scriptPath = path.lexically_normal();
		auto [it, inserted] = scripts.try_emplace(scriptPath);
		auto& script = it->second;
		const bool allowRetry = budget > script.validationInstructionLimit && script.loadFailed;
		script.validationInstructionLimit = (eastl::max)(script.validationInstructionLimit, budget);
		if (inserted || (allowRetry && !script.loaded))
		{
			if (IsValidScriptPath(scriptPath))
			{
				++sourceGeneration;
				auto chunk = PrepareScriptChunk(scriptsRoot / scriptPath);
				script.lastAttemptedWriteTime = chunk.writeTime;
				auto dependencies = eastl::make_shared<ModuleDependencies>();
				auto evaluated = EvaluateScript(chunk, dependencies, script.validationInstructionLimit, entity);
				if (evaluated)
					ApplyScript(scriptPath, script, std::move(chunk), std::move(evaluated->fieldSchema),
					            std::move(dependencies), false);
				else
					RecordFailedScript(script, *dependencies);
			}
			else
				NENE_LOG_ERROR("Invalid script path '{}': expected a path relative to assets/scripts", GenericPathToUtf8(path));
		}
		else if (allowRetry)
			RequestReload({false, {scriptPath}});
		return script.loaded ? &*script.loaded : nullptr;
	}

	std::tuple<sol::object, std::string> ScriptEngine::Impl::LoadModule(
	    const std::string& name, const sol::environment& environment, ModuleDependencies& dependencies, bool useWorking)
	{
		const auto nil = sol::make_object(lua, sol::lua_nil);
		if (name.empty() || name.front() == '.' || name.back() == '.' || name.find("..") != std::string::npos ||
		    name.find_first_of("/\\:") != std::string::npos || name.find('\0') != std::string::npos)
			return {nil, "Invalid Lua module name: " + name};

		auto& chunks = useWorking ? dependencies.previousChunks : dependencies.chunks;
		auto dependency = chunks.find(name);
		if (dependency == chunks.end())
		{
			if (useWorking) return {nil, "No previous version of Lua module '" + name + "'"};
			eastl::shared_ptr<const PreparedScriptChunk> chunk;
			if (activeReload)
			{
				const auto candidate = activeReload->prepared.find(name);
				if (candidate != activeReload->prepared.end()) chunk = candidate->second;
			}
			if (!chunk)
			{
				const auto cached = moduleChunks.find(name);
				if (cached != moduleChunks.end()) chunk = cached->second;
			}
			if (!chunk)
			{
				if (activeReload)
				{
					activeReload->missingModules.push_back(name);
					return {nil, "Lua module '" + name + "' is waiting for reload preparation"};
				}

				const auto path = FindScriptModulePath(moduleSearchPath, name);
				auto prepared = path.empty()
				                    ? PreparedScriptChunk{path, {}, {}, "Lua module '" + name + "' could not be found"}
				                    : PrepareScriptChunk(path);
				modules.insert_or_assign(name, TrackedScriptModule{prepared.path, prepared.writeTime});
				chunk = eastl::make_shared<PreparedScriptChunk>(std::move(prepared));
				moduleChunks.insert_or_assign(name, chunk);
			}
			dependency = chunks.emplace(name, std::move(chunk)).first;
			if (!activeReload) ++sourceGeneration;
		}

		const auto& chunk = *dependency->second;
		if (!chunk.error.empty()) return {nil, chunk.error};
		const auto fileName = GenericPathToUtf8(chunk.path);
		const auto loader = lua.load_buffer(chunk.bytecode.data(), chunk.bytecode.size(), "@" + fileName,
		                                    sol::load_mode::binary);
		if (!loader.valid())
		{
			const sol::error error = loader;
			return {nil, error.what()};
		}
		auto function = loader.get<sol::protected_function>();
		sol::set_environment(environment, function);
		return {sol::make_object(lua, function), fileName};
	}

	void ScriptEngine::Impl::RequestReload(ScriptReloadOptions options)
	{
		NENE_PROFILE_SCOPE("Lua Reload Request");
		if (!reloadInFlight)
		{
			StartReload(std::move(options));
			return;
		}

		if (!queuedReload) queuedReload.emplace();
		MergeReloadOptions(*queuedReload, std::move(options));
	}

	void ScriptEngine::Impl::StartReload(ScriptReloadOptions options)
	{
		if (scripts.empty() && modules.empty()) return;

		ScriptReloadRequest request;
		request.scriptsRoot = scriptsRoot;
		request.moduleSearchPath = moduleSearchPath;
		request.options = std::move(options);
		request.modules = modules;
		request.scripts.reserve(scripts.size());
		for (const auto& [path, script] : scripts)
		{
			if (!IsValidScriptPath(path)) continue;
			auto dependencies = script.failedModules;
			if (script.loaded)
				for (const auto& [name, chunk] : script.loaded->modules->chunks)
					dependencies.push_back(name);
			request.scripts.push_back({path, script.lastAttemptedWriteTime, std::move(dependencies)});
		}
		if (request.scripts.empty() && request.modules.empty()) return;

		const auto weak = weak_from_this();
		const auto generation = sourceGeneration;
		reloadInFlight = resourceLoads.Request(
		    "Lua Script Reload",
		    [weak, generation, request = std::move(request)]() mutable
		    {
			    auto result = PrepareScriptReload(request);
			    return [weak, generation, options = std::move(request.options), result = std::move(result)]() mutable
			    {
				    if (const auto engine = weak.lock())
					    engine->FinishReload(std::move(options), std::move(result), generation);
			    };
		    },
		    [weak](const std::string& error)
		    {
			    if (const auto engine = weak.lock()) engine->FailReload(error);
		    });
		if (!reloadInFlight) NENE_LOG_WARN("Lua reload queue is stopping");
	}

	void ScriptEngine::Impl::FinishReload(ScriptReloadOptions options, ScriptReloadResult result,
	                                      std::uint64_t generation)
	{
		reloadInFlight = false;
		auto newer = std::exchange(queuedReload, eastl::nullopt);
		if (newer) MergeReloadOptions(options, std::move(*newer));
		if (newer || generation != sourceGeneration || result.sourcesChangedDuringRead)
		{
			StartReload(std::move(options));
			return;
		}
		if (!result.scripts.empty() || !result.modules.empty()) ApplyReload(result, std::move(options));
	}

	void ScriptEngine::Impl::FailReload(const std::string& error)
	{
		reloadInFlight = false;
		moduleDiscoveryPasses = 0;
		NENE_LOG_ERROR("Lua reload job failed: {}", error);
		if (auto newer = std::exchange(queuedReload, eastl::nullopt)) StartReload(std::move(*newer));
	}

	void ScriptEngine::Impl::ApplyReload(ScriptReloadResult& result, ScriptReloadOptions options)
	{
		NENE_PROFILE_SCOPE("Lua Reload Apply");
		ActiveReload loading;
		for (auto& [name, chunk] : result.modules)
			loading.prepared.emplace(name, eastl::make_shared<PreparedScriptChunk>(std::move(chunk)));

		struct ReloadScope
		{
			ActiveReload*& active;
			~ReloadScope() { active = nullptr; }
		} scope{activeReload};
		activeReload = &loading;

		struct StagedScript
		{
			const std::filesystem::path& path;
			PreparedScriptChunk& chunk;
			eastl::shared_ptr<ModuleDependencies> dependencies;
			eastl::optional<LuaScriptInstance> evaluated;
		};
		eastl::vector<StagedScript> staged;
		staged.reserve(result.scripts.size());
		for (auto& [path, chunk] : result.scripts)
		{
			const auto& script = scripts.at(path);
			auto dependencies = eastl::make_shared<ModuleDependencies>();
			if (script.loaded && script.loaded->chunk.bytecode == chunk.bytecode)
			{
				const auto& previous = *script.loaded->modules;
				dependencies->previousChunks = previous.workingChunks;
				dependencies->workingChunks = previous.workingChunks;
				for (const auto& [name, oldChunk] : previous.chunks)
				{
					const auto prepared = loading.prepared.find(name);
					const auto cached = moduleChunks.find(name);
					const auto& newest = prepared != loading.prepared.end() ? prepared->second
					                     : cached != moduleChunks.end()   ? cached->second
					                                                       : oldChunk;
					dependencies->chunks.emplace(name, newest);
				}
			}
			auto evaluated = EvaluateScript(chunk, dependencies, script.validationInstructionLimit);
			staged.push_back({path, chunk, std::move(dependencies), std::move(evaluated)});
		}

		const bool discoveredModules = !loading.missingModules.empty();
		if (discoveredModules)
		{
			for (const auto& name : loading.missingModules)
				modules[name].needsPreparation = true;
			constexpr unsigned int kMaxModuleDiscoveryPasses = 16;
			if (++moduleDiscoveryPasses <= kMaxModuleDiscoveryPasses)
			{
				StartReload(std::move(options));
				return;
			}
			NENE_LOG_ERROR("Lua reload could not prepare all required modules");
		}

		moduleDiscoveryPasses = 0;
		ReloadConsoleModules(loading.prepared);
		for (auto& [name, chunk] : loading.prepared)
		{
			modules.insert_or_assign(name, TrackedScriptModule{chunk->path, chunk->writeTime});
			moduleChunks.insert_or_assign(name, std::move(chunk));
		}
		for (auto& entry : staged)
		{
			auto& script = scripts.at(entry.path);
			script.lastAttemptedWriteTime = entry.chunk.writeTime;
			if (entry.evaluated)
				ApplyScript(entry.path, script, std::move(entry.chunk), std::move(entry.evaluated->fieldSchema),
				            std::move(entry.dependencies), true);
			else
			{
				RecordFailedScript(script, *entry.dependencies);
				if (discoveredModules)
					script.failedModules.insert(script.failedModules.end(), loading.missingModules.begin(),
					                            loading.missingModules.end());
				if (script.loaded)
					NENE_LOG_WARN("Keeping the last working version of Lua script '{}'", GenericPathToUtf8(entry.path));
			}
		}
	}

	void ScriptEngine::Impl::ReloadConsoleModules(const ModuleChunks& prepared)
	{
		if (eastl::none_of(consoleModules.begin(), consoleModules.end(),
		                   [&](const auto& name) { return prepared.contains(name); }))
			return;

		auto cache = lua.registry().raw_get<sol::table>(LUA_LOADED_TABLE);
		eastl::unordered_map<std::string, sol::object> previous;
		for (const auto& name : consoleModules)
		{
			auto value = cache.raw_get<sol::object>(name);
			if (value.valid() && (value.get_type() != sol::type::boolean || value.as<bool>()))
				previous.emplace(name, std::move(value));
			cache.raw_set(name, sol::nil);
		}
		const ScriptExecutionContext::LoadScope loading(execution);
		for (const auto& [name, value] : previous)
		{
			const LuaInstructionLimit instructionLimit(lua.lua_state(), kScriptLoadInstructionLimit);
			const auto loaded = requireConsoleModule(name);
			if (loaded.valid()) continue;

			const sol::error error = loaded;
			for (const auto& module : consoleModules)
				cache.raw_set(module, sol::nil);
			for (const auto& [module, workingValue] : previous)
				cache.raw_set(module, workingValue);
			NENE_LOG_ERROR("Failed to reload Lua console module '{}': {}", name, error.what());
			return;
		}
	}

	void ScriptEngine::Impl::ApplyScript(const std::filesystem::path& path, TrackedScript& script,
	                                     PreparedScriptChunk chunk, ScriptFieldSchema schema,
	                                     eastl::shared_ptr<ModuleDependencies> dependencies, bool isReload)
	{
		const auto revision = script.loaded ? script.loaded->revision + 1 : 1;
		script.loaded = ScriptAsset{std::move(chunk), std::move(schema), revision, std::move(dependencies)};
		script.loadFailed = false;
		script.failedModules.clear();
		++scriptCacheGeneration;
		if (isReload) NENE_LOG_INFO("Reloaded Lua script '{}'", GenericPathToUtf8(path));
	}

	void ScriptEngine::Impl::RecordFailedScript(TrackedScript& script, const ModuleDependencies& dependencies)
	{
		script.loadFailed = true;
		script.failedModules.clear();
		for (const auto& [name, chunk] : dependencies.chunks)
			script.failedModules.push_back(name);
	}

	eastl::optional<LuaScriptInstance> ScriptEngine::Impl::EvaluateScript(
	    const PreparedScriptChunk& prepared, const eastl::shared_ptr<ModuleDependencies>& dependencies,
	    int budget, ECS::Entity entity)
	{
		NENE_PROFILE_SCOPE("Lua Script Load");
		const auto fileName = GenericPathToUtf8(prepared.path);
		NENE_PROFILE_ZONE_TEXT(fileName.data(), fileName.size());
		if (!prepared.error.empty())
		{
			NENE_LOG_ERROR("Failed to compile script '{}': {}", fileName, prepared.error);
			return eastl::nullopt;
		}

		const auto loaded = lua.load_buffer(prepared.bytecode.data(), prepared.bytecode.size(), "@" + fileName,
		                                    sol::load_mode::binary);
		if (!loaded.valid())
		{
			const sol::error error = loaded;
			NENE_LOG_ERROR("Failed to load script '{}': {}", fileName, error.what());
			return eastl::nullopt;
		}

		const ScriptExecutionContext::LoadScope loading(execution);
		sol::environment environment(lua, sol::create);
		auto moduleLoads = eastl::make_shared<LuaModuleLoads>();
		const auto populated = populateEnvironment(
		    environment,
		    sol::protect([this, dependencies](const std::string& name, const sol::environment& caller, bool usePrevious)
		                 { return LoadModule(name, caller, *dependencies, usePrevious); }),
		    [dependencies](const std::string& name)
		    {
			    dependencies->workingChunks.insert_or_assign(name, dependencies->chunks.at(name));
		    },
		    [dependencies](const std::string& name) { return dependencies->previousChunks.contains(name); },
		    [dependencies, fileName, entity](const std::string& name, const sol::object& error)
		    {
			    dependencies->reloadStatus->usedModuleFallback = true;
			    const auto detail = error.is<std::string>() ? error.as<std::string>() : "non-string Lua error";
			    NENE_LOG_WARN("Script '{}', entity {}: keeping the last working Lua module '{}': {}", fileName,
			                  entt::to_integral(entity), name, detail);
		    },
		    [moduleLoads] { moduleLoads->importing = true; },
		    [moduleLoads](const std::string& name, bool success)
		    {
			    moduleLoads->importing = false;
			    if (success) moduleLoads->completed.insert(name);
			    else moduleLoads->importFailed = true;
		    });
		if (!populated.valid())
		{
			const sol::error error = populated;
			NENE_LOG_ERROR("Failed to create environment for '{}': {}", fileName, error.what());
			return eastl::nullopt;
		}
		auto function = loaded.get<sol::protected_function>();
		sol::set_environment(environment, function);
		const auto missingBefore = activeReload ? activeReload->missingModules.size() : 0;
		const auto logInitializationError = [&](const sol::error& error)
		{
			if (entity == ECS::NullEntity)
				NENE_LOG_ERROR("Failed to load script '{}' (instruction limit {}): {}", fileName, budget, error.what());
			else
				NENE_LOG_ERROR("Script '{}', entity {}: initialization failed (instruction limit {}): {}", fileName,
				               entt::to_integral(entity), budget, error.what());
		};
		const LuaInstructionLimit instructionLimit(lua.lua_state(), budget);
		const auto result = function();
		if (activeReload && activeReload->missingModules.size() != missingBefore) return eastl::nullopt;
		if (!result.valid())
		{
			logInitializationError(result.get<sol::error>());
			return eastl::nullopt;
		}

		if (result.return_count() == 0 || result.get_type() != sol::type::table)
		{
			NENE_LOG_ERROR("Script '{}' must return a table", fileName);
			return eastl::nullopt;
		}

		auto scriptClass = result.get<sol::table>();
		auto fieldSchema = ReadFieldSchema(scriptClass, fileName);
		if (!fieldSchema)
		{
			NENE_LOG_ERROR("Script '{}' has an invalid field schema or metadata", fileName);
			return eastl::nullopt;
		}

		const auto beginRuntime = populated.get<sol::protected_function>(0);
		const auto enabled = beginRuntime();
		if (!enabled.valid())
		{
			logInitializationError(enabled.get<sol::error>());
			return eastl::nullopt;
		}
		auto previous = dependencies->previousChunks.empty() ? sol::table{} : populated.get<sol::table>(2);
		return LuaScriptInstance{std::move(environment), std::move(scriptClass), std::move(*fieldSchema), std::nullopt,
		                         populated.get<sol::table>(1), std::move(previous), std::move(moduleLoads),
		                         dependencies->reloadStatus};
	}

} // namespace NeneEngine
