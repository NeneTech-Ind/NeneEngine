// DiligentDX12Resources.h

#pragma once

#include "Graphics/Runtime/RenderTypes.h"

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/TextureView.h"

#include <array>

namespace NeneEngine
{
	struct DiligentDX12SharedDevice;
}

namespace NeneEngine::DiligentDX12Resources
{
	inline constexpr uint32_t SkinVertexStride = 40;
	inline constexpr uint32_t SkinInfluenceRangeOffset = 32;

	struct UploadedMesh
	{
		Diligent::RefCntAutoPtr<Diligent::IBuffer> vertexBuffer;
		Diligent::RefCntAutoPtr<Diligent::IBuffer> indexBuffer;
		uint32_t indexCount = 0;
	};

	struct UploadedSkinGeometry final : IGPUSkinGeometry
	{
		eastl::weak_ptr<const DiligentDX12SharedDevice> domain;
		UploadedMesh mesh;
		Diligent::RefCntAutoPtr<Diligent::IBuffer> influenceBuffer;
		uint32_t vertexCount = 0;
		uint32_t influenceCount = 0;
		uint32_t paletteCount = 0;
	};

	struct UploadedTexture
	{
		Diligent::RefCntAutoPtr<Diligent::ITexture> texture;
		Diligent::RefCntAutoPtr<Diligent::ITextureView> shaderResourceView;
		Diligent::RefCntAutoPtr<Diligent::ITextureView> imguiView;
		TextureFilterMode filterMode = TextureFilterMode::Linear;
		TextureAddressMode addressMode = TextureAddressMode::Wrap;
	};

	constexpr size_t GetSamplerVariantIndex(TextureFilterMode filterMode, TextureAddressMode addressMode)
	{
		return (addressMode == TextureAddressMode::Clamp ? 2 : 0) +
		       (filterMode == TextureFilterMode::Nearest ? 1 : 0);
	}

	struct UploadedShaderProgram
	{
		static constexpr size_t SamplerVariantCount = 4;

		std::array<Diligent::RefCntAutoPtr<Diligent::IPipelineState>, SamplerVariantCount> pipelineStates;
		std::array<Diligent::RefCntAutoPtr<Diligent::IPipelineState>, SamplerVariantCount> skinPipelineStates;
	};

} // namespace NeneEngine::DiligentDX12Resources
