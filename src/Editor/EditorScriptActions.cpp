// EditorScriptActions.cpp

#include "Editor/EditorScriptActions.h"

#include "Core/PathResolver.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/World.h"
#include "Editor/EditorHistory.h"
#include "Scripting/ScriptEngine.h"

#include <EASTL/algorithm.h>

namespace NeneEngine
{
	ScriptFieldEditResult ApplyScriptFieldEdit(ECS::World& world, EditorHistory& history, const ScriptEngine& engine,
	                                           const ScriptFieldEdit& edit)
	{
		if (!world.GetRegistry().valid(edit.entity) || edit.before == edit.value)
			return ScriptFieldEditResult::ClearDraft;
		const auto* script = world.GetComponent<ECS::ScriptComponent>(edit.entity);
		if (script == nullptr || script->scriptPath != edit.path) return ScriptFieldEditResult::ClearDraft;

		const auto path = PathFromUtf8(edit.path);
		const auto* schema = engine.GetFieldSchema(path);
		if (schema == nullptr) return ScriptFieldEditResult::ClearDraft;
		const auto field =
		    eastl::find_if(schema->begin(), schema->end(), [&](const auto& item) { return item.name == edit.field; });
		if (field == schema->end()) return ScriptFieldEditResult::ClearDraft;
		if (!IsValidScriptFieldValue(*field, edit.value))
			return edit.scriptRevision == engine.GetScriptRevision(path) ? ScriptFieldEditResult::KeepDraft
			                                                           : ScriptFieldEditResult::ClearDraft;

		auto after = *script;
		after.fields.insert_or_assign(edit.field, edit.value);
		history.Execute(eastl::make_unique<ComponentChangeCommand<ECS::ScriptComponent>>(
		                    "Edit Script Field", edit.entity, *script, std::move(after)),
		                world);
		return ScriptFieldEditResult::ClearDraft;
	}
} // namespace NeneEngine
