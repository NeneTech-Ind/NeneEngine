// EditorMainMenu.cpp

#include "EditorMainMenu.h"

#include "EditorDockLayout.h"
#include "EditorTitleBar.h"

#include "Editor/EditorContext.h"
#include "Editor/EditorHistory.h"
#include "Editor/EditorPanelState.h"
#include "Editor/EditorScriptReloadFlow.h"
#include "Editor/Theme/EditorIcons.h"
#include "Editor/Theme/EditorThemeService.h"
#include "Editor/Theme/EditorWidgets.h"
#include "GameStates/GameStateMachine.h"

#include <EASTL/algorithm.h>
#include <EASTL/string.h>
#include <imgui.h>

namespace NeneEngine
{
	namespace
	{
		using SceneAction = EditorUnsavedSceneFlow::SceneAction;

		constexpr const char* kPlayLabel = NENE_ICON_PLAY " Play###PlayStop";
		constexpr const char* kStopLabel = NENE_ICON_STOP " Stop###PlayStop";
		constexpr const char* kCancelPlayLabel = NENE_ICON_STOP " Cancel Play###PlayStop";
		constexpr const char* kPauseLabel = "Pause###PauseResume";
		constexpr const char* kResumeLabel = "Resume###PauseResume";
		constexpr float kStopButtonHoveredTint = 0.25f;

		ImVec4 Mix(const ImVec4& from, const ImVec4& to, float amount)
		{
			return ImVec4(from.x + (to.x - from.x) * amount, from.y + (to.y - from.y) * amount,
			              from.z + (to.z - from.z) * amount, from.w + (to.w - from.w) * amount);
		}

		void DrawWorkspacePanelMenu(EditorPanelState& panels, const EditorMainMenuActions& actions)
		{
			const bool leftVisible = panels.IsSidebarVisible(EditorDockSlot::Left);
			if (ImGui::MenuItem("Left Sidebar", nullptr, leftVisible))
			{
				panels.SetSidebarVisible(EditorDockSlot::Left, !leftVisible);
				if (leftVisible)
				{
					for (auto& entry : panels.Entries())
					{
						if (!entry.isOpen || entry.panel->GetDefaultDockSlot() != EditorDockSlot::Left) continue;
						entry.SetFocusRequested(EditorDockLayout::IsVisibleTab(entry.windowTitle.c_str()));
					}
				}
			}
			const bool rightVisible = panels.IsSidebarVisible(EditorDockSlot::Right);
			if (ImGui::MenuItem("Right Sidebar", nullptr, rightVisible))
			{
				panels.SetSidebarVisible(EditorDockSlot::Right, !rightVisible);
				if (rightVisible) actions.commitPendingEdits();
			}
			ImGui::Separator();
			for (auto& entry : panels.Entries())
			{
				if (ImGui::MenuItem(entry.windowTitle.c_str(), nullptr, panels.IsVisible(entry)))
					panels.TogglePanel(entry);
			}
		}

		void DrawThemeMenu(const EditorThemeService& theme, const EditorMainMenuActions& actions)
		{
			if (!ImGui::BeginMenu("Theme")) return;

			const EditorThemeVariant current = theme.GetVariant();
			if (ImGui::MenuItem(NENE_ICON_MOON " Evening", nullptr, current == EditorThemeVariant::Evening))
				actions.setTheme(EditorThemeVariant::Evening);
			if (ImGui::MenuItem(NENE_ICON_SUN " Day", nullptr, current == EditorThemeVariant::Day))
				actions.setTheme(EditorThemeVariant::Day);
			ImGui::EndMenu();
		}

		void DrawHistoryMenuItems(const EditorContext& context)
		{
			const bool isEditMode = context.CanEdit();

			const char* undoName = context.history.GetUndoName();
			const eastl::string undoLabel =
			    undoName != nullptr ? eastl::string(NENE_ICON_UNDO " Undo ") + undoName : NENE_ICON_UNDO " Undo";
			if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, isEditMode && context.history.CanUndo()))
				context.history.Undo(context.world);

