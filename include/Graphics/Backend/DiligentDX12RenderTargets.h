// DiligentDX12RenderTargets.h

#pragma once

#include "Graphics/Runtime/RenderTypes.h"

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/TextureView.h"

#include <EASTL/unordered_map.h>

namespace NeneEngine
{

	struct DiligentDX12SharedDevice;

	class DiligentDX12RenderTargets
	{
	  public:
		struct OffscreenTarget
		{
			Diligent::RefCntAutoPtr<Diligent::ITexture> color;
			Diligent::RefCntAutoPtr<Diligent::ITexture> depth;
			Diligent::RefCntAutoPtr<Diligent::ITextureView> renderTargetView;
			Diligent::RefCntAutoPtr<Diligent::ITextureView> imguiView;
		};

		[[nodiscard]] RenderTarget Create(const DiligentDX12SharedDevice& shared, uint32_t width, uint32_t height);
		void Destroy(RenderTargetId target);
		void SetActive(RenderTargetId target);
		void Clear();

		[[nodiscard]] RenderTargetId GetActiveId() const { return m_activeTarget; }
		[[nodiscard]] const OffscreenTarget* FindActive() const { return Find(m_activeTarget); }

		[[nodiscard]] RenderTargetImage ReadPixels(const DiligentDX12SharedDevice& shared, RenderTargetId target) const;
		[[nodiscard]] uintptr_t GetTextureHandle(RenderTargetId target) const;

	  private:
		[[nodiscard]] const OffscreenTarget* Find(RenderTargetId target) const;

		eastl::unordered_map<uint32_t, OffscreenTarget> m_renderTargets;
		RenderTargetId m_activeTarget{};
		uint32_t m_nextTargetId = 1;
	};

} // namespace NeneEngine
