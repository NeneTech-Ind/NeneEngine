#pragma once

#include "ECS/Entity.h"
#include "Graphics/Runtime/RenderTypes.h"

namespace NeneEngine
{
	class IRenderAdapter;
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

		[[nodiscard]] static Result ResolveSkinned(const World& world, Entity entity, const MeshRendererComponent& mesh,
		                                           const IRenderAdapter& renderer, RenderGeometryBinding& binding);
	};
}
