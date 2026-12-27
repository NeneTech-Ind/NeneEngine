#include "ECS/Systems/Rendering/RenderMaterialResolver.h"

#include "ECS/Components/MeshRendererComponent.h"
#include "Graphics/Runtime/SceneAssetResolver.h"

#include <bit>

namespace NeneEngine::ECS
{
	size_t RenderMaterialResolver::MaterialKeyHash::operator()(const MaterialKey& key) const
	{
		const eastl::hash<eastl::string_view> pathHash;
		return pathHash(key.texturePath) ^ std::rotl(pathHash(key.shaderPath), 13);
	}

	RenderMaterialBinding RenderMaterialResolver::Resolve(const MeshRendererComponent& mesh, RequestOrder order)
	{
		if (mesh.texturePath.empty() && mesh.shaderPath.empty()) return {};

		const MaterialKey key{{mesh.texturePath.data(), mesh.texturePath.size()},
		                      {mesh.shaderPath.data(), mesh.shaderPath.size()}};
		const auto [entry, inserted] = m_materials.try_emplace(key);
		auto& binding = entry->second;
		if (!inserted) return binding;

		if (order == RequestOrder::ShaderFirst)
			binding.shaderId = m_assets.Shader(mesh.shaderPath, m_renderer).shaderId;
		binding.textureId = m_assets.Texture(mesh.texturePath, m_renderer).textureId;
		if (order == RequestOrder::TextureFirst)
			binding.shaderId = m_assets.Shader(mesh.shaderPath, m_renderer).shaderId;
		return binding;
	}
}
