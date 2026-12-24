// InspectorScriptEdits.h

#pragma once

#include "Editor/EditorScriptActions.h"

#include <EASTL/optional.h>

namespace NeneEngine
{
	struct EditorContext;

	class InspectorScriptEdits final
	{
	  public:
		[[nodiscard]] const ScriptFieldValue* GetDraftValue(ECS::Entity entity, const std::string& path,
		                                                   const std::string& field) const;
		[[nodiscard]] bool HasDraftFor(ECS::Entity entity) const;

		void FinishOnRevisionChange(EditorContext& context, const ScriptEngine& engine, const std::string& path,
		                            std::uint64_t revision);
		void Update(EditorContext& context, const ScriptEngine& engine, ECS::Entity entity, const std::string& path,
		            std::uint64_t revision, const std::string& field, const ScriptFieldValue& before,
		            ScriptFieldValue value);
		void Finish(EditorContext& context, const ScriptEngine& engine);
		void Clear() { m_draft.reset(); }

	  private:
		eastl::optional<ScriptFieldEdit> m_draft;
	};
} // namespace NeneEngine
