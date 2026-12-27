// RenderSystem.h

#pragma once

#include "Core/JobSystem.h"
#include "ECS/Entity.h"
#include "ECS/OcclusionBuffer.h"
#include "ECS/RenderSettings.h"
#include "Graphics/Backend/IRenderAdapter.h"
#include "Graphics/Runtime/SceneAssetResolver.h"

#include <EASTL/optional.h>
#include <EASTL/span.h>
#include <EASTL/vector.h>
#include <cstdint>

namespace NeneEngine::ECS
{

	class World;
	struct ColliderComponent;
	struct MeshRendererComponent;
	struct TransformComponent;

	class RenderSystem final
	{
	  public:
		explicit RenderSystem(IRenderAdapter* adapter, Entity cameraEntity = NullEntity,
		                      const SceneAssetResolver* assets = nullptr, JobSystem* jobs = nullptr)
		    : m_renderer(adapter), m_assets(assets ? *assets : SceneAssetResolver{}), m_jobs(jobs),
		      m_cameraEntity(cameraEntity)
		{
		}

		// An explicit list, including an empty list, overrides automatic candidate selection for this frame.
		void Render(World& world, eastl::optional<eastl::span<const Entity>> candidates = eastl::nullopt);
		void SetCameraEntity(Entity cameraEntity) { m_cameraEntity = cameraEntity; }
		[[nodiscard]] const RenderStats& GetStats() const { return m_stats; }

	  private:
		struct DebugBounds
		{
			glm::vec3 min{0.0f};
			glm::vec3 max{0.0f};
			glm::vec4 color{1.0f};
		};

		struct DrawCandidate
		{
			uint32_t transformIndex;
			const MeshRendererComponent& renderer;
		};

		struct DrawRecord
		{
			uint32_t transformIndex = 0;
			PrimitiveType primitiveType = PrimitiveType::Triangle;
			glm::vec4 tint{1.0f};
			MeshId meshId{};
			ShaderId shaderId{};
			TextureId textureId{};
			eastl::shared_ptr<const MeshData> frameMesh;
			eastl::shared_ptr<const SkinDraw> skin;
		};

		void BuildTransformSnapshot(World& world);
		void BuildHierarchyLevels();
		void ComputeWorldMatrices();
		[[nodiscard]] bool BuildOcclusionBuffer(const World& world, eastl::span<const Entity> candidates,
		                                        const glm::mat4& viewProjection);
		[[nodiscard]] eastl::optional<DrawCandidate> TrySelectCandidate(const World& world, Entity entity);
		[[nodiscard]] bool IsOccluded(const World& world, Entity entity, const MeshRendererComponent& renderer,
		                              const glm::mat4& projection) const;
		void CollectDrawRecords(World& world, eastl::span<const Entity> candidates, const glm::mat4* occlusionProjection);
		void BuildRenderItems(const glm::mat4& viewMatrix, const glm::mat4& projectionMatrix,
		                      const glm::mat4& viewProjectionMatrix);
		void SubmitRenderItems();
		void RenderColliderBounds(World& world, const glm::mat4& viewProjectionMatrix);
		void ForEachRange(const char* name, uint32_t count, const JobSystem::RangeFunction& function);
		[[nodiscard]] uint32_t FindTransformIndex(Entity entity) const;

		IRenderAdapter* m_renderer;
		SceneAssetResolver m_assets;
		JobSystem* m_jobs = nullptr;
		Entity m_cameraEntity = NullEntity;
		bool m_useJobs = true;
		bool m_reportedMissingCamera = false;
		RenderStats m_stats;

		eastl::vector<Entity> m_entities;
		eastl::vector<const TransformComponent*> m_transforms;
		eastl::vector<uint32_t> m_parents;
		eastl::vector<uint32_t> m_indexByEntity;
		eastl::vector<uint32_t> m_depths;
		eastl::vector<uint32_t> m_walkPath;
		eastl::vector<uint32_t> m_levelOffsets;
		eastl::vector<uint32_t> m_levelCursors;
		eastl::vector<uint32_t> m_levelOrder;
		eastl::vector<glm::mat4> m_worldMatrices;
		eastl::vector<Entity> m_candidates;
		eastl::vector<uint8_t> m_selected;
		OcclusionBuffer m_occlusionBuffer;
		eastl::vector<DrawRecord> m_drawRecords;
		eastl::vector<RenderItem> m_items;
		eastl::vector<const ColliderComponent*> m_colliders;
		eastl::vector<uint32_t> m_colliderTransforms;
		eastl::vector<DebugBounds> m_colliderBounds;
	};

} // namespace NeneEngine::ECS
