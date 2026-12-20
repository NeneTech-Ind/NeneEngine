// EditorStatusBar.cpp

#include "EditorStatusBar.h"

#include "EditorDockLayout.h"

#include "Editor/EditorContext.h"
#include "Editor/Theme/EditorIcons.h"
#include "Editor/Theme/EditorThemeConfig.h"
#include "Editor/Theme/EditorWidgets.h"

#include <EASTL/algorithm.h>
#include <cmath>
#include <imgui.h>

namespace NeneEngine
{
	namespace
	{
		constexpr const char* kStatusBarName = "##EditorStatusBar";
		constexpr ImGuiWindowFlags kStatusBarFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
		                                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNavFocus;
		constexpr double kStatusHoldSeconds = 5.0;
		constexpr float kStatusBarBorderSize = 1.0f;
	} // namespace

	void DrawEditorStatusBar(const EditorStatusBarContext& bar, const EditorStatusBarActions& actions)
	{
		const EditorThemeColorsConfig& colors = bar.colors;
		const double now = bar.now;
		EditorStatus& editorStatus = bar.editorStatus;
		if (editorStatus.kind == EditorStatusKind::Success && now - editorStatus.time > kStatusHoldSeconds)
			editorStatus = {};

		const EditorStatus& scriptStatus = bar.scriptStatus;
		const bool hasScriptErrors = scriptStatus.kind == EditorStatusKind::Danger;
		const bool scriptStatusVisible =
		    hasScriptErrors || (scriptStatus.kind == EditorStatusKind::Success &&
		                        now - scriptStatus.time <= kStatusHoldSeconds);
		const bool editorStatusHasPriority = editorStatus.kind == EditorStatusKind::Danger ||
		                                     (!editorStatus.message.empty() && editorStatus.time > scriptStatus.time);
		const EditorStatus& status = scriptStatusVisible && !editorStatusHasPriority ? scriptStatus : editorStatus;

		std::string label = status.message.empty() ? "Ready" : status.message;
		if (status.kind == EditorStatusKind::Danger) label = std::string(NENE_ICON_ERROR) + " " + label;
		if (status.kind == EditorStatusKind::Success) label = std::string(NENE_ICON_SUCCESS) + " " + label;

		const bool isPlaying = bar.isPlaying;
		const ImVec4& messageColor = isPlaying ? colors.background : GetStatusColor(colors, status.kind);
		const ImVec4& detailColor = isPlaying ? colors.background : colors.textMuted;

		const ImGuiStyle& style = ImGui::GetStyle();
		ImGui::PushStyleColor(ImGuiCol_WindowBg, isPlaying ? colors.accentPlay : colors.backgroundSunken);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(style.FramePadding.x, 0.0f));
		const bool isVisible = EditorDockLayout::BeginStatusBar(kStatusBarName, kStatusBarFlags);
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor();
		if (isVisible)
		{
			const ImVec2 windowMin = ImGui::GetWindowPos();
			const ImVec2 windowMax(windowMin.x + ImGui::GetWindowWidth(), windowMin.y + ImGui::GetWindowHeight());
			const float borderSize = (eastl::max)(1.0f, std::trunc(ScaledSize(kStatusBarBorderSize)));
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			drawList->PushClipRect(windowMin, windowMax, false);
			drawList->AddRectFilled(windowMin, ImVec2(windowMax.x, windowMin.y + borderSize),
			                        ImGui::GetColorU32(colors.border));
			drawList->PopClipRect();

			const std::string sceneLabel =
			    std::string(NENE_ICON_FILE) + " " + bar.sceneName + (bar.isSceneDirty ? " *" : "");
			const char* modeLabel = isPlaying ? "Play" : "Edit";
			const char* reloadLabel = hasScriptErrors ? NENE_ICON_ERROR " Reload scripts###ReloadScripts"
			                                          : NENE_ICON_REFRESH " Reload scripts###ReloadScripts";
			constexpr const char* consoleLabel = "Open Console";
			constexpr const char* revealLabel = "Show in Assets";
			const bool canRevealAsset = !status.assetToReveal.empty();
			const float segmentSpacing = style.ItemSpacing.x * 2.0f;
			const float rightWidth =
			    ImGui::CalcTextSize(reloadLabel, nullptr, true).x + style.FramePadding.x * 2.0f + segmentSpacing * 2.0f +
			    ImGui::CalcTextSize(sceneLabel.c_str()).x + ImGui::CalcTextSize(modeLabel).x;
			const float startX = ImGui::GetCursorPosX();
			const float buttonPadding = style.FramePadding.x * 2.0f + style.ItemSpacing.x;
			const float consoleSpace = hasScriptErrors ? ImGui::CalcTextSize(consoleLabel).x + buttonPadding : 0.0f;
			const float revealSpace = canRevealAsset ? ImGui::CalcTextSize(revealLabel).x + buttonPadding : 0.0f;
			const float actionSpace = consoleSpace + revealSpace;
			const float rightX = (eastl::max)(startX + actionSpace, startX + ImGui::GetContentRegionAvail().x - rightWidth);
			const float messageWidth = (eastl::max)(0.0f, rightX - startX - style.ItemSpacing.x - actionSpace);
			const float labelWidth = ImGui::CalcTextSize(label.c_str()).x;
			const ImVec2 start = ImGui::GetCursorScreenPos();

			ImGui::AlignTextToFramePadding();
			ImGui::PushClipRect(start, ImVec2(start.x + messageWidth, start.y + ImGui::GetFrameHeight()), true);
			ImGui::TextColored(messageColor, "%s", label.c_str());
			ImGui::PopClipRect();
			if (labelWidth > messageWidth) ImGui::SetItemTooltip("%s", label.c_str());

			const float textSpace =
			    messageWidth > 0.0f ? (eastl::min)(labelWidth, messageWidth) + style.ItemSpacing.x : 0.0f;
			const float actionX = startX + textSpace;
			if (hasScriptErrors)
			{
				ImGui::SameLine(actionX);
				if (ImGui::Button(consoleLabel)) actions.openConsole();
			}
			if (canRevealAsset)
			{
				ImGui::SameLine(actionX + consoleSpace);
				if (ImGui::Button(revealLabel)) actions.revealAsset(status.assetToReveal);
			}

			ImGui::SameLine(rightX);
			ImGui::BeginDisabled(bar.isSceneLoading);
			ImGui::PushStyleColor(ImGuiCol_Text, hasScriptErrors ? colors.danger : colors.text);
			const bool reloadRequested = ImGui::Button(reloadLabel);
			ImGui::PopStyleColor();
			ImGui::EndDisabled();
			const char* reloadHint = isPlaying ? "Reload changed Lua scripts without leaving Play mode."
			                                   : "Reload all tracked Lua scripts.";
			if (reloadRequested)
				actions.reloadScripts();
			else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			{
				if (hasScriptErrors)
					ImGui::SetTooltip("%s\nSee the Console for details.", scriptStatus.message.c_str());
				else
					ImGui::SetTooltip("%s", reloadHint);
			}

			ImGui::SameLine(0.0f, segmentSpacing);
			ImGui::TextColored(detailColor, "%s", sceneLabel.c_str());
			if (!bar.scenePath.empty()) ImGui::SetItemTooltip("%s", bar.scenePath.c_str());
			ImGui::SameLine(0.0f, segmentSpacing);
			ImGui::TextColored(detailColor, "%s", modeLabel);
		}
		ImGui::End();
	}
} // namespace NeneEngine
