// DiligentDX12TextureViews.h

#pragma once

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsAccessories/interface/GraphicsAccessories.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/TextureView.h"

namespace NeneEngine::DiligentDX12TextureViews
{

	inline Diligent::TEXTURE_FORMAT ColorStorageFormat(Diligent::TEXTURE_FORMAT format)
	{
		using namespace Diligent;

		// Typeless storage allows a linear-sampling scene SRV and an encoded-color UI SRV.
		switch (format)
		{
		using namespace Diligent;

		case TEX_FORMAT_RGBA8_UNORM_SRGB:
			return TEX_FORMAT_RGBA8_TYPELESS;
		case TEX_FORMAT_BGRA8_UNORM_SRGB:
			return TEX_FORMAT_BGRA8_TYPELESS;
		case TEX_FORMAT_BGRX8_UNORM_SRGB:
			return TEX_FORMAT_BGRX8_TYPELESS;
		case TEX_FORMAT_BC1_UNORM_SRGB:
			return TEX_FORMAT_BC1_TYPELESS;
		case TEX_FORMAT_BC2_UNORM_SRGB:
			return TEX_FORMAT_BC2_TYPELESS;
		case TEX_FORMAT_BC3_UNORM_SRGB:
			return TEX_FORMAT_BC3_TYPELESS;
		case TEX_FORMAT_BC7_UNORM_SRGB:
			return TEX_FORMAT_BC7_TYPELESS;
		default:
			return format;
		}
	}

	inline Diligent::RefCntAutoPtr<Diligent::ITextureView> CreateColorView(
	    Diligent::ITexture& texture, Diligent::TEXTURE_VIEW_TYPE type, Diligent::TEXTURE_FORMAT format)
	{
		using namespace Diligent;

		TextureViewDesc desc{};
		desc.ViewType = type;
		desc.Format = format;
		RefCntAutoPtr<ITextureView> view;
		texture.CreateView(desc, &view);
		return view;
	}

	inline Diligent::TEXTURE_FORMAT ImGuiSamplingFormat(Diligent::TEXTURE_FORMAT textureFormat,
	                                                    Diligent::TEXTURE_FORMAT framebufferFormat)
	{
		using namespace Diligent;

		// Diligent's ImGui AUTO mode already decodes sRGB in its pixel shader.
		// Sample encoded bytes here so the same conversion is not also done by the SRV.
		return IsSRGBFormat(framebufferFormat) ? SRGBFormatToUnorm(textureFormat) : textureFormat;
	}

} // namespace NeneEngine::DiligentDX12TextureViews
