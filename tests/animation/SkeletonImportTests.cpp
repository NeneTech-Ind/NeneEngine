// SkeletonImportTests.cpp

#include "Core/ResourceManager.h"
#include "Graphics/Loaders/MeshLoader.h"
#include "Graphics/Loaders/ResourceLoaderRegistration.h"
#include "Graphics/Loaders/SkeletonLoader.h"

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

		void InspectSkeleton(const std::string& path)
		{
			const auto model = LoadSkeletonFromFile(path);
			const auto& skeleton = model.GetSkeleton();
			for (int i = 0; i < skeleton.num_joints(); ++i)
				std::cout << i << " " << skeleton.joint_names()[i] << " parent=" << skeleton.joint_parents()[i] << '\n';
			for (const auto& skin : model.GetMeshSkins())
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
			TestSkeletons();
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
