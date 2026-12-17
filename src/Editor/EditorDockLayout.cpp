// EditorDockLayout.cpp

#include "EditorDockLayout.h"

#include "Editor/Theme/EditorThemeConfig.h"
#include "Editor/Theme/EditorWidgets.h"

#include <EASTL/algorithm.h>
#include <cmath>
#include <imgui_internal.h>

namespace NeneEngine
{
	namespace
	{
		constexpr const char* kDockSpaceName = "EditorMainDockSpace";
		constexpr const char* kDockHostName = "##EditorDockHost";
		constexpr ImGuiWindowFlags kDockHostFlags =
		    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
		    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus |
		    ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings;
		constexpr float kLeftDockRatio = 0.2f;
		constexpr float kRightDockRatio = 0.25f;
		constexpr float kMaxSideDockRatio = 0.35f;
		constexpr float kMinSideDockWidth = 234.0f;
		constexpr float kBottomDockRatio = 0.25f;

		constexpr int kCornerMaskSegments = 8;

		void FillCornerMask(ImDrawList* drawList, const ImVec2& corner, float directionX, float directionY,
		                    float radius, ImU32 color)
		{
			const ImVec2 center(corner.x + directionX * radius, corner.y + directionY * radius);
			drawList->PathLineTo(corner);
			for (int segment = 0; segment <= kCornerMaskSegments; ++segment)
			{
				const float angle = IM_PI * 0.5f * static_cast<float>(segment) / kCornerMaskSegments;
				drawList->PathLineTo(ImVec2(center.x - directionX * radius * std::cos(angle),
				                            center.y - directionY * radius * std::sin(angle)));
			}
			drawList->PathFillConcave(color);
		}
	}

	ImVec2 EditorDockLayout::ComputeSize()
	{
		const ImVec2 workSize = ImGui::GetMainViewport()->WorkSize;
		const float margin = ImGui::GetStyle().DockingSeparatorSize;
		return ImVec2((eastl::max)(1.0f, workSize.x - margin * 2.0f), (eastl::max)(1.0f, workSize.y - margin * 2.0f));
	}

	void EditorDockLayout::Reset(std::span<const Panel> panels)
	{
		const ImGuiID dockSpaceId = ImHashStr(kDockSpaceName);
		ImGui::DockBuilderRemoveNode(dockSpaceId);
		BuildDefaultLayout(dockSpaceId, ComputeSize(), panels);
	}

