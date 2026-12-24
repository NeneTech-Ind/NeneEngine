// SkeletonImportTests.cpp

#include "Core/ResourceManager.h"
#include "Graphics/Loaders/AnimatedModelLoader.h"
#include "Graphics/Loaders/MeshLoader.h"
#include "Graphics/Loaders/ResourceLoaderRegistration.h"
#include "Graphics/Loaders/SkeletonLoader.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <ozz/animation/runtime/skeleton_utils.h>
#include <stdexcept>
#include <string>
#include <string_view>

namespace NeneEngine
{
	namespace
	{
		void Require(bool condition, const std::string& message)
		{
			if (!condition) throw std::runtime_error(message);
		}

		void CheckMatrix(const glm::mat4& actual, const glm::mat4& expected, const char* label)
		{
			for (int i = 0; i < 4; ++i)
				Require(glm::all(glm::lessThan(glm::abs(actual[i] - expected[i]), glm::vec4(1e-5f))), label);
		}

		void TestSkeleton(const std::string& path, float offset)
		{
			const auto resource = ResourceManager::GetInstance().Load<ImportedSkeleton>(path);
			Require(resource != nullptr, "Cannot load " + path);
			const auto& model = resource->GetData();
			const auto& skeleton = model.GetSkeleton();
			Require(skeleton.num_joints() == 2 && std::string_view(skeleton.joint_names()[0]) == "root" &&
			            std::string_view(skeleton.joint_names()[1]) == "tip",
			        "Unexpected joint order");
			Require(skeleton.joint_parents()[0] == -1 && skeleton.joint_parents()[1] == 0, "Invalid parents");
			const auto& skins = model.GetMeshSkins();
			Require(skins.size() == 1 && skins[0].meshIndex == 0 && skins[0].joints.size() == 2,
			        "Invalid mesh binding");
			const auto& joints = skins[0].joints;
			Require(joints[0].jointIndex == 1 && joints[1].jointIndex == 0, "Invalid skin slot remap");
			CheckMatrix(joints[1].inverseBindMatrix, glm::translate(glm::mat4(1), {-1, -2, 0}), "root inverse bind");
			CheckMatrix(joints[0].inverseBindMatrix,
			            glm::mat4({0, -1, 0, 0}, {1, 0, 0, 0}, {0, 0, 1, 0}, {-3, 1, 0, 1}), "tip inverse bind");
			const auto globals = ozz::animation::GetRestPoseModelSpace(skeleton);
			glm::mat4 tip;
			for (int i = 0; i < 4; ++i) ozz::math::StorePtrU(globals[1].cols[i], &tip[i].x);
			CheckMatrix(tip * joints[0].inverseBindMatrix, glm::translate(glm::mat4(1), {0, offset, 0}),
			            "rest pose skinning");
		}

		void TestSkeletons()
		{
			TestSkeleton(NENE_TEST_FIXTURE_DIR "/two-bone-skin.gltf", 0);
			TestSkeleton(NENE_TEST_FIXTURE_DIR "/two-bone-skin-offset-rest.gltf", 1);
			Require(!ResourceManager::GetInstance().Load<ImportedSkeleton>(NENE_TEST_FIXTURE_DIR
			                                                               "/two-bone-skin-no-inverse-bind.gltf"),
			        "Missing inverse binds accepted");
			Require(LoadMeshPartsFromFile(NENE_TEST_FIXTURE_DIR "/translated-mesh-parts.gltf").parts.size() == 2,
			        "Static mesh regression");
			std::cout << "[PASS] Joint order, parents, skin slots, inverse binds, rest poses and static meshes\n";
		}

		void CheckInfluence(const SkinnedMeshPart& part, size_t vertex, JointIndex index, float weight)
		{
			const auto influences = part.GetVertexInfluences(vertex);
			Require(
			    std::any_of(influences.begin(), influences.end(), [index, weight](const VertexInfluence& influence)
			                { return influence.jointIndex == index && std::abs(influence.weight - weight) < 1e-6f; }),
			    "Unexpected weight at vertex " + std::to_string(vertex) + " for joint " + std::to_string(index));
		}

