// DiligentDX12DrawExecutor.cpp

#include "Graphics/Backend/DiligentDX12DrawExecutor.h"

#include "DiligentDX12PipelineFactory.h"

#include "Core/NeneLogger.h"

namespace NeneEngine::DiligentDX12DrawExecutor
{

	using namespace Diligent;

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

} // namespace NeneEngine::DiligentDX12DrawExecutor
