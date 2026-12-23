// DiligentDX12FrameGeometry.h

#pragma once

#include "Graphics/Runtime/RenderTypes.h"

#include "../external/DiligentEngine/DiligentCore/Common/interface/RefCntAutoPtr.hpp"
#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"

#include <EASTL/span.h>
#include <EASTL/vector.h>

namespace Diligent
{
	struct IDeviceContext;
	struct IRenderDevice;
}

namespace NeneEngine
{

	class DiligentDX12FrameGeometry
	{
	  public:
		struct FrameMeshRange
		{
			uint64_t vertexOffset = 0;
			uint64_t indexOffset = 0;
			uint32_t indexCount = 0;
		};

		struct UploadStats
		{
			uint32_t meshes = 0;
			uint64_t bytes = 0;
		};

		UploadStats Upload(Diligent::IRenderDevice& device, Diligent::IDeviceContext& context,
		                   eastl::span<const RenderItem> items);
		void Clear();

		[[nodiscard]] FrameMeshRange GetRange(size_t index) const;
		[[nodiscard]] Diligent::IBuffer* GetVertexBuffer() const { return m_frameVertices.RawPtr(); }
		[[nodiscard]] Diligent::IBuffer* GetIndexBuffer() const { return m_frameIndices.RawPtr(); }

	  private:
		Diligent::RefCntAutoPtr<Diligent::IBuffer> m_frameVertices;
		Diligent::RefCntAutoPtr<Diligent::IBuffer> m_frameIndices;
		eastl::vector<FrameMeshRange> m_frameMeshRanges;
	};

} // namespace NeneEngine
