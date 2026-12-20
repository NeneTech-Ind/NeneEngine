// InspectorScriptSection.h

#pragma once

#include "ECS/Entity.h"

#include <imgui.h>

namespace NeneEngine
{
	struct EditorContext;
	class InspectorScriptEdits;
	class ScriptEngine;

	namespace ECS
	{
		struct ScriptComponent;
	}

	class InspectorScriptSection final
	{
	  public:
		bool Draw(EditorContext& context, ScriptEngine& engine, InspectorScriptEdits& edits,
		          ECS::Entity entity, const ECS::ScriptComponent& script);

	  private:
		ImGuiTextFilter m_entityFilter;
	};
} // namespace NeneEngine
