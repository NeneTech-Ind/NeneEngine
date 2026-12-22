#include "Graphics/Runtime/MeshSkinning.h"

#include "Graphics/Loaders/SkinnedModelLoader.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_inverse.hpp>
#include <limits>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		void TransformVertex(Vertex& vertex, const glm::mat4& transform)
		{
			vertex.position = glm::vec3(transform * glm::vec4(vertex.position, 1.0f));
			const glm::mat3 linear(transform);
			const float determinant = glm::determinant(linear);
			if (determinant == 0.0f || !std::isfinite(determinant)) return;
			const glm::vec3 normal = glm::inverseTranspose(linear) * vertex.normal;
			const float lengthSquared = glm::dot(normal, normal);
			if (lengthSquared > 0.0f && std::isfinite(lengthSquared)) vertex.normal = normal / std::sqrt(lengthSquared);
		}

		void AppendMesh(const MeshData& part, MeshData& model)
		{
			const auto base = static_cast<uint32_t>(model.vertices.size());
			model.vertices.insert(model.vertices.end(), part.vertices.begin(), part.vertices.end());
			for (uint32_t index : part.indices) model.indices.push_back(base + index);
		}

		template <glm::length_t Length>
		bool IsFinite(const glm::vec<Length, float>& value)
		{
			for (glm::length_t i = 0; i < Length; ++i)
				if (!std::isfinite(value[i])) return false;
			return true;
		}

		bool IsFinite(const glm::mat4& matrix)
		{
			for (glm::length_t i = 0; i < matrix.length(); ++i)
				if (!IsFinite(matrix[i])) return false;
			return true;
		}

		bool IsFinite(const Vertex& vertex)
		{
			return IsFinite(vertex.position) && IsFinite(vertex.normal) && IsFinite(vertex.uv);
		}

		void IncludePoint(eastl::optional<LocalAabb>& bounds, const glm::vec3& point)
		{
			if (!bounds)
			{
				bounds = LocalAabb{point, point};
				return;
			}
			bounds->min = glm::min(bounds->min, point);
			bounds->max = glm::max(bounds->max, point);
		}
	}

	bool BuildSkinningMatrices(ozz::span<const ozz::math::Float4x4> modelSpacePose, const MeshSkinBinding& skin,
	                           std::span<glm::mat4> skinningMatrices)
	{
		if (skinningMatrices.size() < modelSpacePose.size() ||
		    std::ranges::any_of(skin.joints, [modelSpacePose](const SkinJointBinding& joint)
		                       { return joint.jointIndex >= modelSpacePose.size(); }))
			return false;

		std::ranges::fill(skinningMatrices.first(modelSpacePose.size()), glm::mat4(1.0f));
		for (const auto& joint : skin.joints)
		{
			glm::mat4 jointModelMatrix(1.0f);
			const auto& pose = modelSpacePose[joint.jointIndex];
			for (int column = 0; column < 4; ++column)
				ozz::math::StorePtrU(pose.cols[column], &jointModelMatrix[column].x);
			skinningMatrices[joint.jointIndex] = jointModelMatrix * joint.inverseBindMatrix;
		}
		return true;
	}

	std::optional<PackedSkinnedGeometry> PackedSkinnedGeometry::Build(const ImportedSkinnedModel& model)
	{
		const auto& parts = model.GetMeshParts();
		const auto& skins = model.GetSkeleton().GetMeshSkins();
		constexpr uint32_t maxCount = (std::numeric_limits<uint32_t>::max)();
		PackedSkinnedGeometry packed;
		packed.m_jointCount = model.GetSkeleton().GetSkeleton().num_joints();
		if (skins.empty() || packed.m_jointCount == 0) return std::nullopt;

		const auto appendGeometry = [&](const MeshData& geometry)
		{
			if (geometry.vertices.size() > maxCount - packed.m_geometry.vertices.size() ||
			    geometry.indices.size() > maxCount - packed.m_geometry.indices.size() ||
			    !std::ranges::all_of(geometry.vertices, [](const Vertex& vertex) { return IsFinite(vertex); }) ||
			    !std::ranges::all_of(geometry.indices, [&](uint32_t index) { return index < geometry.vertices.size(); }))
				return false;
			AppendMesh(geometry, packed.m_geometry);
			return true;
		};

		eastl::vector<uint32_t> slots(packed.m_jointCount);
		for (const auto& skin : skins)
		{
			if (skin.meshIndex >= parts.size() || skin.joints.size() > maxCount - packed.m_paletteSize)
				return std::nullopt;
			const auto& part = parts[skin.meshIndex];
			const auto& offsets = part.influenceOffsets;
			const auto& geometry = part.geometry.data;
			if (offsets.empty() ? !part.influences.empty()
			                    : offsets.size() - 1 != geometry.vertices.size() || offsets.front() != 0 ||
			                          offsets.back() != part.influences.size())
				return std::nullopt;
			if (!appendGeometry(geometry)) return std::nullopt;

			// The same joint can occupy a different slot and use a different inverse bind in another binding.
			packed.m_bindings.push_back({skin, static_cast<uint32_t>(packed.m_paletteSize)});
			std::ranges::fill(slots, maxCount);
			for (const auto& joint : skin.joints)
			{
				if (joint.jointIndex >= slots.size() || slots[joint.jointIndex] != maxCount ||
				    !IsFinite(joint.inverseBindMatrix))
					return std::nullopt;
				slots[joint.jointIndex] = static_cast<uint32_t>(packed.m_paletteSize++);
			}

			for (size_t vertex = 0; vertex < geometry.vertices.size(); ++vertex)
			{
				const auto first = static_cast<uint32_t>(packed.m_influences.size());
				if (offsets.empty())
				{
					packed.m_ranges.push_back({first, 0});
					continue;
				}
				if (offsets[vertex] > offsets[vertex + 1] || offsets[vertex + 1] > part.influences.size())
					return std::nullopt;

				const auto influences = part.GetVertexInfluences(vertex);
				float total = 0.0f;
				for (const auto& influence : influences)
				{
					if (influence.jointIndex >= slots.size() || !std::isfinite(influence.weight) || influence.weight < 0.0f)
						return std::nullopt;
					if (influence.weight == 0.0f) continue;
					const uint32_t slot = slots[influence.jointIndex];
					if (slot == maxCount || packed.m_influences.size() == maxCount) return std::nullopt;
					packed.m_influences.push_back({slot, influence.weight});
					total += influence.weight;
				}
				if (!influences.empty() && (!(total > 0.0f) || !std::isfinite(total))) return std::nullopt;
				for (size_t index = first; index < packed.m_influences.size(); ++index)
				{
					auto& weight = packed.m_influences[index].weight;
					weight /= total;
					if (!(weight > 0.0f)) return std::nullopt;
				}
				packed.m_ranges.push_back({first, static_cast<uint32_t>(packed.m_influences.size() - first)});
			}
		}

		if (parts.size() != skins.size())
		{
			eastl::vector<glm::mat4> nodeMatrices;
			nodeMatrices.reserve(model.GetNodes().size());
			for (const auto& node : model.GetNodes())
			{
				if (node.parentIndex < -1 ||
				    (node.parentIndex >= 0 && static_cast<size_t>(node.parentIndex) >= nodeMatrices.size()))
					return std::nullopt;
				const glm::mat4 transform = node.parentIndex < 0 ? node.localTransform
				                                                 : nodeMatrices[node.parentIndex] * node.localTransform;
				if (!IsFinite(transform)) return std::nullopt;
				nodeMatrices.push_back(transform);
				for (uint32_t index : node.meshIndices)
				{
					if (index >= parts.size()) return std::nullopt;
					const auto& part = parts[index];
					if (part.HasSkin()) continue;
					if (!part.influences.empty()) return std::nullopt;
					const size_t firstVertex = packed.m_geometry.vertices.size();
					if (!appendGeometry(part.geometry.data)) return std::nullopt;
					for (size_t vertex = firstVertex; vertex < packed.m_geometry.vertices.size(); ++vertex)
					{
						auto& output = packed.m_geometry.vertices[vertex];
						TransformVertex(output, transform);
						if (!IsFinite(output)) return std::nullopt;
						packed.m_ranges.push_back({static_cast<uint32_t>(packed.m_influences.size()), 0});
					}
				}
			}
		}

		if (packed.m_geometry.vertices.empty() || packed.m_geometry.indices.empty()) return std::nullopt;

		packed.m_slotBounds.resize(packed.m_paletteSize);
		for (size_t vertex = 0; vertex < packed.m_ranges.size(); ++vertex)
		{
			const auto& position = packed.m_geometry.vertices[vertex].position;
			const auto& range = packed.m_ranges[vertex];
			if (range.count == 0) IncludePoint(packed.m_unweightedBounds, position);
			for (uint32_t index = 0; index < range.count; ++index)
			{
				const auto& influence = packed.m_influences[range.first + index];
				IncludePoint(packed.m_slotBounds[influence.paletteSlot], position);
			}
			packed.m_maxInfluenceCount = (std::max)(packed.m_maxInfluenceCount, range.count);
		}
		return packed;
	}

	eastl::optional<LocalAabb> PackedSkinnedGeometry::ComputeLocalBounds(std::span<const glm::mat4> palette) const
	{
		if (palette.size() != m_slotBounds.size()) return eastl::nullopt;
		constexpr double limit = (std::numeric_limits<float>::max)();
		glm::dvec3 min(limit);
		glm::dvec3 max(-limit);
		glm::dvec3 magnitude(1.0);
		if (m_unweightedBounds)
		{
			min = m_unweightedBounds->min;
			max = m_unweightedBounds->max;
			magnitude = glm::max(magnitude, glm::max(glm::abs(min), glm::abs(max)));
		}

		for (size_t slot = 0; slot < palette.size(); ++slot)
		{
			const auto& bounds = m_slotBounds[slot];
			if (!bounds) continue;
			if (!IsFinite(palette[slot])) return eastl::nullopt;
			const glm::dmat4 matrix(palette[slot]);
			const glm::dvec3 extent = glm::max(glm::abs(glm::dvec3(bounds->min)), glm::abs(glm::dvec3(bounds->max)));
			const glm::dvec3 termMagnitude = glm::abs(glm::dvec3(matrix[0])) * extent.x +
			                                 glm::abs(glm::dvec3(matrix[1])) * extent.y +
			                                 glm::abs(glm::dvec3(matrix[2])) * extent.z +
			                                 glm::abs(glm::dvec3(matrix[3]));
			magnitude = glm::max(magnitude, termMagnitude);

			for (unsigned corner = 0; corner < 8; ++corner)
			{
				const glm::dvec4 position{(corner & 1) != 0 ? bounds->max.x : bounds->min.x,
				                          (corner & 2) != 0 ? bounds->max.y : bounds->min.y,
				                          (corner & 4) != 0 ? bounds->max.z : bounds->min.z, 1.0};
				const glm::dvec3 transformed(matrix * position);
				min = glm::min(min, transformed);
				max = glm::max(max, transformed);
			}
		}

		const double roundoff = std::numeric_limits<float>::epsilon() * (16.0 + 4.0 * m_maxInfluenceCount);
		const auto padding = magnitude * roundoff;
		min -= padding;
		max += padding;
		if (glm::any(glm::greaterThan(magnitude + padding, glm::dvec3(limit))) ||
		    glm::any(glm::greaterThan(min, max)))
			return eastl::nullopt;
		return LocalAabb{glm::vec3(min), glm::vec3(max)};
	}

	bool PackedSkinnedGeometry::BuildPalette(ozz::span<const ozz::math::Float4x4> modelSpacePose,
	                                        eastl::vector<glm::mat4>& palette) const
	{
		if (modelSpacePose.size() != m_jointCount) return false;
		eastl::vector<glm::mat4> matrices(m_jointCount);
		eastl::vector<glm::mat4> result(m_paletteSize);
		for (const auto& binding : m_bindings)
		{
			if (!BuildSkinningMatrices(modelSpacePose, binding.skin, {matrices.data(), matrices.size()})) return false;
			for (size_t index = 0; index < binding.skin.joints.size(); ++index)
			{
				const auto& matrix = matrices[binding.skin.joints[index].jointIndex];
				if (!IsFinite(matrix)) return false;
				result[binding.firstSlot + index] = matrix;
			}
		}
		palette = std::move(result);
		return true;
	}

	bool DeformSkinnedMesh(const SkinnedMeshPart& part, std::span<const glm::mat4> skinningMatrices,
	                       MeshData& output)
	{
		const auto& source = part.geometry.data;
		const auto& offsets = part.influenceOffsets;
		if (offsets.empty())
		{
			if (!part.influences.empty()) return false;
			output = source;
			return true;
		}
		if (offsets.size() - 1 != source.vertices.size() || offsets.front() != 0 ||
		    offsets.back() != part.influences.size())
			return false;

		MeshData deformed = source;
		for (size_t index = 0; index < source.vertices.size(); ++index)
		{
			if (offsets[index] > offsets[index + 1] || offsets[index + 1] > part.influences.size()) return false;
			const auto influences = part.GetVertexInfluences(index);
			if (influences.empty()) continue;

			glm::mat4 blended(0.0f);
			float totalWeight = 0.0f;
			for (const auto& influence : influences)
			{
				if (influence.jointIndex >= skinningMatrices.size() || !std::isfinite(influence.weight) ||
				    influence.weight < 0.0f)
					return false;
				if (influence.weight == 0.0f) continue;
				blended += skinningMatrices[influence.jointIndex] * influence.weight;
				totalWeight += influence.weight;
			}
			if (!(totalWeight > 0.0f) || !std::isfinite(totalWeight)) return false;
			blended /= totalWeight;

			TransformVertex(deformed.vertices[index], blended);
		}
		output = std::move(deformed);
		return true;
	}

	bool DeformSkinnedModel(const ImportedSkinnedModel& model, ozz::span<const ozz::math::Float4x4> modelSpacePose,
	                        MeshData& output)
	{
		const auto& parts = model.GetMeshParts();
		const auto& skins = model.GetSkeleton().GetMeshSkins();
		if (skins.empty() || modelSpacePose.empty()) return false;

		eastl::vector<glm::mat4> matrices(modelSpacePose.size());
		const std::span<glm::mat4> matrixSpan{matrices.data(), matrices.size()};
		MeshData deformed;
		for (const auto& skin : skins)
		{
			if (skin.meshIndex >= parts.size() || !BuildSkinningMatrices(modelSpacePose, skin, matrixSpan))
				return false;
			MeshData part;
			if (!DeformSkinnedMesh(parts[skin.meshIndex], matrixSpan, part)) return false;
			if (deformed.vertices.empty())
				deformed = std::move(part);
			else
				AppendMesh(part, deformed);
		}

		if (parts.size() != skins.size())
		{
			eastl::vector<glm::mat4> nodeMatrices;
			nodeMatrices.reserve(model.GetNodes().size());
			for (const auto& node : model.GetNodes())
			{
				const glm::mat4 transform = node.parentIndex < 0 ? node.localTransform
				                                                 : nodeMatrices[node.parentIndex] * node.localTransform;
				nodeMatrices.push_back(transform);
				for (uint32_t index : node.meshIndices)
				{
					const auto& part = parts[index];
					if (part.HasSkin()) continue;
					const size_t firstVertex = deformed.vertices.size();
					AppendMesh(part.geometry.data, deformed);
					for (size_t vertex = firstVertex; vertex < deformed.vertices.size(); ++vertex)
						TransformVertex(deformed.vertices[vertex], transform);
				}
			}
		}
		output = std::move(deformed);
		return true;
	}
}
