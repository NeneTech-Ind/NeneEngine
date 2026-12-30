#pragma once

#include <EASTL/span.h>

namespace NeneEngine
{
	namespace ECS
	{
		class World;
	}

	class IRenderAdapter;
	class ResourceLoadQueue;

	void RunDemoBootstrap(ECS::World& world, eastl::span<IRenderAdapter* const> renderers, ResourceLoadQueue& loads);
} // namespace NeneEngine
