#pragma once
// Our own drawing inside the game's 3D picture (player bodies). Render thread, fed from the game thread.
#include <vector>
struct ID3D11Device;
struct ID3D11DeviceContext;

struct RVec { float x = 0, y = 0, z = 0; };
struct RBone { RVec o, x, y, z; };          // a bone in the world: position + its three axes (Unreal units)
// Lens: BioShock Remastered's "Horizontal FOV" option (hfov, degrees) with "lock" = the same width on every screen
// shape; zoom = how much a weapon zoom narrows it (1 = none).
struct RCamera { bool ok = false; RVec loc; int pitch = 0, yaw = 0, roll = 0; float hfov = 90; bool lock = true; float zoom = 1; };
float LensTanHalfWidth(float hfov, bool lock, float zoom, float aspect);   // tan(half the horizontal view angle)
#include <string>
struct RBody {
    std::vector<float> skin;                            // our model: one 3x4 matrix (rows) per bone, model -> world
    std::vector<RBone> bones; std::vector<int> parents; // dev stick figure (when skin is empty)
};
// Our player model (coop\jack.jbm): its skeleton, for the game thread. ok = false if the file is missing or bad.
struct RModelInfo { bool ok = false; std::vector<std::string> names; std::vector<int> parents; std::vector<RVec> bind; };
RModelInfo RenderModelInfo();
void RenderSetFrame(const RCamera& cam, const std::vector<RBody>& bodies);   // game thread: what to draw next

void RenderInstall(ID3D11Device* dev, ID3D11DeviceContext* ctx);   // once the overlay has the game's device
void RenderOnPresent();                                             // start of each Present (before our overlay draws)
void RenderDevCaptureFrame();                                       // dev: log the next frame's render passes
