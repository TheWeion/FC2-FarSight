// The heat picture: how warm each pixel of the world is, which the finished picture does not say.
#pragma once

struct IDirect3DDevice9;
struct IDirect3DSurface9;
struct IDirect3DTexture9;

namespace NightVision::Heat {

bool Install();
// Off, it costs nothing. From the game thread.
void Want(bool on);
// The render thread's, called by Screen: at the end of each pass, and as the device resets.
void PassEnded(IDirect3DDevice9* device);
void Reset();
// This frame's heat, red 0 cold to 1 body-hot or above, the picture's own shape; null when there is none.
IDirect3DTexture9* Texture();

}
