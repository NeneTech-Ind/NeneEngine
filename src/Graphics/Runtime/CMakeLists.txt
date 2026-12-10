target_sources(NeneEngine PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/AnimationClip.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/ClipPlayer.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/../../../include/Graphics/Runtime/ClipPlayer.h"
	"${CMAKE_CURRENT_SOURCE_DIR}/GeometryBounds.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/SceneAssetResolver.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/../../../include/Graphics/Runtime/GeometryBounds.h"
	"${CMAKE_CURRENT_SOURCE_DIR}/../../../include/Graphics/Runtime/LocalAabb.h"
	"${CMAKE_CURRENT_SOURCE_DIR}/../../../include/Graphics/Runtime/SceneAssetResolver.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../include/Graphics/Runtime/RenderTypes.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../include/Graphics/Runtime/MeshRenderBinding.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../include/Graphics/Runtime/AnimationClip.h"
)
