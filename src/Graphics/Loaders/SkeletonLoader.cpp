// SkeletonLoader.cpp

#include "Graphics/Loaders/SkeletonLoader.h"

#include "Core/Profiler.h"
#include "SkeletalImport.h"

#include <EASTL/string_view.h>
#include <EASTL/unordered_map.h>
#include <EASTL/unordered_set.h>
#include <array>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>
#include <ozz/animation/offline/raw_skeleton.h>
#include <ozz/animation/offline/skeleton_builder.h>
#include <stdexcept>
#include <utility>

namespace NeneEngine
{
	namespace
	{
		using SceneNodes = eastl::unordered_map<eastl::string_view, const aiNode*>;
		using SkeletonNodes = eastl::unordered_set<const aiNode*>;
		using JointIndices = eastl::unordered_map<eastl::string_view, JointIndex>;

		std::runtime_error MakeSkeletonImportError(const std::string& path, const std::string& message)
		{
			return std::runtime_error("Cannot import skeleton '" + path + "': " + message);
		}

		nlohmann::json ReadGlbDocument(std::ifstream& input, const std::string& path)
		{
			constexpr uint32_t kGlbMagic = 0x46546C67;
			constexpr uint32_t kJsonChunk = 0x4E4F534A;
			std::array<uint32_t, 5> header{};
			if (!input.read(reinterpret_cast<char*>(header.data()), sizeof(header)) || header[0] != kGlbMagic ||
			    header[1] != 2 || header[2] < sizeof(header) || header[3] > header[2] - sizeof(header) ||
			    header[4] != kJsonChunk || header[2] > std::filesystem::file_size(path))
				throw MakeSkeletonImportError(path, "invalid GLB JSON chunk");

			std::string json(header[3], '\0');
			if (!input.read(json.data(), static_cast<std::streamsize>(json.size())))
				throw MakeSkeletonImportError(path, "could not read the GLB JSON chunk");
			return nlohmann::json::parse(json);
		}

		void ValidateGltf(const std::string& path, bool loadAnimations)
		{
			std::string extension = std::filesystem::path(path).extension().string();
			for (char& character : extension)
				character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
			if (extension != ".gltf" && extension != ".glb") return;

			std::ifstream input(path, std::ios::binary);
			if (!input) throw MakeSkeletonImportError(path, "could not open the file");
			const auto document = extension == ".glb" ? ReadGlbDocument(input, path) : nlohmann::json::parse(input);
			// Assimp may synthesize names and discard the original sampler interpolation.
			if (loadAnimations && document.contains("animations"))
			{
				for (const auto& clip : document.at("animations"))
				{
					const auto name = clip.value("name", "");
					if (name.empty()) throw std::runtime_error("Unnamed glTF animation in '" + path + "'");
					for (const auto& sampler : clip.at("samplers"))
						if (sampler.value("interpolation", "LINEAR") != "LINEAR")
							throw std::runtime_error("Animation '" + name + "' in '" + path +
							                         "' requires baked LINEAR keys");
				}
			}
			const auto skins = document.find("skins");
			if (skins == document.end() || !skins->is_array()) return;

			// Assimp 6.0.4 dereferences the optional accessor and reads one matrix per skin joint.
			const auto accessors = document.find("accessors");
			for (size_t index = 0; index < skins->size(); ++index)
			{
				const auto& skin = (*skins)[index];
				const std::string skinLabel = "glTF skin " + std::to_string(index);
				const auto inverseBinds = skin.find("inverseBindMatrices");
				const auto joints = skin.find("joints");
				if (inverseBinds == skin.end() || !inverseBinds->is_number_unsigned())
					throw MakeSkeletonImportError(path, skinLabel + " requires inverseBindMatrices for Assimp");
				const auto accessorIndex = inverseBinds->get<uint64_t>();
				if (accessors == document.end() || !accessors->is_array() || accessorIndex >= accessors->size() ||
				    joints == skin.end() || !joints->is_array())
					throw MakeSkeletonImportError(path, "invalid inverseBindMatrices accessor for " + skinLabel);
				const auto& accessor = (*accessors)[static_cast<size_t>(accessorIndex)];
				const auto type = accessor.find("type");
				const auto component = accessor.find("componentType");
				constexpr uint32_t kGltfFloat = 5126;
				if (type == accessor.end() || *type != "MAT4" || component == accessor.end() ||
				    !component->is_number_unsigned() || *component != kGltfFloat)
					throw MakeSkeletonImportError(path, "inverseBindMatrices must contain float MAT4 values for " +
					                                        skinLabel);
				const auto count = accessor.find("count");
				if (count == accessor.end() || !count->is_number_unsigned() || count->get<uint64_t>() < joints->size())
					throw MakeSkeletonImportError(path, skinLabel + " has fewer inverse bind matrices than joints");
			}
		}

