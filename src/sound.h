// The goggles' sounds, all made by tools/make_sounds.py.
#pragma once

#include "devices.h"

namespace NightVision::Sound {

enum class Cue : uint8_t { FlipDown, FlipUp, TakeOff, PutOn, PowerOn, PowerOff, Shutter, Click, Move, Drop, Fit, Count };

bool Install();
void SetOn(bool on);
// How fast they are played, and so how high they sound: 1 as they were made.
void SetPace(float pace);
void Play(Cue cue, Device device);
// The power supply's whine or the thermal cooler, looped quietly; kNone stops it.
void Hum(Device device);
void Stop();

}
