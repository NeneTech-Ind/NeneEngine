// StatisticsPanel.cpp

#include "Editor/Panels/StatisticsPanel.h"

#include "ECS/MovementSettings.h"
#include "ECS/PhysicsSettings.h"
#include "ECS/RenderSettings.h"
#include "ECS/World.h"
#include "Editor/EditorContext.h"
#include "Editor/Theme/EditorThemeConfig.h"
#include "Editor/Theme/EditorWidgets.h"
#include "Graphics/Backend/IRenderAdapter.h"

#include <EASTL/algorithm.h>
#include <EASTL/sort.h>
#include <cmath>
#include <cstdio>
#include <format>
#include <imgui.h>
#include <numeric>
#include <string>

namespace NeneEngine
{
	namespace
	{
		constexpr float kPlotHeight = 80.0f;
		constexpr float kMinPlotScaleMs = 1000.0f / 60.0f;

		float Percentile(const eastl::vector<float>& sortedValues, float fraction)
		{
			const auto index = static_cast<size_t>(fraction * static_cast<float>(sortedValues.size() - 1) + 0.5f);
			return sortedValues[index];
		}

		bool BeginStatsTable(const EditorContext& context, const char* id)
		{
			if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings))
				return false;
			if (context.monospaceFont != nullptr) ImGui::PushFont(context.monospaceFont, 0.0f);
			const float valueWidth = ImGui::CalcTextSize("0000000000.00 ms").x;
			if (context.monospaceFont != nullptr) ImGui::PopFont();
			// Content-dependent stretch weights move every value when the number of digits changes.
			ImGui::TableSetupColumn("Metric", ImGuiTableColumnFlags_WidthStretch, 1.0f);
			ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthFixed, valueWidth);
			return true;
		}

		void DrawStatsValue(const EditorContext& context, const char* text)
		{
			if (context.monospaceFont != nullptr) ImGui::PushFont(context.monospaceFont, 0.0f);
			const float offset = (eastl::max)(0.0f, ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(text).x);
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + offset);
			ImGui::TextUnformatted(text);
			if (context.monospaceFont != nullptr) ImGui::PopFont();
		}

		void DrawStatRow(const EditorContext& context, const char* label, float valueMs)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(label);
			ImGui::TableNextColumn();
			char text[64];
			std::snprintf(text, sizeof(text), "%.2f ms", valueMs);
			DrawStatsValue(context, text);
		}

		void DrawCountRow(const EditorContext& context, const char* label, uint32_t value)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(label);
			ImGui::TableNextColumn();
			char text[16];
			std::snprintf(text, sizeof(text), "%u", value);
			DrawStatsValue(context, text);
		}

		void DrawRenderView(const EditorContext& context, const ECS::RenderViewStats& view)
		{
			const std::string title = std::format("{}: {}", view.isMain ? "Main camera" : "Secondary camera",
			                                      view.cameraName.empty() ? "Unnamed" : view.cameraName);
			if (!ImGui::CollapsingHeader(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) return;
			ImGui::TextDisabled("Window: %s", view.windowTitle.c_str());
			if (view.state != ECS::RenderViewState::Rendered)
			{
				const char* message = "No completed render; counters unavailable";
				if (view.state == ECS::RenderViewState::Minimized) message = "Window minimized; no current submission";
				if (view.state == ECS::RenderViewState::Closed) message = "Window closed; no current submission";
				if (view.state == ECS::RenderViewState::MissingCamera) message = "Camera missing; no scene submission";
				ImGui::TextDisabled("%s", message);
				return;
			}

			const auto& stats = view.preparation;
			const char* source = stats.visibilitySource == ECS::VisibilitySource::Query ? "QueryVisible"
			                     : stats.visibilitySource == ECS::VisibilitySource::AllObjects
			                         ? "Bypassed (all objects)"
			                         : "External candidates";
			ImGui::Text("Visibility: %s", source);
			ImGui::Text("Viewport: %u x %u | Sorting: %s", view.submission.width, view.submission.height,
			            stats.sortingEnabled ? "State + depth" : "Off");

			if (BeginStatsTable(context, "##RenderViewStats"))
			{
				DrawCountRow(context, "Scene objects", stats.sceneObjectCount);
				DrawCountRow(context, "Enabled objects", stats.enabledObjectCount);
				if (stats.visibilitySource == ECS::VisibilitySource::Query)
				{
					DrawCountRow(context, "Visibility query result", stats.candidateCount);
					DrawCountRow(context, "Culled objects", stats.culledObjectCount);
				}
				else if (stats.visibilitySource == ECS::VisibilitySource::External)
					DrawCountRow(context, "External candidates", stats.candidateCount);
				DrawCountRow(context, "Selected objects", stats.selectedObjectCount);
				DrawCountRow(context, "Waiting for mesh resources", stats.selectedObjectCount - stats.itemCount);
				DrawCountRow(context, "Queued objects", stats.itemCount);
				DrawCountRow(context, "Submitted objects (GPU)", view.submission.submittedObjects);
				DrawCountRow(context, "Scene draw calls", view.submission.drawCalls);
				DrawCountRow(context, "State changes", view.submission.stateChanges);
				ImGui::SetItemTooltip("Pipeline, mesh or texture changes between consecutive scene draws");
				DrawCountRow(context, "Debug draw calls", view.submission.debugDrawCalls);
				DrawCountRow(context, "Skipped by backend", view.submission.skippedObjects);
				DrawCountRow(context, "Transforms", stats.transformCount);
				DrawCountRow(context, "Hierarchy levels", stats.hierarchyDepth);
				DrawStatRow(context, "Render CPU (without UI / Present)", view.renderCpuMs);
				DrawStatRow(context, stats.usedJobSystem ? "Preparation CPU (parallel)" : "Preparation CPU (serial)",
				            stats.preparationMs);
				if (stats.visibilitySource == ECS::VisibilitySource::Query)
					DrawStatRow(context, "Visibility query CPU", stats.queryMs);
				if (stats.sortingEnabled) DrawStatRow(context, "Packet sorting CPU", view.submission.sortingMs);
				ImGui::EndTable();
			}
			if (view.submission.submittedObjects != 0)
			{
				ImGui::Text("Submitted depth: %.3f -> %.3f", view.submission.firstDepth, view.submission.lastDepth);
				ImGui::SetItemTooltip(
				    "First and last executed scene draw origins. Depth is sorted within each state group.");
			}
			ImGui::TextDisabled("Scene calls exclude ImGui and debug geometry. Counts are not smoothed.");
			if (stats.visibilitySource == ECS::VisibilitySource::Query && ImGui::TreeNode("Visibility result sample"))
			{
				ImGui::TextDisabled("First %u of %u entities returned by this camera query", stats.querySampleCount,
				                    stats.candidateCount);
				for (uint32_t index = 0; index < stats.querySampleCount; ++index)
					ImGui::Text("Entity %u", static_cast<uint32_t>(entt::to_integral(stats.querySample[index])));
				ImGui::TreePop();
			}
		}

		void DrawRenderPreparation(EditorContext& context)
		{
			auto& registryContext = context.world.GetRegistry().ctx();
			auto& settings = registryContext.emplace<ECS::RenderSettings>();

			ImGui::SeparatorText("Render preparation");
			ImGui::Checkbox("Use job system", &settings.useJobSystem);
			ImGui::SetItemTooltip(
			    "Run visibility checks and compute world and render matrices on the job system workers");
			bool cullingEnabled = !settings.submitAllObjects;
			if (ImGui::Checkbox("Culling enabled", &cullingEnabled)) settings.submitAllObjects = !cullingEnabled;
			ImGui::SetItemTooltip("Apply frustum and optional distance and occlusion culling. Off submits all enabled objects.");
			ImGui::Checkbox("Sort render packet", &settings.sortRenderItems);
			ImGui::SetItemTooltip("Group opaque draws by pipeline, mesh and texture, then sort each group near to far");
			ImGui::TextDisabled("Settings apply to all cameras on the next render.");

			ImGui::BeginDisabled(settings.submitAllObjects);
			ImGui::Checkbox("Distance culling", &settings.distanceCullingEnabled);
			ImGui::SetItemTooltip("Cull objects beyond the maximum distance from the camera after frustum culling");

			ImGui::BeginDisabled(!settings.distanceCullingEnabled);
			float maxDistance = settings.maxDrawDistance;
			if (ImGui::InputFloat("Max distance", &maxDistance) && std::isfinite(maxDistance) && maxDistance > 0.0f)
				settings.maxDrawDistance = maxDistance;
			ImGui::SetItemTooltip("Maximum distance in scene units");
			ImGui::EndDisabled();
			ImGui::Checkbox("Occlusion culling", &settings.occlusionCullingEnabled);
			ImGui::SetItemTooltip("Skip objects fully covered by marked opaque cubes");
			ImGui::EndDisabled();

			const auto* diagnostics = registryContext.find<ECS::RenderFrameStats>();
			if (diagnostics == nullptr || diagnostics->views.empty())
			{
				ImGui::TextDisabled("No camera statistics yet");
				return;
			}
			ImGui::TextDisabled("Last render frame: %llu", static_cast<unsigned long long>(diagnostics->frameNumber));
			bool hasSecondary = false;
			for (size_t index = 0; index < diagnostics->views.size(); ++index)
			{
				ImGui::PushID(static_cast<int>(index));
				DrawRenderView(context, diagnostics->views[index]);
				hasSecondary |= !diagnostics->views[index].isMain;
				ImGui::PopID();
			}
			if (!hasSecondary) ImGui::TextDisabled("No secondary window configured in assets/config/engine.json");
		}

		void DrawPhysicsSimulation(EditorContext& context)
		{
			auto& registryContext = context.world.GetRegistry().ctx();
			auto& settings = registryContext.emplace<ECS::PhysicsSettings>();

			ImGui::SeparatorText("Physics simulation");
			ImGui::Checkbox("Use job system##Physics", &settings.useJobSystem);
			ImGui::SetItemTooltip("Run Jolt physics jobs on the job system workers instead of the main thread");

			const auto* stats = registryContext.find<ECS::PhysicsStats>();
			if (stats == nullptr) return;

			if (BeginStatsTable(context, "##PhysicsSimulationStats"))
			{
				DrawStatRow(context, stats->usedJobSystem ? "Step time (parallel)" : "Step time (serial)",
				            stats->stepMs);
				DrawCountRow(context, "Bodies", stats->bodyCount);
				ImGui::EndTable();
			}
		}

		void DrawMovement(EditorContext& context)
		{
			auto& registryContext = context.world.GetRegistry().ctx();
			auto& settings = registryContext.emplace<ECS::MovementSettings>();

			ImGui::SeparatorText("Movement");
			ImGui::Checkbox("Use job system##Movement", &settings.useJobSystem);
			ImGui::SetItemTooltip("Update moving entities in parallel on the job system workers");

			const auto* stats = registryContext.find<ECS::MovementStats>();
			if (stats == nullptr) return;

			if (BeginStatsTable(context, "##MovementStats"))
			{
				DrawStatRow(context, stats->usedJobSystem ? "Update time (parallel)" : "Update time (serial)",
				            stats->updateMs);
				DrawCountRow(context, "Moving entities", stats->entityCount);
				ImGui::EndTable();
			}
		}

		void DrawResourceUploads(EditorContext& context)
		{
			if (context.renderer == nullptr) return;

			ImGui::SeparatorText("Resource uploads");
			bool enabled = context.renderer->IsTransferQueueEnabled();
			ImGui::BeginDisabled(!context.renderer->HasTransferQueue());
			if (ImGui::Checkbox("Use transfer queue", &enabled)) context.renderer->SetTransferQueueEnabled(enabled);
			ImGui::EndDisabled();
			ImGui::SetItemTooltip("Upload textures and meshes on the GPU copy queue from streaming workers instead of "
			                      "the main thread");
		}
	} // namespace

	void StatisticsPanel::Update(EditorContext& /*context*/)
	{
		const float deltaTime = ImGui::GetIO().DeltaTime;
		if (deltaTime <= 0.0f) return;

		m_frameTimesMs[m_nextSample] = deltaTime * 1000.0f;
		m_nextSample = (m_nextSample + 1) % kSampleCount;
		m_sampleCount = (eastl::min)(m_sampleCount + 1, kSampleCount);
	}

	void StatisticsPanel::Draw(EditorContext& context)
	{
		if (m_sampleCount == 0)
		{
			DrawEmptyState(context.GetMascot(EditorMascotPose::Sleep), "No statistics collected yet");
			return;
		}

		const EditorThemeColorsConfig& colors = *context.themeColors;
		m_sortedFrameTimesMs.assign(m_frameTimesMs.begin(), m_frameTimesMs.begin() + m_sampleCount);
		eastl::sort(m_sortedFrameTimesMs.begin(), m_sortedFrameTimesMs.end());

		const float averageMs = std::accumulate(m_sortedFrameTimesMs.begin(), m_sortedFrameTimesMs.end(), 0.0f) /
		                        static_cast<float>(m_sampleCount);
		const float lastMs = m_frameTimesMs[(m_nextSample + kSampleCount - 1) % kSampleCount];
		const float maxMs = m_sortedFrameTimesMs.back();
		const size_t firstSample = m_sampleCount < kSampleCount ? 0 : m_nextSample;

		if (ImGui::Button(NENE_ICON_REFRESH "##ResetStatistics")) Reset();
		ImGui::SetItemTooltip("Reset statistics");
		ImGui::SameLine();
		const float averageFps = averageMs > 0.0f ? 1000.0f / averageMs : 0.0f;
		const std::string summary = std::format("Last {} frames, {:.0f} FPS on average", m_sampleCount, averageFps);
		StatusText(colors, EditorStatusKind::Muted, summary.c_str());

		ImGui::PushStyleColor(ImGuiCol_PlotLines, colors.accent);
		ImGui::PlotLines("##FrameTimes", m_frameTimesMs.data(), static_cast<int>(m_sampleCount),
		                 static_cast<int>(firstSample), nullptr, 0.0f, (eastl::max)(maxMs, kMinPlotScaleMs),
		                 ImVec2(-FLT_MIN, ScaledSize(kPlotHeight)));
		ImGui::PopStyleColor();

		if (BeginStatsTable(context, "##FrameTimeStats"))
		{
			DrawStatRow(context, "Last frame", lastMs);
			DrawStatRow(context, "Average", averageMs);
			DrawStatRow(context, "Median", Percentile(m_sortedFrameTimesMs, 0.5f));
			DrawStatRow(context, "95th percentile", Percentile(m_sortedFrameTimesMs, 0.95f));
			DrawStatRow(context, "99th percentile", Percentile(m_sortedFrameTimesMs, 0.99f));
			DrawStatRow(context, "Max", maxMs);
			ImGui::EndTable();
		}

		DrawRenderPreparation(context);
		DrawPhysicsSimulation(context);
		DrawMovement(context);
		DrawResourceUploads(context);
	}

	void StatisticsPanel::Reset()
	{
		m_nextSample = 0;
		m_sampleCount = 0;
	}

} // namespace NeneEngine
