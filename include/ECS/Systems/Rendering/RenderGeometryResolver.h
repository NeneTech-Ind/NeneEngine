#pragma once

#include "ECS/Entity.h"
#include "Graphics/Runtime/RenderTypes.h"

#include <EASTL/string_view.h>
#include <EASTL/unordered_map.h>

namespace NeneEngine
{
	class IRenderAdapter;
	class SceneAssetResolver;
}

namespace NeneEngine::ECS
{
	class World;
	struct MeshRendererComponent;

	struct RenderGeometryBinding
	{
		MeshId meshId{};
		eastl::shared_ptr<const MeshData> frameMesh;
		eastl::shared_ptr<const SkinDraw> skin;
	};

	class RenderGeometryResolver
	{
	  public:
		enum class Result { NotApplicable, Resolved, Unavailable };

		RenderGeometryResolver(SceneAssetResolver& assets, IRenderAdapter& renderer)
		    : m_assets(assets), m_renderer(renderer)
		{
		}

		[[nodiscard]] Result ResolveSkinned(const World& world, Entity entity, const MeshRendererComponent& mesh,
		                                    RenderGeometryBinding& binding) const;
		[[nodiscard]] MeshId ResolveStatic(const MeshRendererComponent& mesh);

	  private:
		struct GeometryKey
		{
			eastl::string_view path;
			int part;
			PrimitiveType primitive;

			bool operator==(const GeometryKey&) const = default;
		};

		struct GeometryKeyHash
		{
			size_t operator()(const GeometryKey& key) const;
		};

		SceneAssetResolver& m_assets;
		IRenderAdapter& m_renderer;
		eastl::unordered_map<GeometryKey, MeshId, GeometryKeyHash> m_meshes;
	};
}
