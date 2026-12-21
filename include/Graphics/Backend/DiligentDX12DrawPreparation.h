// DiligentDX12DrawPreparation.h

#pragma once

#include "Graphics/Backend/DiligentDX12FrameGeometry.h"
#include "Graphics/Backend/DiligentDX12Resources.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"

#include <EASTL/unordered_set.h>

namespace NeneEngine
{

	struct DiligentDX12SharedDevice;

	class DiligentDX12DrawPreparation
	{
	  public:
		struct PreparedDraw
		{
			const RenderItem* item = nullptr;
			const DiligentDX12Resources::UploadedMesh* mesh = nullptr;
			DiligentDX12FrameGeometry::FrameMeshRange frameMesh;
			Diligent::IPipelineState* pipeline = nullptr;
			Diligent::IShaderResourceBinding* shaderResourceBinding = nullptr;
			TextureId textureId{};
			float depth = 0.0f;
			size_t submissionIndex = 0;
		};

		[[nodiscard]] PreparedDraw PrepareDraw(DiligentDX12SharedDevice& shared, const RenderItem& item,
		                                       const DiligentDX12FrameGeometry& frameGeometry, size_t index);

	  private:
		eastl::unordered_set<uint64_t> m_reportedTextureFallbacks;
	};

} // namespace NeneEngine
