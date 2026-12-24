// DiligentDX12FrameGeometry.cpp

#include "Graphics/Backend/DiligentDX12FrameGeometry.h"

#include "DiligentDX12PipelineFactory.h"

#include "../external/DiligentEngine/DiligentCore/Graphics/GraphicsTools/interface/MapHelper.hpp"

#include "Core/Profiler.h"

#include <EASTL/algorithm.h>
#include <cstring>

namespace NeneEngine
{

	using namespace Diligent;

	namespace
	{
		void EnsureFrameBuffer(IRenderDevice& device, RefCntAutoPtr<IBuffer>& buffer, const char* name,
		                       Diligent::BIND_FLAGS bindFlags, uint64_t requiredSize)
		{
			const uint64_t size = buffer ? buffer->GetDesc().Size : 0;
			if (size < requiredSize)
				buffer = DiligentDX12PipelineFactory::CreateDynamicBuffer(
				    device, name, bindFlags, (eastl::max)(requiredSize, size + size / 2));
		}

		const MeshData* GetFrameMesh(const RenderItem& item)
		{
			const auto* mesh = item.frameMesh.get();
			if (item.skin || item.meshId.IsValid() || !mesh || mesh->vertices.empty() || mesh->indices.empty())
				return nullptr;
			return mesh;
		}
	} // namespace

	DiligentDX12FrameGeometry::UploadStats DiligentDX12FrameGeometry::Upload(IRenderDevice& device, IDeviceContext& context,
	                                        eastl::span<const RenderItem> items)
	{
		m_frameMeshRanges.clear();
		uint64_t vertexBytes = 0;
		uint64_t indexBytes = 0;
		for (const auto& item : items)
		{
			const auto* mesh = GetFrameMesh(item);
			if (!mesh) continue;
			vertexBytes += mesh->vertices.size() * sizeof(Vertex);
			indexBytes += mesh->indices.size() * sizeof(uint32_t);
		}
		if (indexBytes == 0) return {};

		NENE_PROFILE_SCOPE("Upload Frame Meshes");
		EnsureFrameBuffer(device, m_frameVertices, "Frame Mesh Vertices", BIND_VERTEX_BUFFER, vertexBytes);
		EnsureFrameBuffer(device, m_frameIndices, "Frame Mesh Indices", BIND_INDEX_BUFFER, indexBytes);
		if (!m_frameVertices || !m_frameIndices) return {};

		MapHelper<uint8_t> vertices(&context, m_frameVertices, MAP_WRITE, MAP_FLAG_DISCARD);
		MapHelper<uint8_t> indices(&context, m_frameIndices, MAP_WRITE, MAP_FLAG_DISCARD);
		if (vertices == nullptr || indices == nullptr) return {};

		m_frameMeshRanges.resize(items.size());
		uint64_t vertexOffset = 0;
		uint64_t indexOffset = 0;
		uint32_t uploaded = 0;
		for (size_t index = 0; index < items.size(); ++index)
		{
			const auto* mesh = GetFrameMesh(items[index]);
			if (!mesh) continue;
			m_frameMeshRanges[index] = {vertexOffset, indexOffset, static_cast<uint32_t>(mesh->indices.size())};
			const size_t vertexSize = mesh->vertices.size() * sizeof(Vertex);
			const size_t indexSize = mesh->indices.size() * sizeof(uint32_t);
			std::memcpy(vertices + vertexOffset, mesh->vertices.data(), vertexSize);
			std::memcpy(indices + indexOffset, mesh->indices.data(), indexSize);
			vertexOffset += vertexSize;
			indexOffset += indexSize;
			++uploaded;
		}
		return {uploaded, vertexBytes + indexBytes};
	}

	void DiligentDX12FrameGeometry::Clear()
	{
		m_frameMeshRanges.clear();
		m_frameVertices.Release();
		m_frameIndices.Release();
	}

	DiligentDX12FrameGeometry::FrameMeshRange DiligentDX12FrameGeometry::GetRange(size_t index) const
	{
		return index < m_frameMeshRanges.size() ? m_frameMeshRanges[index] : FrameMeshRange{};
	}

} // namespace NeneEngine
