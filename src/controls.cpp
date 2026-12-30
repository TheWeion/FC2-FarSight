#include "controls.h"

#include "handling.h"

#include <algorithm>
#include <utility>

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

    // Night vision, fused, then each thermal palette, and round again either way, leaving out what the device lacks. For one that has thermal.
    void StepPicture(const Spec& spec, int way, Mode& mode, Palette& palette) {
        constexpr Mode kFirst[] = {Mode::NightVision, Mode::Fusion};
        constexpr int kModes = 2, kAll = kModes + static_cast<int>(Palette::Count);
        int at = mode == Mode::NightVision ? 0 : mode == Mode::Fusion ? 1 : kModes + static_cast<int>(palette);
        do {
            at = (at + way + kAll) % kAll;
        } while (at < kModes && (spec.modes & Has(kFirst[at])) == 0);
        mode = at < kModes ? kFirst[at] : Mode::Thermal;
        palette = at < kModes ? Palette::WhiteHot : static_cast<Palette>(at - kModes);
    }
}

void Turning::Ask(int to) {
    pressing = true;
    again = false;
    next = to;
    stay = kStay;
}

bool Turning::Work(float moved, int holding, bool modes) {
    way = press <= 0.0f ? next : way;
    if (press < 0.5f && (next != way || (again && holding != way))) {
        // Let go of, or the other key pressed, before this one changed anything: back out.
        press = std::max(press - moved / kPress, 0.0f);
        pressing = press > 0.0f || (next != way && Can(next, modes));
        return false;
    }
    const bool half = press >= 0.5f;
    press += moved / kPress;
    const bool changed = !half && press >= 0.5f;
    if (press >= 1.0f) {
        press = 0.0f;
        pressed[part] += way > 0 ? 1 : -1;
        again = next == way && holding != 0;
        pressing = again || next != way;
        next = again ? holding : next;
        pressing = pressing && Can(next, modes);
    }
    if (changed && IsBrightness(way)) {
        gain = std::clamp(gain + way / kBright, 0, kGains - 1);
    }
    return changed;
}

bool SightControls::Tick(float seconds, const Keys& keys) {
    const bool modes = keys.sight != Module::NightVision;
    if (keys.sight == Module::None) {
        pressing = again = false;
        press = stay = 0.0f;
    } else if (keys.sightMode != 0 && (Can(keys.sightMode, modes) || press > 0.0f)) {
        Ask(keys.sightMode);
    }
    if (pressing && press <= 0.0f && (reach <= 0.0f || slid >= 1.0f) && part != PartOf(keys.sight, next)) {
        from = part;
        part = PartOf(keys.sight, next);
        slid = 0.0f;
    }
    slid = reach <= 0.0f ? 1.0f : slid;
    stay = std::max(stay - seconds, 0.0f);
    const float moved = seconds * keys.pace;
    waited = Wanted() && reach <= 0.0f && keys.busy ? waited + moved : 0.0f;
    if (!Wanted() || reach > 0.0f || !keys.busy || waited > Controls::kMostWait) {
        reach = std::clamp(reach + (Wanted() ? moved : -moved) / kReach, 0.0f, 1.0f);
    }
    if (reach < 1.0f || !pressing) {
        return false;
    }
    if (slid < 1.0f) {
        slid = std::min(slid + moved / kSlide, 1.0f);
        return false;
    }
    const bool changed = Work(moved, keys.sightHolding, modes);
    if (changed && !IsBrightness(way)) {
        palette = palette == Palette::WhiteHot ? Palette::BlackHot : Palette::WhiteHot;
    }
    return changed;
}

void Controls::Wear(Device device, float from) {
    wearing = device;
    stow = from;
    lowered = latched = 0.0f;
    seated = 1.0f;
    if (device != kNone) {
        mode = FirstMode(device);
        palette = Palette::WhiteHot;
        gain = 1;
    }
}

