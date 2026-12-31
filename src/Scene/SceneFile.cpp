// SceneFile.cpp

#include "Scene/SceneSerializer.h"
#include "Core/Profiler.h"

#include <Windows.h>
#include <fstream>
#include <stdexcept>

namespace NeneEngine
{
	void SceneSerializer::SaveToFile(const ECS::World& world, const std::filesystem::path& path)
	{
		const std::string serializedScene = Serialize(world).dump(4);

		std::filesystem::path tempPath = path;
		tempPath += ".tmp";
		{
			std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
			if (!file.is_open())
				throw std::runtime_error("Failed to open scene file for writing: " + tempPath.string());

			file << serializedScene;
			file.flush();
			if (!file) throw std::runtime_error("Failed to write scene file: " + tempPath.string());
		}

		std::error_code errorCode;
		if (!MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		{
			std::filesystem::remove(tempPath, errorCode);
			throw std::runtime_error("Failed to replace scene file: " + path.string());
		}
	}

	void SceneSerializer::LoadFromFile(const std::filesystem::path& path, ECS::World& world, bool preserveCameras)
	{
		Deserialize(ReadFromFile(path), world, preserveCameras);
	}

	nlohmann::json SceneSerializer::ReadFromFile(const std::filesystem::path& path)
	{
		NENE_PROFILE_SCOPE("Scene File Load");
		std::ifstream file(path);
		if (!file.is_open()) throw std::runtime_error("Failed to open scene file for reading: " + path.string());

		nlohmann::json sceneJson;
		file >> sceneJson;
		return sceneJson;
	}

} // namespace NeneEngine
