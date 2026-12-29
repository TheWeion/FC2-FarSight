// The logic that needs no game. tests/run.sh
#include "controls.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>

using namespace NightVision;
using Event = Controls::Event;

static Event Run(Controls& c, uint32_t carried, float seconds, Keys keys = {}) {
    Event last = Event::None;
    for (float t = 0; t < seconds; t += 0.01f) {
        const Event event = c.Tick(0.01f, keys, carried);
        last = event != Event::None ? event : last;
        keys.palette = keys.drop = false;
        keys.step = 0;
    }
    return last;
}

int main() {
    const Keys hold{.goggles = true};
    // Nothing carried: the key does nothing, held or tapped.
    Controls none;
    assert(Run(none, 0, 1.0f, hold) == Event::None && Run(none, 0, 0.1f) == Event::None && !none.down);

    // A tap brings the best pair down and another puts it up.
    const uint32_t two = Bit(Device::Gen1) | Bit(Device::ThermalHigh);
    Controls c;
    Run(c, two, 0.1f);
    Run(c, two, 0.1f, hold);
    assert(Run(c, two, 1.0f) == Event::FlipDown && c.wearing == Device::ThermalHigh && c.lowered == 1.0f);
    assert(c.mode == Mode::Thermal);
    // Four palettes and round again.
    for (int i = 1; i <= 4; i++) {
        assert(Run(c, two, 0.01f, {.palette = true}) == Event::Palette && static_cast<int>(c.palette) == i % 4);
    }

    // Held: the picker, one step on, and the other pair is swapped in on release.
    assert(Run(c, two, 0.5f, hold) == Event::Open && c.picking && c.down);
    assert(c.Tick(0.01f, {.goggles = true, .step = 1}, two) == Event::Move && c.pick == Device::Gen1);
    assert(c.Tick(0.01f, {}, two) == Event::Choose && c.chosen == Device::Gen1);
    Run(c, two, 2.0f);
    assert(c.wearing == Device::Gen1 && c.lowered == 1.0f && c.mode == Mode::NightVision);
    // Generation 1 has no thermal picture to step to.
    assert(Run(c, two, 0.01f, {.palette = true}) == Event::None);

    // Dropped off the head while picking.
    Run(c, two, 0.5f, hold);
    assert(c.Tick(0.01f, {.goggles = true, .drop = true}, two) == Event::Drop && c.pick == Device::Gen1);
    Run(c, Bit(Device::ThermalHigh), 0.05f, hold);
    assert(c.wearing != Device::Gen1 && c.lowered == 0.0f && c.pick == Device::ThermalHigh);

    // The fused pair: night vision, fused, then the thermal pictures, and back.
    Controls f;
    const uint32_t fusion = Bit(Device::Fusion);
    Run(f, fusion, 0.1f, hold);
    Run(f, fusion, 1.0f);
    const Keys palette{.palette = true};
    assert(f.mode == Mode::NightVision);
    Run(f, fusion, 0.01f, palette);
    assert(f.mode == Mode::Fusion);
    Run(f, fusion, 0.01f, palette);
    assert(f.mode == Mode::Thermal && f.palette == Palette::WhiteHot);
    for (int i = 0; i < 4; i++) {
        Run(f, fusion, 0.01f, palette);
    }
    assert(f.mode == Mode::NightVision);
    std::puts("logic: ok");
}
