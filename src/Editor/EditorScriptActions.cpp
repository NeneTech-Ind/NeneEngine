// EditorScriptActions.cpp

#include "Editor/EditorScriptActions.h"

#include "Core/PathResolver.h"
#include "ECS/Components/ScriptComponent.h"
#include "ECS/World.h"
#include "Editor/Commands/ComponentPresenceCommand.h"
#include "Editor/EditorHistory.h"
#include "Scripting/ScriptEngine.h"

#include <EASTL/algorithm.h>
#include <EASTL/sort.h>
#include <cwctype>
#include <filesystem>

namespace NeneEngine
{
	eastl::vector<std::string> FindAttachableLuaScripts()
	{
		eastl::vector<std::string> choices;
		const auto root = ResolveFromExecutionRoots("assets/scripts");
		if (!root.empty())
		{
			std::error_code error;
			for (std::filesystem::recursive_directory_iterator
			         it(root, std::filesystem::directory_options::skip_permission_denied, error),
			     end;
			     !error && it != end; it.increment(error))
			{
				const auto& path = it->path();
				if (it.depth() == 0 && (path.filename() == "modules" || path.filename() == "meta"))
				{
					it.disable_recursion_pending();
					continue;
				}
				std::error_code entryError;
				if (!it->is_regular_file(entryError)) continue;
				auto extension = path.extension().wstring();
				eastl::transform(extension.begin(), extension.end(), extension.begin(), std::towlower);
				if (extension == L".lua") choices.push_back(GenericPathToUtf8(path.lexically_relative(root)));
			}
		}
		eastl::sort(choices.begin(), choices.end());
		return choices;
	}

	eastl::unique_ptr<IEditorCommand> MakeAddScriptCommand(ECS::Entity entity, const std::string& path)
	{
		using Command = ComponentPresenceCommand<ECS::ScriptComponent>;
		return eastl::make_unique<Command>("Add Script", entity, Command::Action::Add, ECS::ScriptComponent{path, {}});
	}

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
