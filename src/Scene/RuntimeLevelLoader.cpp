#include "Scene/RuntimeLevelLoader.h"

#include "Core/NeneLogger.h"
#include "Core/PathResolver.h"
#include "Core/ResourceLoadQueue.h"
#include "ECS/Components/CameraComponent.h"
#include "ECS/World.h"
#include "Scene/SceneSerializer.h"

#include <EASTL/algorithm.h>
#include <stdexcept>

namespace NeneEngine
{
	namespace
	{
		std::filesystem::path ResolveLevelPath(std::string_view path)
		{
			const auto relative = PathFromUtf8(path);
			if (relative.has_root_path() || !relative.has_filename())
				throw std::runtime_error("Expected a path relative to assets/scenes");
			const auto directory = ResolveFromExecutionRoots("assets/scenes");
			if (directory.empty()) throw std::runtime_error("Could not find the assets/scenes directory");
			const auto root = std::filesystem::canonical(directory);
			const auto resolved = std::filesystem::canonical(root / relative);
			const auto withinRoot = resolved.lexically_relative(root);
			if (withinRoot.empty() || withinRoot == "." || withinRoot.has_root_path() || *withinRoot.begin() == "..")
				throw std::runtime_error("Level path leaves the assets/scenes directory");
			return resolved;
		}
	}

	void RuntimeLevelLoader::BeginPlay()
	{
		m_session = eastl::make_shared<PlaySession>();
	}

	void RuntimeLevelLoader::EndPlay()
	{
		m_session.reset();
	}

	bool RuntimeLevelLoader::Request(std::string_view path, eastl::span<const ECS::Entity> windowCameras)
	{
		if (!m_session || m_session->loading || path.empty() || path.find('\0') != std::string_view::npos) return false;

		auto cameras = SceneSerializer::CaptureCameras(m_world);
		eastl::erase_if(cameras, [windowCameras](const SceneCamera& camera)
		                { return eastl::find(windowCameras.begin(), windowCameras.end(), camera.entity) == windowCameras.end(); });
		const eastl::weak_ptr<PlaySession> session = m_session;
		const std::string levelPath(path);
		m_session->loading = m_loads.Request(
		    "Runtime Level Load",
		    [session, world = &m_world, levelPath, cameras = std::move(cameras)]() -> ResourceLoadQueue::Completion
		    {
			    auto scene = SceneSerializer::Prepare(SceneSerializer::ReadFromFile(ResolveLevelPath(levelPath)), cameras);
			    return [session, world, scene = std::move(scene)]
			    {
				    if (const auto active = session.lock())
				    {
					    // The window can resize while the level is being prepared.
					    for (const auto camera : scene.cameras)
					    {
						    const auto* windowCamera = world->GetComponent<ECS::CameraComponent>(camera);
						    auto* levelCamera = scene.world->GetComponent<ECS::CameraComponent>(camera);
						    if (windowCamera && levelCamera) levelCamera->aspectRatio = windowCamera->aspectRatio;
					    }
					    SceneSerializer::Apply(scene, *world);
					    active->loading = false;
				    }
			    };
		    },
		    [session, levelPath](const std::string& error)
		    {
			    if (const auto active = session.lock())
			    {
				    active->loading = false;
				    NENE_LOG_ERROR("Runtime level load '{}': {}", levelPath, error);
			    }
		    });
		return m_session->loading;
	}
}
