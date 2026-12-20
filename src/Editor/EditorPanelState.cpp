// EditorPanelState.cpp

#include "Editor/EditorPanelState.h"

#include <utility>

namespace NeneEngine
{
	EditorPanelState::Entry::Entry(eastl::unique_ptr<IEditorPanel> panel, bool openByDefault)
	    : panel(std::move(panel)),
	      windowTitle(eastl::string(this->panel->GetIcon()) + " " + this->panel->GetTitle() + "###" +
	                  this->panel->GetName()),
	      isOpen(openByDefault), m_openByDefault(openByDefault)
	{
	}

	void EditorPanelState::Entry::OpenAndFocus()
	{
		isOpen = true;
		m_focusRequested = true;
	}

	bool EditorPanelState::Entry::ConsumeFocusRequest()
	{
		return std::exchange(m_focusRequested, false);
	}

	bool EditorPanelState::Entry::UpdateDrawn(bool drew)
	{
		const bool isDrawn = drew && isOpen;
		const bool commitEdits = !isDrawn && (drew || m_wasDrawn);
		m_wasDrawn = isDrawn;
		return commitEdits;
	}

	void EditorPanelState::Add(eastl::unique_ptr<IEditorPanel> panel, bool openByDefault)
	{
		m_entries.emplace_back(std::move(panel), openByDefault);
	}

	bool EditorPanelState::IsSidebarVisible(EditorDockSlot slot) const
	{
		if (slot == EditorDockSlot::Left) return m_showLeftDock;
		if (slot == EditorDockSlot::Right) return m_showRightDock;
		return true;
	}

	void EditorPanelState::SetSidebarVisible(EditorDockSlot slot, bool visible)
	{
		if (slot == EditorDockSlot::Left) m_showLeftDock = visible;
		if (slot == EditorDockSlot::Right) m_showRightDock = visible;
	}

	bool EditorPanelState::IsVisible(const Entry& entry) const
	{
		return entry.isOpen && IsSidebarVisible(entry.panel->GetDefaultDockSlot());
	}

	void EditorPanelState::TogglePanel(Entry& entry)
	{
		if (IsVisible(entry))
		{
			entry.isOpen = false;
			return;
		}

		const auto slot = entry.panel->GetDefaultDockSlot();
		if (!IsSidebarVisible(slot))
		{
			SetSidebarVisible(slot, true);
			for (auto& peer : m_entries)
				if (peer.panel->GetDefaultDockSlot() == slot) peer.SetFocusRequested(false);
		}
		entry.OpenAndFocus();
	}

	void EditorPanelState::ResetWorkspace()
	{
		m_showLeftDock = true;
		m_showRightDock = true;
		for (auto& entry : m_entries)
		{
			entry.isOpen = entry.m_openByDefault;
			entry.SetFocusRequested(false);
		}
	}

	void EditorPanelState::ResetPlayFocus()
	{
		m_focusPlayViewport = false;
		m_showPlayConsole = false;
	}

	void EditorPanelState::Clear()
	{
		m_entries.clear();
		ResetWorkspace();
		ResetPlayFocus();
	}
} // namespace NeneEngine
