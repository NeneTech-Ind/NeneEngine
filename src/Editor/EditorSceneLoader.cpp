// EditorSceneLoader.cpp

#include "Editor/EditorSceneLoader.h"

#include "Core/ResourceLoadQueue.h"
#include "Scene/SceneSerializer.h"

#include <utility>

namespace NeneEngine
{
	void EditorSceneLoader::Request(ResourceLoadQueue& queue, const std::filesystem::path& path, const ECS::World& world,
	                                ReadyCallback onReady, ErrorCallback onError)
	{
		m_currentRequest = eastl::make_shared<RequestIdentity>();
		const RequestToken token = m_currentRequest;
		auto cameras = SceneSerializer::CaptureCameras(world);
		const auto fail = [token, onError = std::move(onError)](const std::string& error)
		{
			if (!token.expired()) onError(error);
		};

		if (!queue.Request(
		        path.generic_string(),
		        [token, path, cameras = std::move(cameras), onReady = std::move(onReady)]()
		            -> ResourceLoadQueue::Completion
		        {
			        auto scene = SceneSerializer::Prepare(SceneSerializer::ReadFromFile(path), cameras);
			        return [token, scene = std::move(scene), onReady]() mutable
			        {
				        if (!token.expired()) onReady(token, std::move(scene));
			        };
		        },
		        fail, JobPriority::High))
			fail("Resource loader is stopping");
	}

	void EditorSceneLoader::Invalidate()
	{
		m_currentRequest.reset();
	}
} // namespace NeneEngine