		void TestVertexInfluences()
		{
			const auto resource =
			    ResourceManager::GetInstance().Load<ImportedSkinnedModel>(NENE_TEST_FIXTURE_DIR "/two-bone-skin.gltf");
			Require(resource != nullptr, "Could not load a skinned model without clips");
			const auto& model = resource->GetData();
			const auto& parts = model.GetMeshParts();
			Require(parts.size() == 1 && parts[0].meshIndex == 0 && parts[0].geometry.data.vertices.size() == 3,
			        "Unexpected two-bone mesh");
			const auto& part = parts[0];
			Require(part.geometry.data.vertices[0].position == glm::vec3(1, 2, 0),
			        "Vertex was transformed during import");
			Require(part.HasSkin() && part.GetVertexInfluences(0).size() == 1 &&
			            part.GetVertexInfluences(1).size() == 1 && part.GetVertexInfluences(2).size() == 2 &&
			            part.GetVertexInfluences(3).empty(),
			        "Unexpected number of influences");
			CheckInfluence(part, 0, 0, 1.0f);
			CheckInfluence(part, 1, 1, 1.0f);
			CheckInfluence(part, 2, 0, 0.5f);
			CheckInfluence(part, 2, 1, 0.5f);

			const auto& nodes = model.GetNodes();
			Require(nodes.size() == 3 && nodes[0].name == "root" && nodes[0].parentIndex == -1 &&
			            nodes[1].name == "tip" && nodes[1].parentIndex == 0 && nodes[2].name == "mesh" &&
			            nodes[2].parentIndex == 0 && nodes[2].meshIndices.size() == 1 &&
			            nodes[2].meshIndices[0] == part.meshIndex,
			        "Mesh attachment or hierarchy lost");
			CheckMatrix(nodes[0].localTransform, glm::translate(glm::mat4(1), {1, 2, 0}), "Root local transform lost");
			std::cout << "[PASS] Two-bone mesh has the expected vertex weights and node transforms\n";
		}

		void TestAnimatedModel()
		{
			const auto resource = ResourceManager::GetInstance().Load<ImportedAnimatedModel>(
			    NENE_TEST_ASSET_DIR "/models/momosuzu_nene_posed/momosuzu_nene.gltf");
			Require(resource != nullptr, "Could not load the animated demo character");
			const auto& animated = resource->GetData();
			Require(animated.FindClip("Idle") && animated.FindClip("Move") && animated.FindClip("Action"),
			        "Missing demo clips");
			const auto& model = animated.GetSkinnedModel();
			const int jointCount = model.GetSkeleton().GetSkeleton().num_joints();
			size_t skinnedVertices = 0;
			for (const auto& part : model.GetMeshParts())
			{
				if (!part.HasSkin()) continue;
				const size_t vertexCount = part.geometry.data.vertices.size();
				skinnedVertices += vertexCount;
				Require(part.influenceOffsets.size() == vertexCount + 1, "Influence and vertex counts differ");
				for (size_t vertex = 0; vertex < vertexCount; ++vertex)
				{
					double sum = 0.0;
					for (const auto& influence : part.GetVertexInfluences(vertex))
					{
						Require(influence.jointIndex < jointCount && influence.weight > 0.0f,
						        "Invalid influence on the demo character");
						sum += influence.weight;
					}
					Require(std::abs(sum - 1.0) < 1e-6, "Demo character vertex weights are not normalized");
				}
			}
			Require(skinnedVertices != 0, "Demo character has no skinned vertices");
			std::cout << "[PASS] Nene has " << skinnedVertices << " skinned vertices and three named clips\n";
		}

		void InspectSkeleton(const std::string& path)
		{
			const auto model = LoadSkinnedModelFromFile(path);
			const auto& importedSkeleton = model.GetSkeleton();
			const auto& skeleton = importedSkeleton.GetSkeleton();
			for (int i = 0; i < skeleton.num_joints(); ++i)
				std::cout << i << " " << skeleton.joint_names()[i] << " parent=" << skeleton.joint_parents()[i] << '\n';
			for (const auto& skin : importedSkeleton.GetMeshSkins())
			{
				size_t slot = 0;
				for (const auto& joint : skin.joints)
				{
					std::cout << "Mesh " << skin.meshIndex << " slot " << slot++ << " -> joint " << joint.jointIndex
					          << " inverse bind\n";
					for (int row = 0; row < 4; ++row)
					{
						for (int col = 0; col < 4; ++col) std::cout << joint.inverseBindMatrix[col][row] << ' ';
						std::cout << '\n';
					}
				}
			}
			for (const auto& part : model.GetMeshParts())
			{
				if (!part.HasSkin()) continue;
				const size_t vertexCount = part.geometry.data.vertices.size();
				std::cout << "Mesh " << part.meshIndex << " (" << part.geometry.name << "), vertices=" << vertexCount
				          << '\n';
				for (size_t vertex = 0; vertex < vertexCount; ++vertex)
				{
					std::cout << "  Vertex " << vertex;
					for (const auto& influence : part.GetVertexInfluences(vertex))
						std::cout << "  " << skeleton.joint_names()[influence.jointIndex] << " ["
						          << influence.jointIndex << "]=" << influence.weight;
					std::cout << '\n';
				}
			}
		}
	} // namespace
} // namespace NeneEngine

int main(int argc, char** argv)
{
	using namespace NeneEngine;
	try
	{
		RegisterGraphicsResourceLoaders(ResourceManager::GetInstance());
		if (argc == 1)
		{
			TestSkeletons();
			TestVertexInfluences();
			TestAnimatedModel();
		}
		else if (argc == 3 && std::string_view(argv[1]) == "--inspect")
			InspectSkeleton(argv[2]);
		else
			throw std::runtime_error("Usage: NeneAnimationTests [--inspect FILE]");
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << "[FAIL] " << error.what() << '\n';
		return 1;
	}
}
