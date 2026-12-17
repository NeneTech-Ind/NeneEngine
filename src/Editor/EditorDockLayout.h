// EditorDockLayout.h

#pragma once

#include "Editor/IEditorPanel.h"

#include <span>

namespace NeneEngine
{
	struct EditorThemeColorsConfig;

	class EditorDockLayout final
	{
	  public:
		struct Panel
		{
			const char* windowTitle;
			EditorDockSlot slot;
			bool isOpen;
		};

		void Draw(std::span<const Panel> panels, bool keepAliveOnly, const ImVec4& background);
		void Reset(std::span<const Panel> panels);
		void Clear() { m_initialized = false; }

		[[nodiscard]] static ImVec2 ComputeSize();
		[[nodiscard]] static bool BeginStatusBar(const char* windowTitle, ImGuiWindowFlags flags);
		[[nodiscard]] static bool IsVisibleTab(const char* windowTitle);
		static void DrawPanelCorners(const EditorThemeColorsConfig& colors, float baseBorderSize, float dpiScale);

	  private:
		static void BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size, std::span<const Panel> panels);

		bool m_initialized = false;
	};
} // namespace NeneEngine
