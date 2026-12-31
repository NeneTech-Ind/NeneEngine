// DemoScene.h

#pragma once

#include <cstdint>
#include <filesystem>

namespace NeneEngine
{
	class ResourceLoadQueue;

	namespace ECS
	{
		class World;
	}
}

namespace NeneEngine::DemoScene
{

	std::filesystem::path GetDefaultScenePath();

	void Create(ECS::World& world, uint32_t width, uint32_t height);
	void LoadOrCreate(ECS::World& world, ResourceLoadQueue& loads, uint32_t width, uint32_t height);

} // namespace NeneEngine::DemoScene
