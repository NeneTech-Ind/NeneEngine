// EditorTitleBar.h

#pragma once

#include "Platform/IWindow.h"

#include <EASTL/vector.h>
#include <imgui.h>

namespace NeneEngine
{
	struct EditorThemeColorsConfig;

	class EditorTitleBar final
	{
	  public:
		void SetFrameBounds(const ImVec2& min, const ImVec2& max);
		void SetMaximizeButtonBounds(const ImVec2& min, const ImVec2& max);
		void AddInteractiveRect(const ImVec2& min, const ImVec2& max);
		void AddMenuRange(float startX, float endX);

		void DrawTopBorder(const EditorThemeColorsConfig& colors, float dpiScale) const;
		void DrawWindowButtons(IWindow& window, const EditorThemeColorsConfig& colors, float dpiScale);
		[[nodiscard]] WindowHitArea HitTest(int32_t x, int32_t y) const;

	  private:
		struct Rect
		{
			ImVec2 min;
			ImVec2 max;
		};

		Rect m_bounds{};
		Rect m_maximizeButtonBounds{};
		eastl::vector<Rect> m_interactiveRects;
	};
} // namespace NeneEngine
