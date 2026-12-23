#include "Graphics/Backend/DiligentDX12FrameSkinPalettes.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"

#include "Core/Profiler.h"

#include <algorithm>
#include <utility>

namespace NeneEngine
{
	using namespace Diligent;

	bool DiligentDX12FrameSkinPalettes::Upload(IRenderDevice& device, IDeviceContext& context,
	                                          eastl::span<const std::span<const glm::mat4>> poses)
	{
		m_ranges.clear();
		constexpr uint32_t maxElements = 1u << 27;
		uint32_t count = 0;
		for (const auto pose : poses)
		{
			if (pose.size() > maxElements - count) return false;
			count += static_cast<uint32_t>(pose.size());
		}
		if (count == 0) return true;

		NENE_PROFILE_SCOPE("Upload Skin Palettes");
		const uint64_t size = count * uint64_t{sizeof(MatrixColumns)};
		const uint64_t capacity = m_buffer ? m_buffer->GetDesc().Size : 0;
		if (capacity < size)
		{
			BufferDesc desc{};
			desc.Name = "Frame Skin Palettes";
			const uint64_t capacityElements = capacity / sizeof(MatrixColumns);
			const auto grown = (std::min)(capacityElements + capacityElements / 2, uint64_t{maxElements});
			desc.Size = (std::max)(uint64_t{count}, grown) * sizeof(MatrixColumns);
			desc.Usage = USAGE_DEFAULT;
			desc.BindFlags = BIND_SHADER_RESOURCE;
			desc.Mode = BUFFER_MODE_STRUCTURED;
			desc.ElementByteStride = sizeof(MatrixColumns);
			RefCntAutoPtr<IBuffer> buffer;
			device.CreateBuffer(desc, nullptr, &buffer);
			if (!buffer || !buffer->GetDefaultView(BUFFER_VIEW_SHADER_RESOURCE)) return false;
			m_buffer = std::move(buffer);
		}

		m_matrices.clear();
		m_matrices.reserve(count);
		m_ranges.reserve(poses.size());
		for (const auto pose : poses)
		{
			m_ranges.push_back({static_cast<uint32_t>(m_matrices.size()), static_cast<uint32_t>(pose.size())});
			for (const auto& matrix : pose)
				m_matrices.push_back({{matrix[0], matrix[1], matrix[2], matrix[3]}});
		}
		// UpdateBuffer stages the bytes and orders the copy on the graphics queue after earlier reads.
		context.UpdateBuffer(m_buffer, 0, size, m_matrices.data(), RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		return true;
	}

	DiligentDX12FrameSkinPalettes::Range DiligentDX12FrameSkinPalettes::GetRange(size_t index) const
	{
		return index < m_ranges.size() ? m_ranges[index] : Range{};
	}

	IBufferView* DiligentDX12FrameSkinPalettes::GetView() const
	{
		return !m_ranges.empty() ? m_buffer->GetDefaultView(BUFFER_VIEW_SHADER_RESOURCE) : nullptr;
	}
}
