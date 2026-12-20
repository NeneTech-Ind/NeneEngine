// EditorTitleBar.cpp

#include "EditorTitleBar.h"

#include "Editor/Theme/EditorThemeConfig.h"

#include <EASTL/algorithm.h>
#include <cmath>

namespace NeneEngine
{
	namespace
	{
		constexpr float kWindowButtonAspect = 1.4f;
		constexpr float kWindowButtonGlyphScale = 0.3f;
		constexpr float kWindowButtonRestoreOffset = 0.4f;
		constexpr ImVec4 kWindowCloseGlyphHovered{1.0f, 1.0f, 1.0f, 1.0f};

		enum class WindowButton
		{
			Minimize,
			Maximize,
			Close,
			Count
		};
	} // namespace

	void EditorTitleBar::SetFrameBounds(const ImVec2& min, const ImVec2& max)
	{
		m_bounds = {min, max};
		m_interactiveRects.clear();
	}

	void EditorTitleBar::SetMaximizeButtonBounds(const ImVec2& min, const ImVec2& max)
	{
		m_maximizeButtonBounds = {min, max};
	}

	void EditorTitleBar::AddMenuRange(float startX, float endX)
	{
		AddInteractiveRect(ImVec2(startX, m_bounds.min.y), ImVec2(endX, m_bounds.max.y));
	}

	void EditorTitleBar::DrawTopBorder(const EditorThemeColorsConfig& colors, float dpiScale) const
	{
		const float borderThickness = (eastl::max)(1.0f, std::floor(dpiScale));
		ImGui::GetForegroundDrawList()->AddRectFilled(
		    m_bounds.min, ImVec2(m_bounds.max.x, m_bounds.min.y + borderThickness), ImGui::GetColorU32(colors.border));
	}

	void EditorTitleBar::DrawWindowButtons(IWindow& window, const EditorThemeColorsConfig& colors, float dpiScale)
	{
		const float height = m_bounds.max.y - m_bounds.min.y;
		const float width = std::floor(height * kWindowButtonAspect);
		const float halfGlyph = std::floor(height * kWindowButtonGlyphScale * 0.5f);
		const float thickness = (eastl::max)(1.0f, std::floor(dpiScale));
		const bool isMaximized = window.IsWindowMaximized();
		ImDrawList* drawList = ImGui::GetWindowDrawList();

		constexpr int buttonCount = static_cast<int>(WindowButton::Count);
		const ImVec2 buttonsMin(m_bounds.max.x - width * buttonCount, m_bounds.min.y);
		AddInteractiveRect(buttonsMin, m_bounds.max);

		for (int index = 0; index < buttonCount; ++index)
		{
			const auto button = static_cast<WindowButton>(index);
			const ImVec2 buttonMin(buttonsMin.x + width * index, buttonsMin.y);
			const ImVec2 buttonMax(buttonMin.x + width, m_bounds.max.y);

			ImGui::SetCursorScreenPos(buttonMin);
			ImGui::PushID(index);
			const bool isClicked = ImGui::InvisibleButton("##WindowButton", ImVec2(width, height));
			ImGui::PopID();
			const bool isMaximizeButton = button == WindowButton::Maximize;
			if (isMaximizeButton) SetMaximizeButtonBounds(buttonMin, buttonMax);
			const bool isHovered = ImGui::IsItemHovered() || (isMaximizeButton && window.IsMaximizeButtonHovered());
			const bool isHeld = ImGui::IsItemActive() || (isMaximizeButton && window.IsMaximizeButtonPressed());

			const bool isHighlighted = isHovered || isHeld;
			const bool isCloseHighlighted = button == WindowButton::Close && isHighlighted;
			if (isCloseHighlighted)
				drawList->AddRectFilled(buttonMin, buttonMax, ImGui::GetColorU32(colors.danger));
			else if (isHighlighted)
				drawList->AddRectFilled(buttonMin, buttonMax,
				                        ImGui::GetColorU32(isHeld ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered));

			const ImU32 glyphColor = ImGui::GetColorU32(isCloseHighlighted ? kWindowCloseGlyphHovered : colors.text);
			const ImVec2 center(std::floor((buttonMin.x + buttonMax.x) * 0.5f) + 0.5f,
			                    std::floor((buttonMin.y + buttonMax.y) * 0.5f) + 0.5f);
			const ImVec2 glyphMin(center.x - halfGlyph, center.y - halfGlyph);
			const ImVec2 glyphMax(center.x + halfGlyph, center.y + halfGlyph);

			switch (button)
			{
			case WindowButton::Minimize:
				drawList->AddLine(ImVec2(glyphMin.x, center.y), ImVec2(glyphMax.x, center.y), glyphColor, thickness);
				if (isClicked) window.Minimize();
				break;

			case WindowButton::Maximize:
				if (isMaximized)
				{
					const float offset = std::floor(halfGlyph * kWindowButtonRestoreOffset);
					drawList->AddRect(ImVec2(glyphMin.x, glyphMin.y + offset), ImVec2(glyphMax.x - offset, glyphMax.y),
					                  glyphColor, 0.0f, 0, thickness);
					drawList->PathLineTo(ImVec2(glyphMin.x + offset, glyphMin.y + offset));
					drawList->PathLineTo(ImVec2(glyphMin.x + offset, glyphMin.y));
					drawList->PathLineTo(ImVec2(glyphMax.x, glyphMin.y));
					drawList->PathLineTo(ImVec2(glyphMax.x, glyphMax.y - offset));
					drawList->PathLineTo(ImVec2(glyphMax.x - offset, glyphMax.y - offset));
					drawList->PathStroke(glyphColor, 0, thickness);
				}
				else
				{
					drawList->AddRect(glyphMin, glyphMax, glyphColor, 0.0f, 0, thickness);
				}
				if (isClicked) window.ToggleMaximize();
				break;

			case WindowButton::Close:
				drawList->AddLine(glyphMin, glyphMax, glyphColor, thickness);
				drawList->AddLine(ImVec2(glyphMin.x, glyphMax.y), ImVec2(glyphMax.x, glyphMin.y), glyphColor, thickness);
				if (isClicked) window.RequestClose();
				break;

			default:
				break;
			}
		}
	}

	void EditorTitleBar::AddInteractiveRect(const ImVec2& min, const ImVec2& max)
	{
		m_interactiveRects.push_back({min, max});
	}

	WindowHitArea EditorTitleBar::HitTest(int32_t x, int32_t y) const
	{
		const ImVec2 point(static_cast<float>(x), static_cast<float>(y));
		const auto contains = [&point](const Rect& rect)
		{ return point.x >= rect.min.x && point.x < rect.max.x && point.y >= rect.min.y && point.y < rect.max.y; };

		if (!contains(m_bounds)) return WindowHitArea::Client;
		if (contains(m_maximizeButtonBounds)) return WindowHitArea::MaximizeButton;
		for (const Rect& rect : m_interactiveRects)
		{
			if (contains(rect)) return WindowHitArea::Client;
		}

		return WindowHitArea::Caption;
	}
} // namespace NeneEngine