Controls::Event Controls::Tick(float seconds, const Keys& keys, uint32_t carried) {
    Event event = Event::None;
    if (!Carries(carried, chosen)) {
        chosen = Next(carried, kNone, -1); // the best one left
    }
    down = down && chosen != kNone;
    if (wearing != kNone && !Carries(carried, wearing)) {
        // Dropped off the head: there is nothing left to swing up.
        Wear(kNone, 0.0f);
        down = false;
        press = stay = 0.0f;
        pressing = false;
    }
    if (played < kSettled) {
        // A save does not tell which pair was on, so it is the best one, without a word.
        if (wearing == kNone && chosen != kNone && !keys.goggles && !was) {
            Wear(chosen, 0.0f);
        }
        played += keys.playing ? seconds : 0.0f;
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
    const bool left = stow >= 1.0f && !down; // thought better of with the hand in the bag, which comes out empty
    if (left && reach <= 0.0f) {
        Wear(kNone, 0.0f);
    }
    const bool swap = down && wearing != chosen;
    const float goal = down && !swap ? 1.0f : 0.0f;
    const bool moving = lowered != goal || swap || (stow > 0.0f && !left);
    const bool modes = wearing != kNone && (SpecOf(wearing).modes & Has(Mode::Thermal)) != 0;
    if (moving) {
        pressing = press > 0.0f;
        stay = 0.0f;
    } else if (keys.palette != 0 && !picking && lowered >= 1.0f && (Can(keys.palette, modes) || press > 0.0f)) {
        Ask(keys.palette);
    }
    stay = std::max(stay - seconds, 0.0f);
    const bool there = Wanted();
    const bool wanted = moving || there || seated < 1.0f;
    const auto bagged = [](Device device) { return 1.0f + kRummage / HandlingOf(device).stow; };
    // From one of them to another it goes by the housing, but from key to key a finger slides.
    const int to = pressing && press <= 0.0f ? PartOf(wearing, next) : part;
    if (to != part && across > 0.0f && reach > 0.0f && slid >= 1.0f && !ControlOf(wearing, part).knob && !ControlOf(wearing, to).knob) {
        from = std::exchange(part, to);
        slid = 0.0f;
    }
    slid = reach > 0.0f && across > 0.0f ? std::min(slid + moved / kSlide, 1.0f) : 1.0f;
    if (reach <= 0.0f) {
        going = -1.0f;
        latched = 0.0f;
        across = there ? 1.0f : 0.0f;
        part = to;
    }
    // Not for ever, should the game call something busy that never ends.
    waited = wanted && reach <= 0.0f && keys.busy ? waited + moved : 0.0f;
    if (!wanted || reach > 0.0f || !keys.busy || waited > kMostWait) {
        if (swap && wearing == kNone) {
            Wear(chosen, bagged(chosen));
        }
        reach = std::clamp(reach + (wanted ? moved : -moved) / kReach, 0.0f, 1.0f);
    }
    if (reach >= 1.0f && wanted) {
        across = std::clamp(across + (there && to == part ? moved : -moved) / kAcross, 0.0f, 1.0f);
    }
    part = across <= 0.0f ? to : part;
    if (reach >= 1.0f && pressing && across >= 1.0f && slid >= 1.0f) {
        if (Work(moved, keys.holding, modes)) {
            if (!IsBrightness(way)) {
                StepPicture(SpecOf(wearing), way, mode, palette);
            }
            event = Event::Palette;
        }
    } else if (reach >= 1.0f && across <= 0.0f && wanted) {
        const Handling& on = HandlingOf(wearing);
        const auto say = [&](Event what) { event = event == Event::None ? what : event; };
        if (seated < 1.0f) {
            seated = std::min(seated + moved / on.seat, 1.0f);
        } else if (swap && lowered <= 0.0f) {
            if (stow <= 0.0f) {
                say(Event::TakeOff);
            }
            stow = std::max(stow, std::min(stow + moved / on.stow, 1.0f));
            if (stow >= 1.0f) {
                Wear(chosen, bagged(chosen));
            }
        } else if (stow > 0.0f) {
            const bool in = stow >= 1.0f;
            stow = std::max(stow - moved / on.stow, 0.0f);
            if (in && stow < 1.0f) {
                say(Event::PutOn);
            }
        } else if (lowered != goal) {
            if (goal != going) {
                say(goal > 0.0f ? Event::FlipDown : Event::FlipUp);
            }
            going = goal;
            if ((lowered <= 0.0f || lowered >= 1.0f) && latched < 1.0f && on.latch > 0.0f) {
                latched = std::min(latched + moved / on.latch, 1.0f);
            } else {
                const float step = moved / on.flip * SwingRate(on, lowered);
                lowered = std::clamp(lowered + (goal > 0.0f ? step : -step), 0.0f, 1.0f);
                if (lowered == goal) {
                    latched = 0.0f;
                    seated = goal > 0.0f && on.seat > 0.0f ? 0.0f : 1.0f;
                }
            }
        }
    }
    return event;
}

}
