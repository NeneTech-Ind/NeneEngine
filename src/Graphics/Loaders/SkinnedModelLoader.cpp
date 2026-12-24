// SkinnedModelLoader.cpp

#include "Graphics/Loaders/SkinnedModelLoader.h"

#include "Core/Profiler.h"
#include "MeshImport.h"
#include "SkeletalImport.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <tuple>

namespace NeneEngine
{
	namespace
	{

		struct PendingInfluence
		{
			unsigned vertexIndex;
			JointIndex jointIndex;
			double weight;
		};

		std::runtime_error MakeMeshImportError(const std::string& path, unsigned meshIndex, const std::string& message)
		{
			return std::runtime_error("Cannot import mesh " + std::to_string(meshIndex) + " in '" + path +
			                          "': " + message);
		}

		eastl::vector<PendingInfluence> CollectInfluences(const aiMesh& mesh, const MeshSkinBinding& skin,
		                                                  const std::string& path)
		{
			eastl::vector<PendingInfluence> pending;
			for (unsigned slot = 0; slot < mesh.mNumBones; ++slot)
			{
				const aiBone& bone = *mesh.mBones[slot];
				const JointIndex jointIndex = skin.joints[slot].jointIndex;
				for (unsigned i = 0; i < bone.mNumWeights; ++i)
				{
					const auto& weight = bone.mWeights[i];
					const double value = weight.mWeight;
					if (weight.mVertexId >= mesh.mNumVertices || !std::isfinite(value) || value < 0.0)
						throw MakeMeshImportError(path, skin.meshIndex,
						                          "invalid weight for bone '" + std::string(bone.mName.C_Str()) +
						                              "' at vertex " + std::to_string(weight.mVertexId));

					if (value > 0.0) pending.push_back({weight.mVertexId, jointIndex, value});
				}
			}

			std::sort(
			    pending.begin(), pending.end(), [](const PendingInfluence& lhs, const PendingInfluence& rhs)
			    { return std::tie(lhs.vertexIndex, lhs.jointIndex) < std::tie(rhs.vertexIndex, rhs.jointIndex); });
			return pending;
		}

		void ReadVertexInfluences(const aiMesh& mesh, const MeshSkinBinding& skin, const std::string& path,
		                          SkinnedMeshPart& part)
		{
			const auto pending = CollectInfluences(mesh, skin, path);
			part.influenceOffsets.reserve(static_cast<size_t>(mesh.mNumVertices) + 1);
			part.influences.reserve(pending.size());

			auto next = pending.begin();
			for (unsigned vertexIndex = 0; vertexIndex < mesh.mNumVertices; ++vertexIndex)
			{
				part.influenceOffsets.push_back(part.influences.size());
				const auto first = next;
				double total = 0.0;
				while (next != pending.end() && next->vertexIndex == vertexIndex)
				{
					total += next->weight;
					++next;
				}

				if (!(total > 0.0) || !std::isfinite(total))
					throw MakeMeshImportError(path, skin.meshIndex,
					                          "invalid weight sum at vertex " + std::to_string(vertexIndex));

				for (auto current = first; current != next;)
				{
					const JointIndex jointIndex = current->jointIndex;
					double weight = 0.0;
					do
					{
						weight += current->weight;
						++current;
					} while (current != next && current->jointIndex == jointIndex);
					const float normalized = static_cast<float>(weight / total);
					if (normalized == 0.0f)
						throw MakeMeshImportError(path, skin.meshIndex,
						                          "weight underflow at vertex " + std::to_string(vertexIndex));
					part.influences.push_back({jointIndex, normalized});
				}
			}

			part.influenceOffsets.push_back(part.influences.size());
		}

		void ReadModelNodes(const aiNode& source, int32_t parentIndex, eastl::vector<SkinnedModelNode>& nodes)
		{
			const auto nodeIndex = static_cast<int32_t>(nodes.size());
			auto& node = nodes.emplace_back();
			node.name = source.mName.C_Str();
			node.parentIndex = parentIndex;
			node.localTransform = SkeletalImport::ToGlm(source.mTransformation);
			if (source.mNumMeshes != 0) node.meshIndices.assign(source.mMeshes, source.mMeshes + source.mNumMeshes);

			for (unsigned i = 0; i < source.mNumChildren; ++i) ReadModelNodes(*source.mChildren[i], nodeIndex, nodes);
		}

	} // namespace

	ImportedSkinnedModel::ImportedSkinnedModel(ImportedSkeleton skeleton, eastl::vector<SkinnedMeshPart> meshParts,
	                                           eastl::vector<SkinnedModelNode> nodes)
	    : m_skeleton(std::move(skeleton)), m_meshParts(std::move(meshParts)), m_nodes(std::move(nodes)),
	      m_packedGeometry(PackedSkinnedGeometry::Build(*this))
	{
	}

	ImportedSkinnedModel SkeletalImport::BuildSkinnedModel(const aiScene& scene, const std::string& path)
	{
		auto skeleton = BuildSkeleton(scene, path);
		const auto& skins = skeleton.GetMeshSkins();
		auto skin = skins.begin();
		eastl::vector<SkinnedMeshPart> parts;
		parts.reserve(scene.mNumMeshes);
		const std::filesystem::path modelPath(path);

		for (unsigned meshIndex = 0; meshIndex < scene.mNumMeshes; ++meshIndex)
		{
			const aiMesh& mesh = *scene.mMeshes[meshIndex];
			auto& part = parts.emplace_back();
			part.meshIndex = meshIndex;
			part.geometry = MeshImport::ReadMeshPart(scene, mesh, meshIndex, modelPath);
			if (part.geometry.data.vertices.empty() || part.geometry.data.indices.empty())
				throw MakeMeshImportError(path, meshIndex, "mesh has no geometry");
			if (mesh.HasBones())
			{
				ReadVertexInfluences(mesh, *skin, path, part);
				++skin;
			}
		}

		eastl::vector<SkinnedModelNode> nodes;
		ReadModelNodes(*scene.mRootNode, -1, nodes);
		return ImportedSkinnedModel(std::move(skeleton), std::move(parts), std::move(nodes));
	}

	ImportedSkinnedModel LoadSkinnedModelFromFile(const std::string& path)
	{
		NENE_PROFILE_SCOPE("Skinned Model Load");
		NENE_PROFILE_ZONE_TEXT(path.data(), path.size());

		Assimp::Importer importer;
		const auto& scene = SkeletalImport::ReadScene(importer, path, SkeletalImport::SceneContent::SkinnedModel);
		return SkeletalImport::BuildSkinnedModel(scene, path);
	}

} // namespace NeneEngine
