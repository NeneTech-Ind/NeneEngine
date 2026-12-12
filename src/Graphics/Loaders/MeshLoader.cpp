// MeshLoader.cpp

#include "Graphics/Loaders/MeshLoader.h"

#include "Core/PathResolver.h"
#include "Core/Profiler.h"
#include "Graphics/Runtime/GeometryBounds.h"
#include "MeshImport.h"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <filesystem>
#include <stdexcept>
#include <string>

namespace NeneEngine
{
	namespace
	{
		constexpr unsigned kMeshImportFlags = aiProcess_Triangulate | aiProcess_JoinIdenticalVertices |
		                                      aiProcess_PreTransformVertices | aiProcess_GenSmoothNormals |
		                                      aiProcess_ImproveCacheLocality | aiProcess_ValidateDataStructure |
		                                      aiProcess_FlipUVs;

		void AppendAssimpMesh(const aiMesh& mesh, MeshData& meshData)
		{
			const uint32_t baseVertex = static_cast<uint32_t>(meshData.vertices.size());
			meshData.vertices.reserve(meshData.vertices.size() + mesh.mNumVertices);

			for (unsigned vertexIndex = 0; vertexIndex < mesh.mNumVertices; ++vertexIndex)
			{
				Vertex vertex{};

				if (mesh.HasPositions())
				{
					const aiVector3D& position = mesh.mVertices[vertexIndex];
					vertex.position = {position.x, position.y, position.z};
				}

				if (mesh.HasNormals())
				{
					const aiVector3D& normal = mesh.mNormals[vertexIndex];
					vertex.normal = {normal.x, normal.y, normal.z};
				}

				if (mesh.HasTextureCoords(0))
				{
					const aiVector3D& uv = mesh.mTextureCoords[0][vertexIndex];
					vertex.uv = {uv.x, uv.y};
				}

				meshData.vertices.push_back(vertex);
			}

			for (unsigned faceIndex = 0; faceIndex < mesh.mNumFaces; ++faceIndex)
			{
				const aiFace& face = mesh.mFaces[faceIndex];
				for (unsigned index = 0; index < face.mNumIndices; ++index)
					meshData.indices.push_back(baseVertex + face.mIndices[index]);
			}
		}

		std::filesystem::path ReadDiffuseTexturePath(const aiScene& scene, const aiMesh& mesh,
		                                             const std::filesystem::path& modelPath)
		{
			if (mesh.mMaterialIndex >= scene.mNumMaterials) return {};

			const aiMaterial* material = scene.mMaterials[mesh.mMaterialIndex];
			if (material == nullptr) return {};

			aiString texturePath;
			if (material->GetTexture(aiTextureType_BASE_COLOR, 0, &texturePath) != AI_SUCCESS &&
			    material->GetTexture(aiTextureType_DIFFUSE, 0, &texturePath) != AI_SUCCESS)
				return {};
			if (texturePath.length == 0) return {};

			return modelPath.parent_path() / PathFromUtf8(texturePath.C_Str());
		}

		std::string ReadMeshPartName(const aiMesh& mesh, unsigned meshIndex)
		{
			if (mesh.mName.length > 0) return mesh.mName.C_Str();
			return "MeshPart" + std::to_string(meshIndex);
		}
	} // namespace

	MeshPart MeshImport::ReadMeshPart(const aiScene& scene, const aiMesh& mesh, unsigned meshIndex,
	                                  const std::filesystem::path& modelPath)
	{
		MeshPart part;
		part.name = ReadMeshPartName(mesh, meshIndex);
		part.diffuseTexturePath = ReadDiffuseTexturePath(scene, mesh, modelPath);
		AppendAssimpMesh(mesh, part.data);
		if (!part.data.vertices.empty() && !part.data.indices.empty()) part.localBounds = ComputeLocalBounds(part.data);
		return part;
	}

	MeshData LoadMeshDataFromFile(const std::string& path)
	{
		NENE_PROFILE_SCOPE("Mesh Load");
		NENE_PROFILE_ZONE_TEXT(path.data(), path.size());

		const auto modelPath = PathFromUtf8(path);
		if (!std::filesystem::exists(modelPath)) throw std::runtime_error("Mesh file does not exist: " + path);

		Assimp::Importer importer;
		// PreTransformVertices bakes Assimp node transforms into vertices for the current single-mesh draw path.
		const aiScene* scene = importer.ReadFile(modelPath.string(), kMeshImportFlags);

		if (scene == nullptr || scene->mRootNode == nullptr)
			throw std::runtime_error("Assimp failed to load mesh '" + path + "': " + importer.GetErrorString());

		if (scene->mNumMeshes == 0) throw std::runtime_error("Assimp loaded scene without meshes: " + path);

		MeshData meshData{};

		for (unsigned meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex)
		{
			const aiMesh* mesh = scene->mMeshes[meshIndex];
			if (mesh == nullptr) continue;
			AppendAssimpMesh(*mesh, meshData);
		}

		if (meshData.vertices.empty() || meshData.indices.empty())
			throw std::runtime_error("Mesh data is empty after loading: " + path);

		return meshData;
	}

	eastl::optional<LocalAabb> ImportedModel::GetLocalBounds(int part) const
	{
		if (part < 0) return localBounds;
		if (static_cast<size_t>(part) >= parts.size()) return eastl::nullopt;
		return parts[part].localBounds;
	}

	ImportedModel LoadMeshPartsFromFile(const std::string& path)
	{
		NENE_PROFILE_SCOPE("Mesh Parts Load");
		NENE_PROFILE_ZONE_TEXT(path.data(), path.size());

		const auto modelPath = PathFromUtf8(path);
		if (!std::filesystem::exists(modelPath)) throw std::runtime_error("Mesh file does not exist: " + path);

		Assimp::Importer importer;
		const aiScene* scene = importer.ReadFile(modelPath.string(), kMeshImportFlags);

		if (scene == nullptr || scene->mRootNode == nullptr)
			throw std::runtime_error("Assimp failed to load mesh '" + path + "': " + importer.GetErrorString());

		if (scene->mNumMeshes == 0) throw std::runtime_error("Assimp loaded scene without meshes: " + path);

		ImportedModel model;
		model.parts.reserve(scene->mNumMeshes);

		for (unsigned meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex)
		{
			const aiMesh* mesh = scene->mMeshes[meshIndex];
			if (mesh == nullptr) continue;

			auto meshPart = MeshImport::ReadMeshPart(*scene, *mesh, meshIndex, modelPath);
			if (meshPart.data.vertices.empty() || meshPart.data.indices.empty()) continue;
			model.parts.push_back(std::move(meshPart));
		}

		if (model.parts.empty()) throw std::runtime_error("Mesh parts are empty after loading: " + path);
		model.localBounds = model.parts.front().localBounds;
		for (const MeshPart& part : model.parts)
		{
			if (!part.localBounds)
			{
				model.localBounds.reset();
				break;
			}
			model.localBounds->min = glm::min(model.localBounds->min, part.localBounds->min);
			model.localBounds->max = glm::max(model.localBounds->max, part.localBounds->max);
		}
		return model;
	}

	Mesh LoadMeshFromFile(const std::string& path)
	{
		Mesh mesh{};
		mesh.data = LoadMeshDataFromFile(path);
		return mesh;
	}

} // namespace NeneEngine
