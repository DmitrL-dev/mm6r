#pragma once

// Internal to the render module: the bgfx views of a frame, in the order
// they are drawn, and the picture of the world the interface's glass sees
// through.

#include <bgfx/bgfx.h>

namespace mm6r::render {

// Nothing drawn: what is copied before the scene's picture is drawn anew.
constexpr bgfx::ViewId kLastSceneView = 0;
// The depth of what casts shadows, seen from the sun or the moon, one view
// a square (ShadowMap; kShadowCascades of them from here).
constexpr bgfx::ViewId kFirstShadowView = 1;
// The depth round our fires, seen from each, one view a side (FireShadows;
// kShadowedFires times kFireShadowSides of them from here).
constexpr bgfx::ViewId kFirstFireShadowView = 5;
// The world mirrored under the water's level, for the water to mirror
// (MapView, outdoors).
constexpr bgfx::ViewId kReflectionView = 101;
// The world, into the scene's picture (sceneTexture).
constexpr bgfx::ViewId kWorldView = 102;
// Optional world-only passes. Finish before the window copy and UI.
constexpr bgfx::ViewId kBloomView = 103;
constexpr bgfx::ViewId kFinishView = 104;
// The scene's picture copied to the window's game rect.
constexpr bgfx::ViewId kSceneCopyView = 105;
// The interface (Canvas) over it.
constexpr bgfx::ViewId kCanvasView = 106;
// The debug UI (ImGui).
constexpr bgfx::ViewId kImGuiView = 107;
// The two views that clear the black bars round the game.
constexpr bgfx::ViewId kFirstBarView = 108;

// fs_world.sc shares stage 12 between still water and solid faces. The
// vertex sampler in skin.sh has its own slot even in the fully lit pass.
constexpr unsigned kMaterialStage = 12;
constexpr unsigned kDetailStage = 14;
constexpr unsigned kBoneStage = 15;
[[nodiscard]] bgfx::TextureHandle surfaceDetail();

// The picture the world of this frame is drawn into, the game rect's size;
// invalid before the first Renderer::beginFrame.
[[nodiscard]] bgfx::TextureHandle sceneTexture();
// Whether its rows run from the bottom up (OpenGL): read upside down.
[[nodiscard]] bool sceneFromBottom();

} // namespace mm6r::render
