#pragma once

#include "ECS/Entity.h"

#include <EASTL/shared_ptr.h>
#include <EASTL/span.h>
#include <string_view>

namespace NeneEngine
{
	class ResourceLoadQueue;
	namespace ECS
	{
		class World;
	}

	class RuntimeLevelLoader final
	{
	  public:
		RuntimeLevelLoader(ECS::World& world, ResourceLoadQueue& loads) : m_world(world), m_loads(loads) {}
		RuntimeLevelLoader(const RuntimeLevelLoader&) = delete;
		RuntimeLevelLoader& operator=(const RuntimeLevelLoader&) = delete;

		void BeginPlay();
		void EndPlay();
		[[nodiscard]] bool Request(std::string_view path, eastl::span<const ECS::Entity> windowCameras);

	  private:
		struct PlaySession
		{
			bool loading = false;
		};

		ECS::World& m_world;
		ResourceLoadQueue& m_loads;
		eastl::shared_ptr<PlaySession> m_session;
	};
}
