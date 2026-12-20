// EditorFocusedPlayView.h

#pragma once

namespace NeneEngine
{
	struct EditorContext;
	class EditorPanelState;

	void DrawEditorFocusedPlayView(EditorContext& context, EditorPanelState& panels);
	void FocusEditorPlayViewport();
	void FocusEditorPlayConsole();
} // namespace NeneEngine
