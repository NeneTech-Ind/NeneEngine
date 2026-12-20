// InspectorScriptEdits.cpp

#include "Editor/InspectorScriptEdits.h"

#include "Editor/EditorContext.h"

#include <utility>

namespace NeneEngine
{
	const ScriptFieldValue* InspectorScriptEdits::GetDraftValue(ECS::Entity entity, const std::string& path,
	                                                         const std::string& field) const
	{
		if (!HasDraftFor(entity) || m_draft->path != path || m_draft->field != field) return nullptr;
		return &m_draft->value;
	}

	bool InspectorScriptEdits::HasDraftFor(ECS::Entity entity) const
	{
		return m_draft && m_draft->entity == entity;
	}

	void InspectorScriptEdits::FinishOnRevisionChange(EditorContext& context, const ScriptEngine& engine,
	                                                  const std::string& path, std::uint64_t revision)
	{
		if (m_draft && m_draft->path == path && m_draft->scriptRevision != revision) Finish(context, engine);
	}

	void InspectorScriptEdits::Update(EditorContext& context, const ScriptEngine& engine, ECS::Entity entity,
	                                  const std::string& path, std::uint64_t revision, const std::string& field,
	                                  const ScriptFieldValue& before, ScriptFieldValue value)
	{
		if (GetDraftValue(entity, path, field) != nullptr)
		{
			m_draft->value = std::move(value);
			return;
		}

		ScriptFieldEdit edit{entity, path, revision, field, before, std::move(value)};
		Finish(context, engine);
		m_draft = std::move(edit);
	}

	void InspectorScriptEdits::Finish(EditorContext& context, const ScriptEngine& engine)
	{
		if (!m_draft) return;
		if (!context.CanEdit() ||
		    ApplyScriptFieldEdit(context.world, context.history, engine, *m_draft) == ScriptFieldEditResult::ClearDraft)
			Clear();
	}
} // namespace NeneEngine
