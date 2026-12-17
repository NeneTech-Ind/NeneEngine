// EditorDockLayout.h

#pragma once

#include "Editor/IEditorPanel.h"

#include <span>

namespace NeneEngine
{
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

	  private:
		static void BuildDefaultLayout(ImGuiID dockSpaceId, const ImVec2& size, std::span<const Panel> panels);

		bool m_initialized = false;
	};
} // namespace NeneEngine
