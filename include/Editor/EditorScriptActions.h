// EditorScriptActions.h

#pragma once

#include "Scripting/ScriptFieldSchema.h"

#include <EASTL/vector.h>
#include <cstdint>
#include <string>

namespace NeneEngine
{
	class EditorHistory;
	class ScriptEngine;

	namespace ECS
	{
		class World;
	}

	struct ScriptFieldEdit
	{
		ECS::Entity entity;
		std::string path;
		std::uint64_t scriptRevision;
		std::string field;
		ScriptFieldValue before;
		ScriptFieldValue value;
	};

	enum class ScriptFieldEditResult
	{
		ClearDraft,
		KeepDraft
	};

	[[nodiscard]] eastl::vector<std::string> FindAttachableLuaScripts();

	[[nodiscard]] ScriptFieldEditResult ApplyScriptFieldEdit(ECS::World& world, EditorHistory& history,
	                                                        const ScriptEngine& engine, const ScriptFieldEdit& edit);
} // namespace NeneEngine
