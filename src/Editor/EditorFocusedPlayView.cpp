// EditorFocusedPlayView.cpp

#include "EditorFocusedPlayView.h"

#include "EditorDockLayout.h"

#include "Editor/EditorPanelState.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/ViewportPanel.h"
#include "Editor/Theme/EditorIcons.h"

#include <EASTL/algorithm.h>
#include <imgui.h>

namespace NeneEngine
{
	namespace
	{
		constexpr const char* kFocusedViewportName = "##FocusedPlayViewport";
		constexpr const char* kFocusedConsoleName = NENE_ICON_FILE_CODE " Console###FocusedPlayConsole";
		constexpr ImGuiWindowFlags kFocusedPanelFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
		                                                ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking |
		                                                ImGuiWindowFlags_NoSavedSettings;
		constexpr float kFocusedConsoleHeightRatio = 0.35f;
	} // namespace

	void FocusEditorPlayViewport()
	{
		ImGui::SetWindowFocus(kFocusedViewportName);
	}

	void FocusEditorPlayConsole()
	{
		ImGui::SetWindowFocus(kFocusedConsoleName);
	}

	void DrawEditorFocusedPlayView(EditorContext& context, EditorPanelState& panels)
	{
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const float gap = ImGui::GetStyle().DockingSeparatorSize;
		const ImVec2 size = EditorDockLayout::ComputeSize();
		const ImVec2 pos(viewport->WorkPos.x + gap, viewport->WorkPos.y + gap);
		const bool consoleVisible = panels.IsPlayConsoleVisible();
		const float consoleHeight = consoleVisible ? size.y * kFocusedConsoleHeightRatio : 0.0f;
		const float viewportHeight = (eastl::max)(1.0f, size.y - consoleHeight - (consoleVisible ? gap : 0.0f));

		for (auto& entry : panels.Entries())
		{
			if (auto* scene = dynamic_cast<ViewportPanel*>(entry.panel.get()))
			{
				ImGui::SetNextWindowViewport(viewport->ID);
				ImGui::SetNextWindowPos(pos);
				ImGui::SetNextWindowSize(ImVec2(size.x, viewportHeight));
				const ImGuiWindowFlags flags = kFocusedPanelFlags | ImGuiWindowFlags_NoTitleBar | scene->GetWindowFlags();
				if (ImGui::Begin(kFocusedViewportName, nullptr, flags)) scene->DrawPlayPreview(context);
				ImGui::End();
			}
			else if (auto* console = dynamic_cast<ConsolePanel*>(entry.panel.get());
			         console && panels.IsPlayConsoleVisible())
			{
				ImGui::SetNextWindowViewport(viewport->ID);
				ImGui::SetNextWindowPos(ImVec2(pos.x, pos.y + viewportHeight + gap));
				ImGui::SetNextWindowSize(ImVec2(size.x, consoleHeight));
				bool open = true;
				const bool draw = ImGui::Begin(kFocusedConsoleName, &open, kFocusedPanelFlags);
				panels.SetPlayConsoleVisible(open);
				if (draw) console->Draw(context);
				ImGui::End();
				if (!panels.IsPlayConsoleVisible()) FocusEditorPlayViewport();
			}
		}
	}
} // namespace NeneEngine
