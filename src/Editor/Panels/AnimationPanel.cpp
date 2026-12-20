// AnimationPanel.cpp

#include "Editor/Panels/AnimationPanel.h"

#include "ECS/Components/AnimationPlaybackComponent.h"
#include "ECS/Components/AnimationSceneClipsComponent.h"
#include "ECS/Components/TagComponent.h"
#include "ECS/Systems/AnimationPlaybackSystem.h"
#include "ECS/World.h"
#include "Editor/EditorContext.h"
#include "Editor/Theme/EditorThemeConfig.h"
#include "Editor/Theme/EditorWidgets.h"

#include <imgui.h>

namespace NeneEngine
{
	namespace
	{
		using Playback = ECS::AnimationPlaybackComponent;

		constexpr float kStatsRowWidthEm = 25.0f;
		constexpr float kPlaybackColumnWidthEm = 14.0f;
		constexpr float kBarHeight = 5.0f;

		void DrawStateMachine(EditorContext& context, ECS::Entity entity, const Playback& playback)
		{
			const auto* clips = context.world.GetComponent<ECS::AnimationSceneClipsComponent>(entity);
			if (!clips || clips->stateMachinePath.empty()) return;

			ImGui::Separator();
			if (ImGui::Button("Reload State Machine"))
				(void)ECS::AnimationPlaybackSystem::ReloadStateMachine(context.world, entity);
			if (const auto result = playback.GetLastReloadResult())
			{
				ImGui::SameLine();
				const auto& colors = *context.themeColors;
				ImGui::TextColored(*result ? colors.success : colors.danger, "%s",
				                   *result ? "Reloaded" : "Failed - see Console");
			}
			ImGui::TextWrapped("%s", clips->stateMachinePath.c_str());
		}

		const char* PlayerStateName(ClipPlayer::State state)
		{
			switch (state)
			{
			case ClipPlayer::State::Stopped:
				return "Stopped";
			case ClipPlayer::State::Playing:
				return "Playing";
			case ClipPlayer::State::Finished:
				return "Finished";
			}
			return "Unknown";
		}

		void DrawSceneStats(const EditorContext& context, const ECS::AnimationPlaybackStats* stats)
		{
			ImGui::TextDisabled("Active instances");
			ImGui::SameLine();
			ImGui::PushFont(context.monospaceFont, 0.0f);
			ImGui::Text("%u", stats ? stats->activeInstanceCount : 0u);
			ImGui::PopFont();
			ImGui::SetItemTooltip("Instances with a clip in the last animation update across the scene");

			if (ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * kStatsRowWidthEm)
				ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 3.0f);
			ImGui::TextDisabled("CPU update");
			ImGui::SameLine();
			ImGui::PushFont(context.monospaceFont, 0.0f);
			if (stats)
				ImGui::Text("%.3f ms", stats->updateMs);
			else
				ImGui::TextDisabled("--");
			ImGui::PopFont();
			ImGui::SetItemTooltip("Last animation system update, including CPU skinning");
			ImGui::Separator();
		}

		void DrawRatio(const EditorContext& context, const char* label, double value, const ImVec4& color)
		{
			ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, 0.0f);
			ImGui::TextDisabled("%s", label);
			ImGui::SameLine();
			ImGui::PushFont(context.monospaceFont, 0.0f);
			ImGui::Text("%.3f", value);
			ImGui::PopFont();
			ImGui::PopStyleVar();
			ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding, 0.0f);
			ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
			ImGui::ProgressBar(static_cast<float>(value), ImVec2(-1.0f, ScaledSize(kBarHeight)), "");
			ImGui::PopStyleColor();
			ImGui::PopStyleVar();
		}

		void DrawPlayback(const EditorContext& context, ECS::Entity entity, const Playback& playback,
		                  const AnimationClip& clip)
		{
			const auto& colors = *context.themeColors;
			const float columnWidth = ImGui::GetFontSize() * kPlaybackColumnWidthEm;
			const int columns = ImGui::GetContentRegionAvail().x >= columnWidth * 3.0f ? 3 : 1;
			if (!ImGui::BeginTable("##AnimationPlayback", columns,
			                       ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInner |
			                           ImGuiTableFlags_NoSavedSettings))
				return;

			ImGui::TableNextColumn();
			const auto* tag = context.world.GetRegistry().try_get<ECS::TagComponent>(entity);
			if (tag && !tag->name.empty())
				ImGui::TextWrapped("%s", tag->name.c_str());
			else
				ImGui::Text("Entity %u", entt::to_integral(entity));
			ImGui::TextDisabled("State");
			ImGui::SameLine();
			const auto state = playback.GetState();
			ImGui::TextColored(colors.accentPlay, "%s",
			                   state ? AnimationStateMachine::StateName(*state) : "Direct playback");
			ImGui::TextDisabled("Clip");
			ImGui::SameLine();
			const auto name = clip.GetName();
			if (name.empty())
				ImGui::TextDisabled("Unnamed");
			else
				ImGui::TextWrapped("%.*s", static_cast<int>(name.size()), name.data());

			ImGui::TableNextColumn();
			ImGui::Text("%s  %.2fx", PlayerStateName(playback.player.GetState()), playback.player.GetSpeed());
			ImGui::SetItemTooltip("Clip player status and speed at the last update");
			ImGui::PushFont(context.monospaceFont, 0.0f);
			ImGui::Text("%.3f / %.3f s", playback.player.GetTimeSeconds(), clip.GetDurationSeconds());
			ImGui::PopFont();
			DrawRatio(context, "Normalized time", playback.GetNormalizedTime(), colors.accent);

			ImGui::TableNextColumn();
			const bool blending = playback.IsBlending();
			const double target = blending ? playback.GetTransitionTargetWeight() : 1.0;
			ImGui::TextUnformatted(blending ? "Blending" : "No transition");
			DrawRatio(context, "Source pose", 1.0 - target, colors.accent);
			DrawRatio(context, "Target pose", target, colors.accentPlay);
			ImGui::EndTable();
		}
	} // namespace

	void AnimationPanel::Draw(EditorContext& context)
	{
		const auto& registry = context.world.GetRegistry();
		const bool playing = context.mode == EditorMode::Play;
		DrawSceneStats(context, playing ? registry.ctx().find<ECS::AnimationPlaybackStats>() : nullptr);

		const auto entity = context.selection.GetActiveEntity();
		if (!playing)
			DrawEmptyState(context.GetMascot(EditorMascotPose::Sleep), "Start Play to inspect animation.");
		else if (!registry.valid(entity))
			DrawEmptyState(context.GetMascot(EditorMascotPose::Search), "Select an animated entity in Hierarchy.");
		else
		{
			const auto* playback = registry.try_get<Playback>(entity);
			const auto* clip = playback ? playback->GetCurrentClip() : nullptr;
			if (clip)
			{
				DrawPlayback(context, entity, *playback, *clip);
				DrawStateMachine(context, entity, *playback);
			}
			else
				DrawEmptyState(context.GetMascot(EditorMascotPose::Search), "No active clip on the selected entity.");
		}
	}

} // namespace NeneEngine