			const char* redoName = context.history.GetRedoName();
			const eastl::string redoLabel =
			    redoName != nullptr ? eastl::string(NENE_ICON_REDO " Redo ") + redoName : NENE_ICON_REDO " Redo";
			if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Y", false, isEditMode && context.history.CanRedo()))
				context.history.Redo(context.world);
		}

		void DrawPlayControls(const EditorMainMenuContext& menu, const EditorMainMenuActions& actions)
		{
			const bool isPlaying = menu.editor.mode == EditorMode::Play;
			const bool isPlayPending = menu.scriptReload.IsPlayPending();
			const ImGuiStyle& style = ImGui::GetStyle();
			const float buttonWidth = (eastl::max)({ImGui::CalcTextSize(kPlayLabel, nullptr, true).x,
			                                      ImGui::CalcTextSize(kStopLabel, nullptr, true).x,
			                                      ImGui::CalcTextSize(kCancelPlayLabel, nullptr, true).x}) +
			                          style.FramePadding.x * 2.0f + ImGui::GetFrameHeight();
			const float centeredButtonX = (ImGui::GetWindowWidth() - buttonWidth) * 0.5f;

			if (isPlaying)
			{
				const bool focused = menu.panels.IsPlayViewportFocused();
				const char* focusLabel = focused ? "Restore Layout###PlayViewportFocus"
				                                            : "Focus Viewport###PlayViewportFocus";
				const float focusWidth = ImGui::CalcTextSize(focusLabel, nullptr, true).x + style.FramePadding.x * 2.0f;
				const float focusX = centeredButtonX - focusWidth - style.ItemSpacing.x;
				if (focusX >= ImGui::GetCursorPosX())
				{
					ImGui::SetCursorPosX(focusX);
					if (PillButton(focusLabel)) menu.panels.SetPlayViewportFocused(!focused);
					menu.titleBar.AddInteractiveRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
					ImGui::SameLine();
				}

				const EditorThemeColorsConfig& colors = menu.theme.GetColors();
				ImGui::PushStyleColor(ImGuiCol_Button, colors.accentPlay);
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Mix(colors.accentPlay, colors.text, kStopButtonHoveredTint));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, colors.accentPlay);
				ImGui::PushStyleColor(ImGuiCol_Text, colors.background);
			}

			ImGui::SetCursorPosX(centeredButtonX);
			const char* label = isPlaying ? kStopLabel : isPlayPending ? kCancelPlayLabel : kPlayLabel;
			if (PillButton(label, ImVec2(buttonWidth, 0.0f))) actions.togglePlayMode();
			if (isPlaying) ImGui::PopStyleColor(4);

			menu.titleBar.AddInteractiveRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
			ImGui::SetItemTooltip(isPlaying ? "Stop and restore the scene (Ctrl+P)"
			                                : isPlayPending ? "Cancel Play while scripts are being prepared (Ctrl+P)"
			                                                     : "Start the game (Ctrl+P)");

			if (menu.editor.mode != EditorMode::Play) return;

			const bool isPaused = menu.gameStates.IsPaused();
			const float pauseWidth = (eastl::max)(ImGui::CalcTextSize(kPauseLabel, nullptr, true).x,
			                                     ImGui::CalcTextSize(kResumeLabel, nullptr, true).x) +
			                         style.FramePadding.x * 2.0f;
			ImGui::SameLine();
			if (PillButton(isPaused ? kResumeLabel : kPauseLabel, ImVec2(pauseWidth, 0.0f)))
				menu.gameStates.TogglePause();
			menu.titleBar.AddInteractiveRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
			ImGui::SetItemTooltip(isPaused ? "Resume the game (Esc)" : "Pause the game (Esc)");

			ImGui::SameLine();
			ImGui::BeginDisabled(!menu.gameStates.IsPaused());
			if (PillButton("Step")) menu.gameStates.RequestStep();
			ImGui::EndDisabled();
			menu.titleBar.AddInteractiveRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
			ImGui::SetItemTooltip("Advance the paused game by one frame");
		}
	} // namespace

	void DrawEditorMainMenu(const EditorMainMenuContext& menu, const EditorMainMenuActions& actions)
	{
		const EditorThemeColorsConfig& colors = menu.theme.GetColors();
		if (!ImGui::BeginMainMenuBar()) return;

		const ImVec2 min = ImGui::GetWindowPos();
		menu.titleBar.SetFrameBounds(min, ImVec2(min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight()));
		if (menu.window != nullptr && !menu.window->IsWindowMaximized())
			menu.titleBar.DrawTopBorder(colors, menu.theme.GetDpiScale());

		const ImVec4& logoColor =
		    menu.editor.mode == EditorMode::Play ? colors.accentPlay : ImGui::GetStyleColorVec4(ImGuiCol_Button);
		ImGui::PushStyleColor(ImGuiCol_Text, logoColor);
		ImGui::TextUnformatted(NENE_ICON_LOGO);
		ImGui::PopStyleColor();
		ImGui::TextUnformatted(kProductName);

		const float menusStartX = ImGui::GetCursorScreenPos().x;
		if (ImGui::BeginMenu("File"))
		{
			const bool canEdit = menu.editor.CanEdit();
			if (ImGui::MenuItem(NENE_ICON_SAVE " Save Scene", "Ctrl+S", false, canEdit)) actions.saveScene(false);
			if (ImGui::MenuItem(NENE_ICON_SAVE " Save Scene As...", "Ctrl+Shift+S", false, canEdit)) actions.saveScene(true);
			if (ImGui::MenuItem(NENE_ICON_FOLDER_OPEN " Load Scene...", "Ctrl+O", false, canEdit))
				actions.requestSceneAction(SceneAction::Load);
			ImGui::Separator();
			if (ImGui::MenuItem(NENE_ICON_EXIT " Exit")) actions.requestSceneAction(SceneAction::Exit);
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Edit"))
		{
			DrawHistoryMenuItems(menu.editor);
			ImGui::Separator();
			if (ImGui::MenuItem(NENE_ICON_REFRESH " Reload Scripts", nullptr, false, !menu.editor.isSceneLoading))
				actions.reloadScripts();
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("View"))
		{
			if (menu.editor.mode == EditorMode::Play)
			{
				const bool focused = menu.panels.IsPlayViewportFocused();
				if (ImGui::MenuItem("Focus Viewport", nullptr, focused)) menu.panels.SetPlayViewportFocused(!focused);
				ImGui::Separator();
			}
			if (menu.panels.IsPlayViewportFocused())
			{
				const bool consoleVisible = menu.panels.IsPlayConsoleVisible();
				if (ImGui::MenuItem(NENE_ICON_FILE_CODE " Console", nullptr, consoleVisible))
					actions.togglePlayConsole();
			}
			else DrawWorkspacePanelMenu(menu.panels, actions);
			ImGui::Separator();
			DrawThemeMenu(menu.theme, actions);
			if (!menu.panels.IsPlayViewportFocused() && ImGui::MenuItem(NENE_ICON_LAYOUT " Reset Layout"))
				actions.resetLayout();
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Help"))
		{
			if (ImGui::MenuItem(NENE_ICON_LOGO " About NeneEngine")) actions.openAbout();
			ImGui::EndMenu();
		}
		menu.titleBar.AddMenuRange(menusStartX, ImGui::GetCursorScreenPos().x);

		DrawPlayControls(menu, actions);
		if (menu.window != nullptr) menu.titleBar.DrawWindowButtons(*menu.window, colors, menu.theme.GetDpiScale());
		ImGui::EndMainMenuBar();
	}
} // namespace NeneEngine
