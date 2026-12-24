// EditorPanelState.h

#pragma once

#include "Editor/IEditorPanel.h"

#include <EASTL/string.h>
#include <EASTL/unique_ptr.h>
#include <EASTL/vector.h>
#include <span>

namespace NeneEngine
{
	class EditorPanelState final
	{
	  public:
		struct Entry
		{
			Entry(eastl::unique_ptr<IEditorPanel> panel, bool openByDefault);

			void OpenAndFocus();
			void SetFocusRequested(bool requested) { m_focusRequested = requested; }
			[[nodiscard]] bool ConsumeFocusRequest();
			[[nodiscard]] bool UpdateDrawn(bool drew);

			eastl::unique_ptr<IEditorPanel> panel;
			eastl::string windowTitle;
			bool isOpen;

		  private:
			friend class EditorPanelState;
			bool m_openByDefault;
			bool m_focusRequested = false;
			bool m_wasDrawn = false;
		};

		void Add(eastl::unique_ptr<IEditorPanel> panel, bool openByDefault = true);
		[[nodiscard]] std::span<Entry> Entries() { return {m_entries.data(), m_entries.size()}; }
		[[nodiscard]] std::span<const Entry> Entries() const { return {m_entries.data(), m_entries.size()}; }

		[[nodiscard]] bool IsSidebarVisible(EditorDockSlot slot) const;
		void SetSidebarVisible(EditorDockSlot slot, bool visible);
		[[nodiscard]] bool IsVisible(const Entry& entry) const;
		void TogglePanel(Entry& entry);
		void ResetWorkspace();

		[[nodiscard]] bool IsPlayViewportFocused() const { return m_focusPlayViewport; }
		void SetPlayViewportFocused(bool focused) { m_focusPlayViewport = focused; }
		[[nodiscard]] bool IsPlayConsoleVisible() const { return m_showPlayConsole; }
		void SetPlayConsoleVisible(bool visible) { m_showPlayConsole = visible; }
		void ResetPlayFocus();
		void Clear();

	  private:
		eastl::vector<Entry> m_entries;
		bool m_showLeftDock = true;
		bool m_showRightDock = true;
		bool m_focusPlayViewport = false;
		bool m_showPlayConsole = false;
	};
} // namespace NeneEngine
