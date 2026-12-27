#include "ECS/Systems/Rendering/RenderGeometryResolver.h"

#include "ECS/Components/SkinnedMeshComponent.h"
#include "ECS/World.h"
#include "Graphics/Backend/IRenderAdapter.h"
#include "Graphics/Runtime/SceneAssetResolver.h"

#include <bit>
#include <functional>

namespace NeneEngine::ECS
{
	size_t RenderGeometryResolver::GeometryKeyHash::operator()(const GeometryKey& key) const
	{
		return eastl::hash<eastl::string_view>{}(key.path) ^ std::rotl(std::hash<int>{}(key.part), 19) ^
		       std::rotl(std::hash<PrimitiveType>{}(key.primitive), 23);
	}

	MeshId RenderGeometryResolver::ResolveStatic(const MeshRendererComponent& mesh)
	{
		const bool useMeshPrimitive = !mesh.texturePath.empty() || !mesh.shaderPath.empty();
		if (mesh.meshPath.empty() && !useMeshPrimitive) return {};

		const GeometryKey key{{mesh.meshPath.data(), mesh.meshPath.size()}, mesh.meshPart, mesh.primitiveType};
		const auto [entry, inserted] = m_meshes.try_emplace(key);
		if (inserted)
			entry->second = m_assets.ResolveGeometry(mesh.meshPath, mesh.meshPart, mesh.primitiveType, m_renderer,
			                                         useMeshPrimitive).mesh.meshId;
		return entry->second;
	}

	RenderGeometryResolver::Result RenderGeometryResolver::ResolveSkinned(const World& world, Entity entity,
	                                                                      const MeshRendererComponent& mesh,
	                                                                      RenderGeometryBinding& binding) const
	{
		const auto* skin = world.GetRegistry().try_get<SkinnedMeshComponent>(entity);
		if (!skin || !skin->Matches(mesh)) return Result::NotApplicable;

		const bool useGPU = skin->selectedSource == SkinGeometrySource::GPU;
		if (!useGPU && !skin->HasPoseGeometry()) return Result::NotApplicable;
		if (useGPU && skin->palette)
		{
			const auto geometry = skin->gpuGeometry.find(m_renderer.GetResourceDomainKey());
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
