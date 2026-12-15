// SkeletonLoader.h

#pragma once

#include <EASTL/shared_ptr.h>
#include <EASTL/vector.h>
#include <cstdint>
#include <glm/glm.hpp>
#include <ozz/animation/runtime/skeleton.h>
#include <string>
#include <utility>

namespace NeneEngine
{

	using JointIndex = uint16_t;

	struct SkinJointBinding
	{
		JointIndex jointIndex = 0;
		glm::mat4 inverseBindMatrix{1.0f};
	};

	struct MeshSkinBinding
	{
		uint32_t meshIndex = 0;
		eastl::vector<SkinJointBinding> joints;
	};

	class ImportedSkeleton
	{
	  public:
		ImportedSkeleton(ozz::animation::Skeleton skeleton, eastl::vector<MeshSkinBinding> meshSkins)
		    : m_skeleton(eastl::make_shared<ozz::animation::Skeleton>(std::move(skeleton))),
		      m_meshSkins(std::move(meshSkins))
		{
		}

		[[nodiscard]] const ozz::animation::Skeleton& GetSkeleton() const noexcept { return *m_skeleton; }
		[[nodiscard]] eastl::shared_ptr<const ozz::animation::Skeleton> GetSharedSkeleton() const noexcept
		{
			return m_skeleton;
		}
		[[nodiscard]] const eastl::vector<MeshSkinBinding>& GetMeshSkins() const noexcept { return m_meshSkins; }

	  private:
		eastl::shared_ptr<const ozz::animation::Skeleton> m_skeleton;
		eastl::vector<MeshSkinBinding> m_meshSkins;
	};

	[[nodiscard]] ImportedSkeleton LoadSkeletonFromFile(const std::string& path);

} // namespace NeneEngine
