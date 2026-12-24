#pragma once

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"

#include <EASTL/span.h>
#include <EASTL/vector.h>
#include <glm/glm.hpp>
#include <span>

namespace Diligent
{
	struct IDeviceContext;
	struct IRenderDevice;
}

namespace NeneEngine
{
	class DiligentDX12FrameSkinPalettes
	{
	  public:
		struct Range
		{
			uint32_t first = 0;
			uint32_t count = 0;
		};

		[[nodiscard]] bool Upload(Diligent::IRenderDevice& device, Diligent::IDeviceContext& context,
		                          eastl::span<const std::span<const glm::mat4>> poses);
		[[nodiscard]] bool Reserve(Diligent::IRenderDevice& device, size_t count);
		[[nodiscard]] Range GetRange(size_t index) const;
		[[nodiscard]] Diligent::IBufferView* GetView() const;
		[[nodiscard]] uint64_t GetUploadedBytes() const
		{
			return m_ranges.empty() ? 0 : m_matrices.size() * sizeof(MatrixColumns);
		}

	  private:
		struct MatrixColumns
		{
			glm::vec4 columns[4];
		};

		static_assert(sizeof(MatrixColumns) == 64 && sizeof(glm::vec4) == 16);
		eastl::vector<MatrixColumns> m_matrices;
		eastl::vector<Range> m_ranges;
		Diligent::RefCntAutoPtr<Diligent::IBuffer> m_buffer;
		size_t m_failedCapacity = 0;
	};
}
