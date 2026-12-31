// The heat picture: how warm each pixel of the world is, which the finished picture does not say.
#pragma once

#include "screen.h"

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
// This frame's heat, red 0 cold to 1 body-hot or above, the picture's own shape; null when there is none. `lens` is the
// scope's, whose own view of the world is in it. The device's states are Screen's; its target and shaders are left changed.
IDirect3DTexture9* Texture(IDirect3DDevice9* device, const Screen::Lens& lens);
// The same without the first person's arms and gun, as a sight on that gun has it before it.
IDirect3DTexture9* WithoutGun();
// And the light of the world behind them, for a night vision sight on that gun; null when it was not seen in this frame.
IDirect3DTexture9* LightWithoutGun();
// How near the first person's arms and gun are in this frame, at the depth's full reach; null when that is not known.
IDirect3DTexture9* Near();
// The rings Bullet Time has just bent the world's picture in behind its rounds, drawn again on the heat: triangles in pixels, with
// all of the state that needs.
void Ripple(IDirect3DDevice9* device, const void* vertices, unsigned triangles, unsigned stride);

}
