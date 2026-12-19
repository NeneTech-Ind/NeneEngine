// EditorScriptActions.h

#pragma once

#include "Editor/Commands/IEditorCommand.h"
#include "Scripting/ScriptFieldSchema.h"

#include <EASTL/unique_ptr.h>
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

	[[nodiscard]] eastl::unique_ptr<IEditorCommand> MakeAddScriptCommand(ECS::Entity entity, const std::string& path);

	[[nodiscard]] ScriptFieldEditResult ApplyScriptFieldEdit(ECS::World& world, EditorHistory& history,
	                                                        const ScriptEngine& engine, const ScriptFieldEdit& edit);
} // namespace NeneEngine
