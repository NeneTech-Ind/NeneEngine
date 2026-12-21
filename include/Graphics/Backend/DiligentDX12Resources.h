// DiligentDX12Resources.h

#pragma once

#include "Graphics/Runtime/RenderTypes.h"

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/TextureView.h"

#include <EASTL/unordered_map.h>
#include <array>

namespace NeneEngine::DiligentDX12Resources
{

	struct UploadedMesh
	{
		Diligent::RefCntAutoPtr<Diligent::IBuffer> vertexBuffer;
		Diligent::RefCntAutoPtr<Diligent::IBuffer> indexBuffer;
		uint32_t indexCount = 0;
	};

	struct UploadedTexture
	{
		Diligent::RefCntAutoPtr<Diligent::ITexture> texture;
		Diligent::RefCntAutoPtr<Diligent::ITextureView> shaderResourceView;
		Diligent::RefCntAutoPtr<Diligent::ITextureView> imguiView;
		TextureFilterMode filterMode = TextureFilterMode::Linear;
		TextureAddressMode addressMode = TextureAddressMode::Wrap;
	};

	struct UploadedShaderProgram
	{
		static constexpr size_t SamplerVariantCount = 4;

		std::array<Diligent::RefCntAutoPtr<Diligent::IPipelineState>, SamplerVariantCount> pipelineStates;
		eastl::unordered_map<uint32_t, Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding>> srbsByTexture;
	};

} // namespace NeneEngine::DiligentDX12Resources
