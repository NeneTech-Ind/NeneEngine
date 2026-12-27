#include "ECS/Systems/Rendering/RenderGeometryResolver.h"

#include "ECS/Components/SkinnedMeshComponent.h"
#include "ECS/World.h"
#include "Graphics/Backend/IRenderAdapter.h"

namespace NeneEngine::ECS
{
	RenderGeometryResolver::Result RenderGeometryResolver::ResolveSkinned(const World& world, Entity entity,
	                                                                      const MeshRendererComponent& mesh,
	                                                                      const IRenderAdapter& renderer,
	                                                                      RenderGeometryBinding& binding)
	{
		const auto* skin = world.GetRegistry().try_get<SkinnedMeshComponent>(entity);
		if (!skin || !skin->Matches(mesh)) return Result::NotApplicable;

		const bool useGPU = skin->selectedSource == SkinGeometrySource::GPU;
		if (!useGPU && !skin->HasPoseGeometry()) return Result::NotApplicable;
		if (useGPU && skin->palette)
		{
			const auto geometry = skin->gpuGeometry.find(renderer.GetResourceDomainKey());
			if (geometry == skin->gpuGeometry.end()) return Result::Unavailable;
			binding.skin = eastl::make_shared<SkinDraw>(SkinDraw{geometry->second, skin->palette});
		}
		else if (skin->geometry)
			binding.frameMesh = skin->geometry;
		else
			return Result::Unavailable;

		return Result::Resolved;
	}
}
