// ScopedRenderDebugGroup.h

#pragma once

#include "Graphics/Backend/IRenderAdapter.h"

namespace NeneEngine
{
	class ScopedRenderDebugGroup final
	{
	  public:
		ScopedRenderDebugGroup(IRenderAdapter& adapter, const char* name)
		    : m_adapter(adapter.BeginDebugGroup(name) ? &adapter : nullptr)
		{
		}

		~ScopedRenderDebugGroup()
		{
			if (m_adapter != nullptr) m_adapter->EndDebugGroup();
		}

		ScopedRenderDebugGroup(const ScopedRenderDebugGroup&) = delete;
		ScopedRenderDebugGroup& operator=(const ScopedRenderDebugGroup&) = delete;
		ScopedRenderDebugGroup(ScopedRenderDebugGroup&&) = delete;
		ScopedRenderDebugGroup& operator=(ScopedRenderDebugGroup&&) = delete;

	  private:
		IRenderAdapter* m_adapter;
	};
} // namespace NeneEngine
