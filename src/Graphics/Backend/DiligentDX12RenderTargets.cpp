// DiligentDX12RenderTargets.cpp

#include "Graphics/Backend/DiligentDX12RenderTargets.h"

#include "DiligentDX12TextureViews.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/SwapChain.h"

#include "Core/NeneLogger.h"
#include "Core/Profiler.h"
#include "Graphics/Backend/DiligentDX12SharedDevice.h"
#include "Graphics/Backend/ScopedRenderDebugGroup.h"

#include <cstring>
#include <stdexcept>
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

	RenderTargetImage DiligentDX12RenderTargets::ReadPixels(const DiligentDX12SharedDevice& shared,
	                                                        RenderTargetId target) const
	{
		const auto* found = Find(target);
		if (!found || !shared.immediateContext)
			throw std::runtime_error("ReadRenderTarget requires a completed frame and a valid target");
		const auto& source = found->color;
		auto desc = source->GetDesc();
		if (shared.colorBufferFormat != TEX_FORMAT_RGBA8_UNORM &&
		    shared.colorBufferFormat != TEX_FORMAT_RGBA8_UNORM_SRGB)
			throw std::runtime_error("ReadRenderTarget supports RGBA8 targets only");
		desc.Name = "Render target readback";
		desc.Format = shared.colorBufferFormat;
		desc.BindFlags = BIND_NONE;
		desc.Usage = USAGE_STAGING;
		desc.CPUAccessFlags = CPU_ACCESS_READ;
		RefCntAutoPtr<ITexture> staging;
		shared.device->CreateTexture(desc, nullptr, &staging);
		if (!staging) throw std::runtime_error("Could not create render target readback texture");
		RenderTargetImage image{desc.Width, desc.Height};
		const size_t rowBytes = static_cast<size_t>(image.width) * 4;
		image.pixels.resize(rowBytes * image.height);
		auto& context = *shared.immediateContext;
		context.SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
		context.CopyTexture(CopyTextureAttribs{source, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, staging,
		                                       RESOURCE_STATE_TRANSITION_MODE_TRANSITION});
		context.WaitForIdle();
		MappedTextureSubresource mapped;
		context.MapTextureSubresource(staging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
		if (!mapped.pData) throw std::runtime_error("Could not map render target readback texture");
		if (mapped.Stride < rowBytes)
		{
			context.UnmapTextureSubresource(staging, 0, 0);
			throw std::runtime_error("Invalid render target readback row pitch");
		}
		for (uint32_t row = 0; row < image.height; ++row)
			std::memcpy(image.pixels.data() + row * rowBytes,
			            static_cast<const uint8_t*>(mapped.pData) + row * mapped.Stride, rowBytes);
		context.UnmapTextureSubresource(staging, 0, 0);
		return image;
	}

	uintptr_t DiligentDX12RenderTargets::GetTextureHandle(RenderTargetId target) const
	{
		const auto* found = Find(target);
		return found ? reinterpret_cast<uintptr_t>(found->imguiView.RawPtr()) : 0;
	}

	bool DiligentDX12RenderTargets::BindAndClear(IDeviceContext& context, ISwapChain* swapChain,
	                                             const glm::vec4& clearColor, IRenderAdapter& debugRenderer) const
	{
		ITextureView* renderTargetView = nullptr;
		ITextureView* depthStencilView = nullptr;
		if (const auto* target = FindActive())
		{
			renderTargetView = target->renderTargetView;
			depthStencilView = target->depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL);
		}
		else if (swapChain)
		{
			renderTargetView = swapChain->GetCurrentBackBufferRTV();
			depthStencilView = swapChain->GetDepthBufferDSV();
		}
		if (renderTargetView == nullptr)
		{
			NENE_LOG_WARN("DiligentDX12Adapter: current back buffer RTV is missing");
			return false;
		}

		context.SetRenderTargets(1, &renderTargetView, depthStencilView, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		NENE_PROFILE_SCOPE("Clear Targets");
		ScopedRenderDebugGroup clearGroup(debugRenderer, "Clear Targets");
		const float rgba[] = {clearColor.r, clearColor.g, clearColor.b, clearColor.a};
		context.ClearRenderTarget(renderTargetView, rgba, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		if (depthStencilView != nullptr)
			context.ClearDepthStencil(depthStencilView, CLEAR_DEPTH_FLAG, 1.0f, 0,
			                          RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		else
			NENE_LOG_WARN("DiligentDX12Adapter: depth buffer DSV is missing");
		return true;
	}

	bool DiligentDX12RenderTargets::SetViewport(IDeviceContext& context, ISwapChain* swapChain, uint32_t& width,
	                                            uint32_t& height) const
	{
		const auto* target = FindActive();
		if (!target && !swapChain) return false;
		width = target ? target->color->GetDesc().Width : swapChain->GetDesc().Width;
		height = target ? target->color->GetDesc().Height : swapChain->GetDesc().Height;
		Viewport viewport{};
		viewport.Width = static_cast<float>(width);
		viewport.Height = static_cast<float>(height);
		viewport.MinDepth = 0.0f;
		viewport.MaxDepth = 1.0f;
		context.SetViewports(1, &viewport, width, height);
		return true;
	}

	void DiligentDX12RenderTargets::PrepareUiTarget(IDeviceContext& context, ISwapChain* swapChain,
	                                                IRenderAdapter& debugRenderer) const
	{
		const auto* target = FindActive();
		if (!target || !swapChain) return;

		NENE_PROFILE_SCOPE("Prepare UI Target");
		ScopedRenderDebugGroup uiTargetGroup(debugRenderer, "Prepare UI Target");
		// Unbind before sampling the scene in ImGui, then restore the full-window UI target.
		ITextureView* backBuffer = swapChain->GetCurrentBackBufferRTV();
		context.SetRenderTargets(1, &backBuffer, swapChain->GetDepthBufferDSV(),
		                         RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		StateTransitionDesc barrier(target->color, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_SHADER_RESOURCE,
		                            STATE_TRANSITION_FLAG_UPDATE_STATE);
		context.TransitionResourceState(barrier);
		const float background[] = {0.08f, 0.08f, 0.08f, 1.0f};
		context.ClearRenderTarget(backBuffer, background,
		                         RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
	}

	const DiligentDX12RenderTargets::OffscreenTarget* DiligentDX12RenderTargets::Find(RenderTargetId target) const
	{
		const auto it = m_renderTargets.find(target.value);
		return it == m_renderTargets.end() ? nullptr : &it->second;
	}

} // namespace NeneEngine
