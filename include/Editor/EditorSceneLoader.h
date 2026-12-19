// EditorSceneLoader.h

#pragma once

#include <EASTL/functional.h>
#include <EASTL/shared_ptr.h>
#include <filesystem>
#include <string>

namespace NeneEngine
{
	class ResourceLoadQueue;
	struct PreparedScene;

	namespace ECS
	{
		class World;
	}

	class EditorSceneLoader final
	{
		struct RequestIdentity {};

	  public:
		using RequestToken = eastl::weak_ptr<const RequestIdentity>;
		using ReadyCallback = eastl::function<void(RequestToken, PreparedScene)>;
		using ErrorCallback = eastl::function<void(const std::string&)>;

		EditorSceneLoader() = default;
		EditorSceneLoader(const EditorSceneLoader&) = delete;
		EditorSceneLoader& operator=(const EditorSceneLoader&) = delete;

		void Request(ResourceLoadQueue& queue, const std::filesystem::path& path, const ECS::World& world,
		             ReadyCallback onReady, ErrorCallback onError);
		void Invalidate();

	  private:
		eastl::shared_ptr<const RequestIdentity> m_currentRequest;
	};
} // namespace NeneEngine
