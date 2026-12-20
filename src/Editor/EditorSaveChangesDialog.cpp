// EditorSaveChangesDialog.cpp

#include "EditorSaveChangesDialog.h"

#include "Editor/Theme/EditorWidgets.h"

#include <imgui.h>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		constexpr const char* kSaveChangesDialog = "Save changes?";
		constexpr float kSaveChangesTextWidth = 320.0f;
	} // namespace

	eastl::optional<EditorUnsavedSceneFlow::SceneAction>
	DrawEditorSaveChangesDialog(EditorUnsavedSceneFlow& flow, const char* sceneName, const ImVec4& errorColor,
	                            const eastl::function<bool(std::string&)>& saveScene)
	{
		if (!ImGui::IsPopupOpen(kSaveChangesDialog)) ImGui::OpenPopup(kSaveChangesDialog);

		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		constexpr ImGuiWindowFlags flags =
		    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
		if (!ImGui::BeginPopupModal(kSaveChangesDialog, nullptr, flags)) return eastl::nullopt;

		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ScaledSize(kSaveChangesTextWidth));
		ImGui::Text("Save changes to %s?", sceneName);
		const auto& saveError = flow.GetSaveError();
		if (!saveError.empty())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, errorColor);
			ImGui::TextUnformatted(saveError.c_str());
			ImGui::PopStyleColor();
		}
		ImGui::PopTextWrapPos();
		ImGui::Spacing();

		const bool save = ImGui::Button("Save");
		ImGui::SameLine();
		const bool discard = ImGui::Button("Don't Save");
		ImGui::SameLine();
		const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
		ImGui::SetItemDefaultFocus();

		std::string error;
		const bool saved = save && !cancel && saveScene(error);

		using Decision = EditorUnsavedSceneFlow::Decision;
		eastl::optional<EditorUnsavedSceneFlow::SceneAction> action;
		if (cancel) action = flow.Resolve(Decision::Cancel);
		else if (discard) action = flow.Resolve(Decision::Discard);
		else if (save)
			action = flow.Resolve(saved ? Decision::Saved : Decision::SaveFailed, std::move(error));

		if (action) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return action;
	}
} // namespace NeneEngine
