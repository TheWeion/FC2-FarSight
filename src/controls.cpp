#include "controls.h"

#include <algorithm>

namespace NightVision {

namespace {
    bool Carries(uint32_t carried, Device device) { return device != kNone && (carried & Bit(device)) != 0; }

    // The next one carried from `from`, `step` either way, round the ends; kNone when nothing is.
    Device Next(uint32_t carried, Device from, int step) {
        const int count = static_cast<int>(kDevices);
        int at = from == kNone ? (step > 0 ? -1 : 0) : static_cast<int>(from);
        for (int i = 0; i < count; i++) {
            at = (at + step + count) % count;
            if (Carries(carried, static_cast<Device>(at))) {
                return static_cast<Device>(at);
            }
        }
        return kNone;
    }

    Mode FirstMode(Device device) {
        return (SpecOf(device).modes & Has(Mode::NightVision)) != 0 ? Mode::NightVision : Mode::Thermal;
    }

    // Night vision, fused, then each thermal palette, leaving out what the device lacks. For one that has thermal.
    void StepPicture(const Spec& spec, Mode& mode, Palette& palette) {
        if (mode == Mode::NightVision) {
            mode = (spec.modes & Has(Mode::Fusion)) != 0 ? Mode::Fusion : Mode::Thermal;
        } else if (mode == Mode::Fusion) {
            mode = Mode::Thermal;
        } else {
            palette = static_cast<Palette>(static_cast<int>(palette) + 1);
            if (palette != Palette::Count) {
                return;
            }
            mode = (spec.modes & Has(Mode::NightVision)) != 0 ? Mode::NightVision : Mode::Thermal;
        }
        palette = Palette::WhiteHot;
    }
}

Controls::Event Controls::Tick(float seconds, const Keys& keys, uint32_t carried) {
    Event event = Event::None;
    if (!Carries(carried, chosen)) {
        chosen = Next(carried, kNone, -1); // the best one left
    }
    if (!Carries(carried, wearing)) {
        // Dropped off the head: there is nothing left to swing up.
        wearing = kNone;
        down = false;
        lowered = press = 0.0f;
        presses = 0;
    }
    if (!keys.playing) {
        // What was held when a menu came up is let go of, and nothing comes of it.
        picking = was = false;
        held = 0.0f;
    }

    held = keys.goggles ? held + seconds : held;
    if (keys.goggles && !picking && was && (held >= kHold || keys.step != 0) && carried != 0) {
        // A turn of the wheel is no tap: it opens at once, one on.
        picking = true;
        pick = keys.step != 0 ? Next(carried, chosen, keys.step) : chosen;
        event = Event::Open;
    } else if (picking && keys.goggles) {
        if (!Carries(carried, pick)) {
            pick = chosen;
        }
        if (carried == 0) {
            picking = false;
        } else if (keys.drop) {
            event = Event::Drop;
        } else if (keys.step != 0) {
            const Device next = Next(carried, pick, keys.step);
            event = next != pick ? Event::Move : event;
            pick = next;
        }
    } else if (!keys.goggles && was) {
        if (picking) {
            if (Carries(carried, pick)) {
                chosen = pick;
            }
            event = Event::Choose;
            picking = false;
            // Another pair on the head comes off first; what was picked then swings down.
            down = chosen != kNone;
        } else if (held < kHold && chosen != kNone) {
            down = !down;
        }
    }
    if (!keys.goggles) {
        held = 0.0f;
    }
    was = keys.goggles;

    const float moved = seconds * keys.pace;
    const bool swap = wearing != chosen;
    const float goal = down && !swap ? 1.0f : 0.0f;
    const bool moving = lowered != goal || (swap && down);
    if (moving) {
        presses = press > 0.0f ? 1 : 0;
    } else if (keys.palette && !picking && lowered >= 1.0f && (SpecOf(wearing).modes & Has(Mode::Thermal)) != 0) {
        presses = std::min(presses + 1, kMostPresses);
    }
    const bool wanted = moving || presses > 0;
    if (reach <= 0.0f) {
        going = -1.0f;
        across = presses > 0 ? 1.0f : 0.0f;
    }
    // Not for ever, should the game call something busy that never ends.
    waited = wanted && reach <= 0.0f && keys.busy ? waited + moved : 0.0f;
    if (!wanted || reach > 0.0f || !keys.busy || waited > kMostWait) {
        reach = std::clamp(reach + (wanted ? moved : -moved) / kReach, 0.0f, 1.0f);
    }
    if (reach >= 1.0f && wanted) {
        across = std::clamp(across + (presses > 0 ? moved : -moved) / kAcross, 0.0f, 1.0f);
    }
    if (reach >= 1.0f && presses > 0 && across >= 1.0f) {
        const bool half = press >= 0.5f;
        press += moved / kPress;
        if (!half && press >= 0.5f) {
            StepPicture(SpecOf(wearing), mode, palette);
            event = Event::Palette;
        }
        if (press >= 1.0f) {
            press = 0.0f;
            presses--;
            pressed++;
        }
    } else if (reach >= 1.0f && across <= 0.0f && lowered != goal) {
        if (event == Event::None && goal != going) {
            event = goal > 0.0f ? Event::FlipDown : Event::FlipUp;
        }
        going = goal;
        const float step = moved / kFlip;
        lowered = std::clamp(lowered + (goal > 0.0f ? step : -step), 0.0f, 1.0f);
    }
    if (swap && lowered <= 0.0f && chosen != kNone) {
        wearing = chosen;
        mode = FirstMode(chosen);
        palette = Palette::WhiteHot;
    }
    // With no goggles before the eyes the key is the gun's own, which has white hot and black hot.
    if (keys.palette && !picking && lowered <= 0.0f && keys.sight) {
        palette = palette == Palette::WhiteHot ? Palette::BlackHot : Palette::WhiteHot;
        event = Event::Palette;
    }
    return event;
}

}
