// DiligentDX12RenderTargets.cpp

#include "Graphics/Backend/DiligentDX12RenderTargets.h"

#include "DiligentDX12TextureViews.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"

#include <utility>

namespace NeneEngine
{

	using namespace Diligent;
	using namespace DiligentDX12TextureViews;

	RenderTarget DiligentDX12RenderTargets::Create(const DiligentDX12SharedDevice& shared, uint32_t width, uint32_t height)
	{
		if (!shared.IsDeviceReady("CreateRenderTarget") || width == 0 || height == 0) return {};
		TextureDesc desc{};
		desc.Name = "Editor render target";
		desc.Type = RESOURCE_DIM_TEX_2D;
		desc.Width = width;
		desc.Height = height;
		desc.Format = ColorStorageFormat(shared.colorBufferFormat);
		desc.ClearValue.Format = shared.colorBufferFormat;
		desc.BindFlags = BIND_RENDER_TARGET | BIND_SHADER_RESOURCE;
		OffscreenTarget target;
		shared.device->CreateTexture(desc, nullptr, &target.color);
		if (!target.color) return {};
		target.renderTargetView =
		    CreateColorView(*target.color, TEXTURE_VIEW_RENDER_TARGET, shared.colorBufferFormat);
		target.imguiView =
		    CreateColorView(*target.color, TEXTURE_VIEW_SHADER_RESOURCE,
		                    ImGuiSamplingFormat(shared.colorBufferFormat, shared.colorBufferFormat));
		desc.Name = "Editor render target depth";
		desc.Format = shared.depthBufferFormat;
		desc.ClearValue.Format = shared.depthBufferFormat;
		desc.BindFlags = BIND_DEPTH_STENCIL;
		shared.device->CreateTexture(desc, nullptr, &target.depth);
		if (!target.renderTargetView || !target.imguiView || !target.depth) return {};
		const RenderTargetId id{m_nextTargetId++};
		m_renderTargets.emplace(id.value, std::move(target));
		return {id, width, height};
	}

	void DiligentDX12RenderTargets::Destroy(RenderTargetId target)
	{
		if (m_activeTarget == target) m_activeTarget = {};
		m_renderTargets.erase(target.value);
	}

	void DiligentDX12RenderTargets::SetActive(RenderTargetId target)
	{
		m_activeTarget = Find(target) ? target : RenderTargetId{};
	}

	void DiligentDX12RenderTargets::Clear()
	{
		m_activeTarget = {};
		m_renderTargets.clear();
	}

	const DiligentDX12RenderTargets::OffscreenTarget* DiligentDX12RenderTargets::Find(RenderTargetId target) const
	{
		const auto it = m_renderTargets.find(target.value);
		return it == m_renderTargets.end() ? nullptr : &it->second;
	}

} // namespace NeneEngine
