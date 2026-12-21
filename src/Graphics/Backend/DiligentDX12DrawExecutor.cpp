// DiligentDX12DrawExecutor.cpp

#include "Graphics/Backend/DiligentDX12DrawExecutor.h"

#include "DiligentDX12PipelineFactory.h"

#include "Core/NeneLogger.h"

namespace NeneEngine::DiligentDX12DrawExecutor
{

	using namespace Diligent;

	namespace
	{
#ifdef NDEBUG
		constexpr DRAW_FLAGS kDrawVerifyFlags = DRAW_FLAG_NONE;
#else
		constexpr DRAW_FLAGS kDrawVerifyFlags = DRAW_FLAG_VERIFY_ALL;
#endif

		constexpr uint32_t GetPrimitiveVertexCount(PrimitiveType primitiveType)
		{
			switch (primitiveType)
			{
			case PrimitiveType::Line:
			case PrimitiveType::DebugLine:
				return 2;
			case PrimitiveType::Triangle:
				return 3;
			case PrimitiveType::Quad:
				return 6;
			case PrimitiveType::Cube:
				return 36;
			default:
				return 3;
			}
		}

		void BindDrawState(IDeviceContext& context, DrawExecutionState& state, IPipelineState* pipeline, const void* geometry,
		                   IShaderResourceBinding* shaderResourceBinding)
		{
			if (state.drawCalls != 0 && (state.pipeline != pipeline || state.geometry != geometry ||
			                             state.shaderResourceBinding != shaderResourceBinding))
				++state.stateChanges;
			if (state.pipeline != pipeline) context.SetPipelineState(pipeline);
			state.pipeline = pipeline;
			state.geometry = geometry;
			state.shaderResourceBinding = shaderResourceBinding;
		}

		bool WriteDrawConstants(IDeviceContext& context, IBuffer* constantBuffer, const RenderItem& item)
		{
			PVoid mappedData = nullptr;
			context.MapBuffer(constantBuffer, MAP_WRITE, MAP_FLAG_DISCARD, mappedData);
			if (mappedData == nullptr)
			{
				NENE_LOG_WARN("DiligentDX12Adapter: failed to map constant buffer");
				return false;
			}

			auto* drawConstants = static_cast<DiligentDX12PipelineFactory::DrawConstants*>(mappedData);
			drawConstants->modelViewProjectionMatrix = item.modelViewProjectionMatrix;
			drawConstants->tint = item.tint;
			context.UnmapBuffer(constantBuffer, MAP_WRITE);
			return true;
		}
	} // namespace

	void DrawMesh(const DiligentDX12SharedDevice& shared, const DiligentDX12FrameGeometry& frameGeometry,
	              const DiligentDX12DrawPreparation::PreparedDraw& draw, DrawExecutionState& state)
	{
		const RenderItem& item = *draw.item;
		if (draw.pipeline == nullptr || !shared.meshPipeline.constantBuffer)
		{
			NENE_LOG_WARN("DiligentDX12Adapter: mesh pipeline resources are missing for mesh {}", item.meshId.value);
			return;
		}

		IDeviceContext& context = *shared.immediateContext;
		if (!WriteDrawConstants(context, shared.meshPipeline.constantBuffer, item))
			return;

		const auto* mesh = draw.mesh;
		IBuffer* vertexBuffers[] = {mesh ? mesh->vertexBuffer.RawPtr() : frameGeometry.GetVertexBuffer()};
		IBuffer* indexBuffer = mesh ? mesh->indexBuffer.RawPtr() : frameGeometry.GetIndexBuffer();
		const Uint64 offsets[] = {draw.frameMesh.vertexOffset};
		const uint32_t indexCount = mesh ? mesh->indexCount : draw.frameMesh.indexCount;

		const void* geometry = mesh ? static_cast<const void*>(mesh) : item.frameMesh.get();
		BindDrawState(context, state, draw.pipeline, geometry, draw.shaderResourceBinding);
		context.SetVertexBuffers(0, 1, vertexBuffers, offsets, RESOURCE_STATE_TRANSITION_MODE_TRANSITION,
		                         SET_VERTEX_BUFFERS_FLAG_RESET);
		context.SetIndexBuffer(indexBuffer, draw.frameMesh.indexOffset, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
		if (draw.shaderResourceBinding != nullptr)
			context.CommitShaderResources(draw.shaderResourceBinding, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		context.DrawIndexed(DrawIndexedAttribs{indexCount, VT_UINT32, kDrawVerifyFlags});
		++state.drawCalls;

		NENE_LOG_DEBUG("DiligentDX12Adapter: drew mesh={} material={} shader={} indices={} "
		               "texture={} tint=({:.2f}, {:.2f}, {:.2f}, {:.2f})",
		               item.meshId.value, item.materialId.value, item.shaderId.value, indexCount,
		               item.textureId.value, item.tint.r, item.tint.g, item.tint.b, item.tint.a);
	}

	void DrawPrimitive(const DiligentDX12SharedDevice& shared, const RenderItem& item, DrawExecutionState& state)
	{
		const auto& pipeline = shared.primitivePipelines[static_cast<size_t>(item.primitiveType)];
		if (!pipeline.pipelineState || !pipeline.constantBuffer)
		{
			NENE_LOG_WARN("DiligentDX12Adapter: resources are missing for primitive type {}",
			              static_cast<int>(item.primitiveType));
			return;
		}

		IDeviceContext& context = *shared.immediateContext;
		if (!WriteDrawConstants(context, pipeline.constantBuffer, item)) return;

		BindDrawState(context, state, pipeline.pipelineState, nullptr, pipeline.shaderResourceBinding);
		if (pipeline.shaderResourceBinding)
			context.CommitShaderResources(pipeline.shaderResourceBinding, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

		DrawAttribs drawAttribs{};
		drawAttribs.NumVertices = GetPrimitiveVertexCount(item.primitiveType);
		drawAttribs.Flags = kDrawVerifyFlags;
		context.Draw(drawAttribs);
		++state.drawCalls;

		NENE_LOG_DEBUG("DiligentDX12Adapter: drew primitive={} mesh={} material={} shader={} tint=({:.2f}, "
		               "{:.2f}, {:.2f}, {:.2f})",
		               static_cast<int>(item.primitiveType), item.meshId.value, item.materialId.value,
		               item.shaderId.value, item.tint.r, item.tint.g, item.tint.b, item.tint.a);
	}

} // namespace NeneEngine::DiligentDX12DrawExecutor
