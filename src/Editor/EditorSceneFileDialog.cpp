// EditorSceneFileDialog.cpp

#include "EditorSceneFileDialog.h"

#include "Core/PathResolver.h"

#include <Windows.h>
#include <commdlg.h>

#include <iterator>
#include <string>

namespace NeneEngine
{
	namespace
	{
		std::filesystem::path ChooseSceneFile(bool save, const std::filesystem::path& currentPath)
		{
			wchar_t buffer[32768]{};
			const auto initial = currentPath.empty() ? std::wstring(L"scene.json") : currentPath.wstring();
			wcsncpy_s(buffer, initial.c_str(), _TRUNCATE);
			const auto directory = ResolveFromExecutionRoots("assets/scenes").wstring();
			OPENFILENAMEW dialog{};
			dialog.lStructSize = sizeof(dialog);
			dialog.hwndOwner = GetActiveWindow();
			dialog.lpstrFile = buffer;
			dialog.nMaxFile = static_cast<DWORD>(std::size(buffer));
			dialog.lpstrFilter = L"Scene JSON (*.json)\0*.json\0All files (*.*)\0*.*\0";
			dialog.lpstrDefExt = L"json";
			dialog.lpstrInitialDir = directory.c_str();
			dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
			if (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) return std::filesystem::path(buffer);
			return {};
		}
	} // namespace

	std::filesystem::path ChooseSceneFileToOpen(const std::filesystem::path& currentPath)
	{
		return ChooseSceneFile(false, currentPath);
	}

	std::filesystem::path ChooseSceneFileToSave(const std::filesystem::path& currentPath)
	{
		return ChooseSceneFile(true, currentPath);
	}
} // namespace NeneEngine
