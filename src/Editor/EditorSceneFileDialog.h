// EditorSceneFileDialog.h

#pragma once

#include <filesystem>

namespace NeneEngine
{
	[[nodiscard]] std::filesystem::path ChooseSceneFileToOpen(const std::filesystem::path& currentPath);
	[[nodiscard]] std::filesystem::path ChooseSceneFileToSave(const std::filesystem::path& currentPath);
} // namespace NeneEngine
