#pragma once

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
	struct MeshRendererComponent;

	struct RenderMaterialBinding
	{
		TextureId textureId{};
		ShaderId shaderId{};
	};

	class RenderMaterialResolver
	{
	  public:
		enum class RequestOrder { TextureFirst, ShaderFirst };

		RenderMaterialResolver(SceneAssetResolver& assets, IRenderAdapter& renderer)
		    : m_assets(assets), m_renderer(renderer)
		{
		}

		[[nodiscard]] RenderMaterialBinding Resolve(const MeshRendererComponent& mesh, RequestOrder order);

	  private:
		struct MaterialKey
		{
			eastl::string_view texturePath;
			eastl::string_view shaderPath;

			bool operator==(const MaterialKey&) const = default;
		};

		struct MaterialKeyHash
		{
			size_t operator()(const MaterialKey& key) const;
		};

		SceneAssetResolver& m_assets;
		IRenderAdapter& m_renderer;
		eastl::unordered_map<MaterialKey, RenderMaterialBinding, MaterialKeyHash> m_materials;
	};
}
