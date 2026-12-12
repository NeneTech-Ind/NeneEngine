#pragma once

#include "Scripting/ScriptFieldSchema.h"

#include <EASTL/map.h>
#include <optional>
#include <string>

namespace NeneEngine::ECS
{

	using ScriptFieldValue = NeneEngine::ScriptFieldValue;

	struct ScriptComponent
	{
		std::string scriptPath;
		eastl::map<std::string, ScriptFieldValue> fields;
		std::optional<int> instructionLimit;
	};

}
