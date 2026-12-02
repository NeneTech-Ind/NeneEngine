#pragma once

#include <EASTL/functional.h>
#include <sol/forward.hpp>
#include <string_view>

namespace NeneEngine
{

	namespace ECS
	{
		class World;
	}

	class PrefabLibrary;
	class ScriptExecutionContext;

	void BindWorldApi(sol::table& nene, ECS::World& world, PrefabLibrary& prefabs,
	                  const ScriptExecutionContext& execution,
	                  eastl::function<bool(std::string_view)> requestLevelLoad = {});

}