	void EditorDockLayout::Draw(std::span<const Panel> panels, bool keepAliveOnly, const ImVec4& background)
	{
		const ImGuiID dockSpaceId = ImHashStr(kDockSpaceName);
		ImGuiViewport* viewport = ImGui::GetMainViewport();
		const float margin = ImGui::GetStyle().DockingSeparatorSize;

		if (!m_initialized &&
		    eastl::none_of(panels.begin(), panels.end(), [](const Panel& entry)
		                 { return ImGui::FindWindowSettingsByID(ImHashStr(entry.windowTitle)) != nullptr; }))
			ImGui::DockBuilderRemoveNode(dockSpaceId);

		if (ImGui::DockBuilderGetNode(dockSpaceId) == nullptr)
			BuildDefaultLayout(dockSpaceId, ComputeSize(), panels);
		else if (!m_initialized)
		{
			for (const auto& entry : panels)
			{
				if (ImGui::FindWindowSettingsByID(ImHashStr(entry.windowTitle)) != nullptr) continue;
				const auto* centralNode = ImGui::DockBuilderGetCentralNode(dockSpaceId);
				ImGuiID nodeId = centralNode != nullptr ? centralNode->ID : dockSpaceId;
				for (const auto& other : panels)
				{
					if (other.slot != entry.slot) continue;
					if (const auto* settings = ImGui::FindWindowSettingsByID(ImHashStr(other.windowTitle));
					    settings && settings->DockId)
					{
						nodeId = settings->DockId;
						break;
					}
				}
				ImGui::DockBuilderDockWindow(entry.windowTitle, nodeId);
			}
			ImGui::DockBuilderFinish(dockSpaceId);
		}
		m_initialized = true;

		const ImVec2 workMax(viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y);
		ImGui::GetBackgroundDrawList(viewport)->AddRectFilled(
		    viewport->WorkPos, workMax, ImGui::GetColorU32(background));

		if (keepAliveOnly)
		{
			ImGui::DockSpace(dockSpaceId, ImVec2(), ImGuiDockNodeFlags_KeepAliveOnly);
			return;
		}

		ImGui::SetNextWindowPos(viewport->WorkPos);
		ImGui::SetNextWindowSize(viewport->WorkSize);
		ImGui::SetNextWindowViewport(viewport->ID);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(margin, margin));
		ImGui::Begin(kDockHostName, nullptr, kDockHostFlags);
		ImGui::PopStyleVar(3);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(0, 0, 0, 0));
		ImGui::DockSpace(dockSpaceId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);
		ImGui::PopStyleColor(2);
		ImGui::End();
	}

	void EditorDockLayout::BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size,
	                                         std::span<const Panel> panels)
	{
		ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(dockSpaceId, size);

		ImGuiID centerId = dockSpaceId;
		const float sideDockWidth = ScaledSize(kMinSideDockWidth);
		const float leftRatio = eastl::clamp(sideDockWidth / size.x, kLeftDockRatio, kMaxSideDockRatio);
		const ImGuiID leftId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, leftRatio, nullptr, &centerId);
		const float remainingWidth = size.x * (1.0f - leftRatio);
		const float rightRatio = eastl::clamp(sideDockWidth / remainingWidth, kRightDockRatio, kMaxSideDockRatio);
		const ImGuiID rightId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, rightRatio, nullptr, &centerId);
		const ImGuiID bottomId =
		    ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, kBottomDockRatio, nullptr, &centerId);

		for (const auto& entry : panels)
		{
			ImGuiID nodeId = centerId;
			switch (entry.slot)
			{
			case EditorDockSlot::Left:
				nodeId = leftId;
				break;
			case EditorDockSlot::Right:
				nodeId = rightId;
				break;
			case EditorDockSlot::Bottom:
				nodeId = bottomId;
				break;
			case EditorDockSlot::Center:
				break;
			}

			ImGui::DockBuilderDockWindow(entry.windowTitle, nodeId);
		}

		ImGui::DockBuilderFinish(dockSpaceId);

		const auto firstLeftPanel =
		    eastl::find_if(panels.begin(), panels.end(), [](const Panel& entry)
		                 { return entry.isOpen && entry.slot == EditorDockSlot::Left; });
		if (ImGuiDockNode* leftNode = ImGui::DockBuilderGetNode(leftId);
		    leftNode != nullptr && firstLeftPanel != panels.end())
			leftNode->SelectedTabId = ImHashStr("#TAB", 0, ImHashStr(firstLeftPanel->windowTitle));
	}

	bool EditorDockLayout::BeginStatusBar(const char* windowTitle, ImGuiWindowFlags flags)
	{
		return ImGui::BeginViewportSideBar(windowTitle, ImGui::GetMainViewport(), ImGuiDir_Down,
		                                  ImGui::GetFrameHeight(), flags);
	}

	bool EditorDockLayout::IsVisibleTab(const char* windowTitle)
	{
		const ImGuiWindow* window = ImGui::FindWindowByName(windowTitle);
		return window && window->DockNode && window->DockNode->VisibleWindow == window;
	}

	void EditorDockLayout::DrawPanelCorners(const EditorThemeColorsConfig& colors, float baseBorderSize, float dpiScale)
	{
		const ImGuiWindow* window = ImGui::GetCurrentWindow();
		const float radius = ImGui::GetStyle().WindowRounding;
		if (!window->DockIsActive || window->DockNode == nullptr || radius <= 0.0f) return;

		const ImRect rect = window->DockNode->Rect();
		const ImU32 color = ImGui::GetColorU32(colors.backgroundSunken);
		ImDrawList* drawList = window->DrawList;
		drawList->PushClipRect(rect.Min, rect.Max, false);
		FillCornerMask(drawList, rect.Min, 1.0f, 1.0f, radius, color);
		FillCornerMask(drawList, ImVec2(rect.Max.x, rect.Min.y), -1.0f, 1.0f, radius, color);
		FillCornerMask(drawList, ImVec2(rect.Min.x, rect.Max.y), 1.0f, -1.0f, radius, color);
		FillCornerMask(drawList, rect.Max, -1.0f, -1.0f, radius, color);

		const float borderSize =
		    baseBorderSize > 0.0f ? (eastl::max)(1.0f, std::trunc(baseBorderSize * dpiScale)) : 0.0f;
		if (borderSize > 0.0f)
		{
			const bool isFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
			const ImVec4& borderColor = isFocused ? colors.accentPlay : colors.border;
			const float inset = borderSize * 0.5f;
			drawList->AddRect(ImVec2(rect.Min.x + inset, rect.Min.y + inset),
			                  ImVec2(rect.Max.x - inset, rect.Max.y - inset), ImGui::GetColorU32(borderColor), radius,
			                  0, borderSize);
		}
		drawList->PopClipRect();
	}

} // namespace NeneEngine
