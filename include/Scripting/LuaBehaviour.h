#pragma once

#include "Scripting/ScriptBehaviour.h"
#include "Scripting/ScriptFieldSchema.h"

#include <glm/vec3.hpp>
#include <map>
#include <memory>
#include <optional>
#include <sol/sol.hpp>
#include <string>
#include <string_view>
#include <unordered_set>

namespace NeneEngine
{
	namespace ECS
	{
		class World;
	}

	struct LuaModuleLoads
	{
		bool importing = false;
		bool importFailed = false;
		std::unordered_set<std::string> completed;
	};

	struct LuaReloadStatus
	{
		bool usedModuleFallback = false;
		std::unordered_set<ECS::Entity> rejectedBehaviours;
	};

	struct LuaScriptInstance
	{
		sol::environment environment;
		sol::table scriptClass;
		ScriptFieldSchema fieldSchema;
		std::optional<int> instructionLimit;
		sol::table moduleCache;
		sol::table previousModules;
		std::shared_ptr<LuaModuleLoads> moduleLoads;
		std::shared_ptr<LuaReloadStatus> reloadStatus;
	};

	class LuaBehaviour final : public ScriptBehaviour
	{
	  public:
		LuaBehaviour(ECS::World& world, ECS::Entity entity, LuaScriptInstance script, std::string_view scriptPath,
		             const std::map<std::string, ScriptFieldValue>& fields);
		~LuaBehaviour() override;

		LuaBehaviour(const LuaBehaviour&) = delete;
		LuaBehaviour& operator=(const LuaBehaviour&) = delete;

		void OnStart() override;
		void OnUpdate(float deltaTime) override;
		void OnDestroy() override;
		void OnCollision(const sol::object& other, const glm::vec3& normal) override;
		[[nodiscard]] bool HasStarted() const;
		void Reload(LuaScriptInstance script, const std::map<std::string, ScriptFieldValue>& fields);

	  private:
		struct Impl;
		std::unique_ptr<Impl> m_impl;
	};

} // namespace NeneEngine
