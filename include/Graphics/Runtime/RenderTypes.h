// RenderTypes.h

#pragma once

#include "Graphics/Runtime/LocalAabb.h"

#include <EASTL/optional.h>
#include <EASTL/shared_ptr.h>
#include <EASTL/unordered_map.h>
#include <EASTL/vector.h>
#include <compare>
#include <cstdint>
#include <string>

#include <glm/glm.hpp>

namespace NeneEngine
{
	struct RenderTargetId
	{
		uint32_t value = 0;
		constexpr bool IsValid() const noexcept { return value != 0; }
		auto operator<=>(const RenderTargetId&) const = default;
	};

	struct RenderTarget
	{
		RenderTargetId id{};
		uint32_t width = 0;
		uint32_t height = 0;
		constexpr bool IsValid() const noexcept { return id.IsValid(); }
	};

	struct MeshId
	{
		uint32_t value = 0;

		constexpr bool IsValid() const noexcept { return value != 0; }
		auto operator<=>(const MeshId&) const = default;
	};

	struct MaterialId
	{
		uint32_t value = 0;

		constexpr bool IsValid() const noexcept { return value != 0; }
		auto operator<=>(const MaterialId&) const = default;
	};

	struct TextureId
	{
		uint32_t value = 0;

		constexpr bool IsValid() const noexcept { return value != 0; }
		auto operator<=>(const TextureId&) const = default;
	};

	struct ShaderId
	{
		uint32_t value = 0;

		constexpr bool IsValid() const noexcept { return value != 0; }
		auto operator<=>(const ShaderId&) const = default;
	};

	struct GPUBufferId
	{
		uint32_t value = 0;

		constexpr bool IsValid() const noexcept { return value != 0; }
		auto operator<=>(const GPUBufferId&) const = default;
	};

	enum class PrimitiveType : uint8_t
	{
		Line,
		Triangle,
		Quad,
		Cube,
		// Same geometry as Line but drawn on top of the scene; used for debug visualization only.
		DebugLine
	};

	struct Vertex
	{
		glm::vec3 position = {0.0f, 0.0f, 0.0f};
		glm::vec3 normal = {0.0f, 0.0f, 1.0f};
		glm::vec2 uv = {0.0f, 0.0f};
	};

	struct MeshData
	{
		eastl::vector<Vertex> vertices;
		eastl::vector<uint32_t> indices;
	};

	class IGPUSkinGeometry
	{
	  public:
		virtual ~IGPUSkinGeometry() = default;
	};

	struct GPUMesh
	{
		MeshId meshId{};
		GPUBufferId vertexBufferId{};
		GPUBufferId indexBufferId{};
		uint32_t vertexCount = 0;
		uint32_t indexCount = 0;
		eastl::optional<LocalAabb> localBounds{};

		constexpr bool IsValid() const noexcept { return meshId.IsValid(); }
	};

	struct GPUBuffer
	{
		GPUBufferId bufferId{};
		uint64_t sizeBytes = 0;
		uint32_t elementCount = 0;

		constexpr bool IsValid() const noexcept { return bufferId.IsValid(); }
	};

	enum class TextureFilterMode : uint8_t
	{
		Linear,
		Nearest
	};

	enum class TextureAddressMode : uint8_t
	{
		Wrap,
		Clamp
	};

	struct TextureResource
	{
		std::string path;
		bool isSrgb = true;
		TextureFilterMode filterMode = TextureFilterMode::Linear;
		TextureAddressMode addressMode = TextureAddressMode::Wrap;
	};

	struct GPUTexture
	{
		TextureId textureId{};
		uint32_t width = 0;
		uint32_t height = 0;

		constexpr bool IsValid() const noexcept { return textureId.IsValid(); }
	};

	class ITextureUploadData
	{
	  public:
		virtual ~ITextureUploadData() = default;
	};

	class IMeshUploadData
	{
	  public:
		virtual ~IMeshUploadData() = default;
	};

	class IShaderProgramUploadData
	{
	  public:
		virtual ~IShaderProgramUploadData() = default;
	};

	struct ShaderProgramResource
	{
		std::string vertexPath;
		std::string pixelPath;
		std::string vertexSource;
		std::string pixelSource;
	};

	struct GPUShaderProgram
	{
		ShaderId shaderId{};

		constexpr bool IsValid() const noexcept { return shaderId.IsValid(); }
	};

	struct Mesh
	{
		MeshData data;
		eastl::unordered_map<uintptr_t, GPUMesh> gpuMeshesByRenderer;
	};

	struct Material
	{
		MaterialId materialId{};
		ShaderId shaderId{};
		TextureId textureId{};
		glm::vec4 tint = {1.0f, 1.0f, 1.0f, 1.0f};
	};

	struct SkinDraw
	{
		eastl::shared_ptr<const IGPUSkinGeometry> geometry;
		eastl::shared_ptr<const eastl::vector<glm::mat4>> palette;
	};

	struct RenderItem
	{
		glm::mat4 modelMatrix = glm::mat4(1.0f);
		glm::mat4 viewMatrix = glm::mat4(1.0f);
		glm::mat4 projectionMatrix = glm::mat4(1.0f);
		glm::mat4 viewProjectionMatrix = glm::mat4(1.0f);
		glm::mat4 modelViewProjectionMatrix = glm::mat4(1.0f);
		PrimitiveType primitiveType = PrimitiveType::Triangle;
		MeshId meshId{};
		MaterialId materialId{};
		ShaderId shaderId{};
		TextureId textureId{};
		glm::vec4 tint = {1.0f, 1.0f, 1.0f, 1.0f};
		uint32_t objectCount = 1;
		eastl::shared_ptr<const MeshData> frameMesh;
		eastl::shared_ptr<const SkinDraw> skin;
	};

	struct RenderTargetImage
	{
		uint32_t width = 0;
		uint32_t height = 0;
		eastl::vector<uint8_t> pixels;
	};

	struct RenderSubmissionStats
	{
		uint32_t submittedObjects = 0;
		uint32_t drawCalls = 0;
		uint32_t stateChanges = 0;
		uint32_t debugDrawCalls = 0;
		uint32_t gpuSkinDrawCalls = 0;
		uint32_t frameMeshUploads = 0;
		uint64_t frameMeshUploadBytes = 0;
		uint64_t skinPaletteUploadBytes = 0;
		uint32_t skippedObjects = 0;
		uint32_t width = 0;
		uint32_t height = 0;
		bool completed = false;
		float sortingMs = 0.0f;
		float firstDepth = 0.0f;
		float lastDepth = 0.0f;
	};

} // namespace NeneEngine