		bool IsFinite(const glm::mat4& matrix)
		{
			for (glm::length_t column = 0; column < matrix.length(); ++column)
			{
				if (glm::any(glm::isnan(matrix[column])) || glm::any(glm::isinf(matrix[column]))) return false;
			}
			return true;
		}

		void IndexSceneNodes(const aiNode& node, SceneNodes& nodes)
		{
			const auto [entry, inserted] = nodes.try_emplace(node.mName.C_Str(), &node);
			if (!inserted) entry->second = nullptr;
			for (unsigned index = 0; index < node.mNumChildren; ++index) IndexSceneNodes(*node.mChildren[index], nodes);
		}

		SkeletonNodes CollectSkeletonNodes(const aiScene& scene, const std::string& path)
		{
			SceneNodes sceneNodes;
			IndexSceneNodes(*scene.mRootNode, sceneNodes);

			SkeletonNodes skeletonNodes;
			for (unsigned meshIndex = 0; meshIndex < scene.mNumMeshes; ++meshIndex)
			{
				const aiMesh& mesh = *scene.mMeshes[meshIndex];
				for (unsigned slot = 0; slot < mesh.mNumBones; ++slot)
				{
					const char* name = mesh.mBones[slot]->mName.C_Str();
					const auto nodeEntry = sceneNodes.find(name);
					if (nodeEntry == sceneNodes.end())
						throw MakeSkeletonImportError(path, std::string{"missing node for bone '"} + name + "'");
					if (nodeEntry->second == nullptr)
						throw MakeSkeletonImportError(path, std::string{"ambiguous node name for bone '"} + name + "'");

					const aiNode* node = nodeEntry->second;
					while (node != nullptr && skeletonNodes.insert(node).second) node = node->mParent;
				}
			}
			return skeletonNodes;
		}

		ozz::math::Transform ReadRestTransform(const aiNode& node, const std::string& path)
		{
			aiVector3D scale;
			aiQuaternion rotation;
			aiVector3D translation;
			node.mTransformation.Decompose(scale, rotation, translation);

			const glm::vec3 localScale(scale.x, scale.y, scale.z);
			const glm::vec3 localTranslation(translation.x, translation.y, translation.z);
			const glm::quat localRotation = glm::normalize(glm::quat(rotation.w, rotation.x, rotation.y, rotation.z));
			const glm::mat4 source = SkeletalImport::ToGlm(node.mTransformation);
			const glm::mat4 rest = glm::translate(glm::mat4(1.0f), localTranslation) * glm::mat4_cast(localRotation) *
			                       glm::scale(glm::mat4(1.0f), localScale);
			const char* name = node.mName.C_Str();
			if (!IsFinite(source) || !IsFinite(rest))
				throw MakeSkeletonImportError(path, std::string{"non-finite local transform for joint '"} + name + "'");

			constexpr float kTransformTolerance = 1.0e-5f;
			for (glm::length_t column = 0; column < rest.length(); ++column)
			{
				const glm::vec4 tolerance = kTransformTolerance * glm::max(glm::abs(source[column]), glm::vec4(1.0f));
				if (!glm::all(glm::lessThanEqual(glm::abs(source[column] - rest[column]), tolerance)))
					throw MakeSkeletonImportError(path, std::string{"invalid local TRS for joint '"} + name + "'");
			}

			return {{localTranslation.x, localTranslation.y, localTranslation.z},
			        {localRotation.x, localRotation.y, localRotation.z, localRotation.w},
			        {localScale.x, localScale.y, localScale.z}};
		}

		ozz::animation::offline::RawSkeleton::Joint BuildJoint(const aiNode& node, const SkeletonNodes& skeletonNodes,
		                                                       const std::string& path)
		{
			ozz::animation::offline::RawSkeleton::Joint joint;
			joint.name = node.mName.C_Str();
			joint.transform = ReadRestTransform(node, path);
			for (unsigned index = 0; index < node.mNumChildren; ++index)
			{
				const aiNode* child = node.mChildren[index];
				if (skeletonNodes.contains(child)) joint.children.push_back(BuildJoint(*child, skeletonNodes, path));
			}
			return joint;
		}

