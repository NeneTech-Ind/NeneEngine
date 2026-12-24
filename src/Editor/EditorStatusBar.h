// EditorStatusBar.h

#pragma once

#include <EASTL/functional.h>
#include <string>

namespace NeneEngine
{
	struct EditorStatus;
	struct EditorThemeColorsConfig;

	struct EditorStatusBarContext
	{
		EditorStatus& editorStatus;
		const EditorStatus& scriptStatus;
		const EditorThemeColorsConfig& colors;
		std::string sceneName;
		std::string scenePath;
		double now;
		bool isSceneDirty;
		bool isPlaying;
		bool isSceneLoading;
	};

	struct EditorStatusBarActions
	{
		eastl::function<void()> openConsole;
		eastl::function<void(const std::string&)> revealAsset;
		eastl::function<void()> reloadScripts;
	};

	void DrawEditorStatusBar(const EditorStatusBarContext& bar, const EditorStatusBarActions& actions);
} // namespace NeneEngine
