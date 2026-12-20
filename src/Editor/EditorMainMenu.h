// EditorMainMenu.h

#pragma once

#include "Editor/EditorUnsavedSceneFlow.h"

#include <EASTL/functional.h>

namespace NeneEngine
{
	class EditorPanelState;
	class EditorScriptReloadFlow;
	class EditorThemeService;
	class EditorTitleBar;
	class GameStateMachine;
	class IWindow;
	struct EditorContext;
	enum class EditorThemeVariant;

	struct EditorMainMenuContext
	{
		const EditorContext& editor;
		EditorPanelState& panels;
		const EditorThemeService& theme;
		EditorTitleBar& titleBar;
		IWindow* window;
		GameStateMachine& gameStates;
		const EditorScriptReloadFlow& scriptReload;
	};

	struct EditorMainMenuActions
	{
		eastl::function<void(bool saveAs)> saveScene;
		eastl::function<void(EditorUnsavedSceneFlow::SceneAction)> requestSceneAction;
		eastl::function<void()> reloadScripts;
		eastl::function<void()> commitPendingEdits;
		eastl::function<void()> togglePlayConsole;
		eastl::function<void(EditorThemeVariant)> setTheme;
		eastl::function<void()> resetLayout;
		eastl::function<void()> openAbout;
		eastl::function<void()> togglePlayMode;
	};

	void DrawEditorMainMenu(const EditorMainMenuContext& menu, const EditorMainMenuActions& actions);
} // namespace NeneEngine