		eastl::vector<MeshSkinBinding> ReadMeshSkins(const aiScene& scene, const ozz::animation::Skeleton& skeleton,
		                                             const std::string& path)
		{
			JointIndices jointIndices;
			const auto names = skeleton.joint_names();
			for (int index = 0; index < skeleton.num_joints(); ++index)
			{
				const char* name = names[index];
				if (!jointIndices.try_emplace(name, static_cast<JointIndex>(index)).second)
					throw MakeSkeletonImportError(path, std::string{"duplicate joint name '"} + name + "'");
			}

			eastl::vector<MeshSkinBinding> meshSkins;
			for (unsigned meshIndex = 0; meshIndex < scene.mNumMeshes; ++meshIndex)
			{
				const aiMesh& mesh = *scene.mMeshes[meshIndex];
				if (!mesh.HasBones()) continue;

				MeshSkinBinding& skin = meshSkins.emplace_back();
				skin.meshIndex = meshIndex;
				skin.joints.reserve(mesh.mNumBones);
				for (unsigned slot = 0; slot < mesh.mNumBones; ++slot)
				{
					const aiBone& bone = *mesh.mBones[slot];
					const char* name = bone.mName.C_Str();
					const auto joint = jointIndices.find(name);
					if (joint == jointIndices.end())
						throw MakeSkeletonImportError(path,
						                              std::string{"missing skeleton joint for bone '"} + name + "'");
					const glm::mat4 inverseBind = SkeletalImport::ToGlm(bone.mOffsetMatrix);
					if (!IsFinite(inverseBind) || glm::determinant(glm::dmat4(inverseBind)) == 0.0)
						throw MakeSkeletonImportError(path, std::string{"invalid inverse bind matrix for bone '"} +
						                                        name + "'");
					skin.joints.push_back({joint->second, inverseBind});
				}
			}
			return meshSkins;
		}
	} // namespace

	glm::mat4 SkeletalImport::ToGlm(const aiMatrix4x4& matrix)
	{
		return glm::mat4({matrix.a1, matrix.b1, matrix.c1, matrix.d1}, {matrix.a2, matrix.b2, matrix.c2, matrix.d2},
		                 {matrix.a3, matrix.b3, matrix.c3, matrix.d3}, {matrix.a4, matrix.b4, matrix.c4, matrix.d4});
	}

	const aiScene& SkeletalImport::ReadScene(Assimp::Importer& importer, const std::string& path, SceneContent content)
	{
		if (!std::filesystem::exists(path)) throw MakeSkeletonImportError(path, "file does not exist");
		ValidateGltf(path, content == SceneContent::AnimatedModel);

		// Prepare renderable geometry while retaining node transforms and mesh skin bindings.
		unsigned flags = aiProcess_ValidateDataStructure;
		if (content != SceneContent::Skeleton)
			flags |= aiProcess_Triangulate | aiProcess_GenSmoothNormals | aiProcess_FlipUVs;
		const aiScene* scene = importer.ReadFile(path, flags);
		if (scene == nullptr || scene->mRootNode == nullptr)
			throw MakeSkeletonImportError(path, importer.GetErrorString());
		return *scene;
	}

	ImportedSkeleton SkeletalImport::BuildSkeleton(const aiScene& scene, const std::string& path)
	{
		const SkeletonNodes skeletonNodes = CollectSkeletonNodes(scene, path);
		if (skeletonNodes.empty()) throw MakeSkeletonImportError(path, "no skinned meshes");
		if (skeletonNodes.size() > ozz::animation::Skeleton::kMaxJoints)
			throw MakeSkeletonImportError(path, "joint count exceeds the ozz-animation limit");

		ozz::animation::offline::RawSkeleton rawSkeleton;
		rawSkeleton.roots.push_back(BuildJoint(*scene.mRootNode, skeletonNodes, path));
		auto skeleton = ozz::animation::offline::SkeletonBuilder{}(rawSkeleton);
		if (!skeleton) throw MakeSkeletonImportError(path, "ozz-animation could not build the skeleton");

		auto meshSkins = ReadMeshSkins(scene, *skeleton, path);
		return ImportedSkeleton(std::move(*skeleton), std::move(meshSkins));
	}

	ImportedSkeleton LoadSkeletonFromFile(const std::string& path)
	{
		NENE_PROFILE_SCOPE("Skeleton Load");
		NENE_PROFILE_ZONE_TEXT(path.data(), path.size());
		Assimp::Importer importer;
		return SkeletalImport::BuildSkeleton(
		    SkeletalImport::ReadScene(importer, path, SkeletalImport::SceneContent::Skeleton), path);
	}

} // namespace NeneEngine
