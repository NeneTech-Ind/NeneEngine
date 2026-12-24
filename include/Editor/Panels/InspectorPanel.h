// InspectorPanel.h

#pragma once

#include "ECS/Entity.h"
#include "Editor/Commands/IEditorCommand.h"
#include "Editor/IEditorPanel.h"
#include "Editor/InspectorComponentEdits.h"
#include "Editor/InspectorMaterialEdits.h"
#include "Editor/InspectorScriptEdits.h"
#include "Editor/Panels/InspectorComponentFields.h"
#include "Editor/Panels/InspectorMaterialSection.h"
#include "Editor/Panels/InspectorScriptSection.h"
#include "Editor/Theme/EditorIcons.h"

#include <EASTL/unique_ptr.h>
#include <EASTL/vector.h>

#include <string>

namespace NeneEngine
{
	class ScriptEngine;

	class InspectorPanel final : public IEditorPanel
	{
	  public:
		explicit InspectorPanel(ScriptEngine& scriptEngine) : m_scriptEngine(scriptEngine) {}

		[[nodiscard]] const char* GetName() const override { return "Inspector"; }
		[[nodiscard]] const char* GetIcon() const override { return NENE_ICON_INSPECTOR; }
		[[nodiscard]] EditorDockSlot GetDefaultDockSlot() const override { return EditorDockSlot::Right; }
		[[nodiscard]] ImGuiWindowFlags GetWindowFlags() const override
		{
			return ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
		}

		void Draw(EditorContext& context) override;
		void CommitPendingEdits(EditorContext& context) override;
		void OnSceneLoaded() override
		{
			m_componentEdits.Clear();
			m_transformFields.Clear();
			m_materialEdits.Clear();
			m_materialSection.Clear();
			m_scriptEdits.Clear();
		}

	  private:
		struct SectionNavigation
		{
			bool listing = false;
			bool hasSections = false;
			const char* target = nullptr;

			bool DrawHeader(const char* icon, const char* label);
		};

		template <typename Component, typename DrawFields>
		void DrawComponent(EditorContext& context, SectionNavigation& navigation, const char* icon, const char* label,
		                   DrawFields&& drawFields);

		template <typename Component> void DrawRemoveMenu(EditorContext& context, const char* label);
		template <typename Component> bool DrawAddItem(EditorContext& context, const char* icon, const char* label);

		void DrawEntityHeader(EditorContext& context);
		void DrawComponentToolbar(EditorContext& context, SectionNavigation& navigation);
		void DrawComponents(EditorContext& context, SectionNavigation& navigation);
		void DrawAddComponent(EditorContext& context, float width);
		bool DrawAddScript(EditorContext& context);
		void DrawMaterial(EditorContext& context, SectionNavigation& navigation);

		bool DrawScript(EditorContext& context, SectionNavigation& navigation);

		InspectorComponentEdits m_componentEdits;

		ScriptEngine& m_scriptEngine;
		eastl::vector<std::string> m_scriptChoices;
		InspectorScriptEdits m_scriptEdits;
		InspectorScriptSection m_scriptSection;
		eastl::unique_ptr<IEditorCommand> m_pendingCommand;

		InspectorTransformFields m_transformFields;

		InspectorMaterialEdits m_materialEdits;
		InspectorMaterialSection m_materialSection;
	};

} // namespace NeneEngine
