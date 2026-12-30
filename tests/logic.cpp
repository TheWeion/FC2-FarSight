// The logic that needs no game. tests/run.sh
#include "controls.h"
#include "weather.h"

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
    // Clear air by day and by night, and rain as it was before there was any other weather.
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
    const Levels noon = LevelsAt(14.5f, {}), night = LevelsAt(2.5f, {}), rain = LevelsAt(14.5f, {1, 1, 1});
    assert(near(noon.sky, 0.07f) && near(noon.ground, 0.44f) && near(noon.plant, 0.34f) && near(noon.water, 0.26f));
    assert(near(night.sky, 0.02f) && near(night.ground, 0.22f) && near(night.plant, 0.25f) && near(night.water, 0.34f));
    assert(near(rain.sky, 0.14f) && near(rain.ground, 0.32f) && near(rain.plant, 0.30f) && near(rain.water, 0.29f));
    // Under cloud there is less between day and night, and the sky is no longer black.
    const Levels dull = LevelsAt(14.5f, {.cloud = 1}), mild = LevelsAt(2.5f, {.cloud = 1});
    assert(dull.ground < noon.ground && mild.ground > night.ground && dull.sky > noon.sky && mild.sky > night.sky);
    // Thick fog hides a man from it as from the eye, thin fog at four times the distance, and heavy rain within half a kilometre.
    assert(Through(400.0f, {}) == 1.0f);
    assert(near(Through(200.0f, {.fogEnd = 200, .fog = 1}), std::exp(-4.0f)) && near(Through(2400.0f, {.fogEnd = 600, .fog = 1}), std::exp(-4.0f)));
    assert(Through(100.0f, {.rain = 1}) > 0.4f && Through(500.0f, {.rain = 1}) < 0.02f);

    const Keys hold{.goggles = true};
    // Nothing carried: the key does nothing, held or tapped.
    Controls none;
    assert(Run(none, 0, 1.0f, hold) == Event::None && Run(none, 0, 0.1f) == Event::None && !none.down);

    // A tap brings the best pair down and another puts it up.
    const uint32_t two = Bit(Device::Gen1) | Bit(Device::ThermalHigh);
    Controls c;
    Run(c, two, 0.1f);
    Run(c, two, 0.1f, hold);
    assert(Run(c, two, 2.0f) == Event::FlipDown && c.wearing == Device::ThermalHigh && c.lowered == 1.0f);
    assert(c.mode == Mode::Thermal);
    // The hand gets there before they move, and is back where it was afterwards.
    assert(c.reach == 0.0f);
    Controls hand;
    Run(hand, two, 0.1f);
    Run(hand, two, 0.1f, hold);
    assert(Run(hand, two, 0.35f) == Event::None && hand.reach > 0.5f && hand.lowered == 0.0f);
    assert(Run(hand, two, 0.2f) == Event::FlipDown && hand.reach == 1.0f && hand.lowered > 0.0f);
    // Pressed again half way, they turn back with the hand still on them.
    Run(hand, two, 0.05f, hold);
    assert(Run(hand, two, 0.05f) == Event::FlipUp && hand.reach == 1.0f);
    // In slow motion the hand and the goggles take as much longer, and the key is held no longer for it.
    Controls slow;
    Run(slow, two, 0.1f);
    Run(slow, two, 0.1f, {.goggles = true, .pace = 0.5f});
    const Keys half{.pace = 0.5f};
    assert(Run(slow, two, 0.9f, half) == Event::None && slow.reach > 0.8f && slow.lowered == 0.0f);
    assert(Run(slow, two, 0.7f, half) == Event::FlipDown && slow.lowered > 0.3f && slow.lowered < 0.8f);
    Controls held;
    Run(held, two, 0.1f, half);
    assert(Run(held, two, 0.4f, {.goggles = true, .pace = 0.1f}) == Event::Open);
    // A reload is waited for, though not for ever; once the hand is on its way nothing holds it.
    Controls reloading;
    Run(reloading, two, 0.1f);
    Run(reloading, two, 0.1f, hold);
    Keys busy;
    busy.busy = true;
    assert(Run(reloading, two, 3.0f, busy) == Event::None && reloading.reach == 0.0f && reloading.down);
    assert(Run(reloading, two, 0.1f) == Event::None && reloading.reach > 0.0f);
    assert(Run(reloading, two, 0.6f, busy) == Event::FlipDown);
    Controls stuck;
    Run(stuck, two, 0.1f);
    Run(stuck, two, 0.1f, hold);
    assert(Run(stuck, two, 20.0f, busy) == Event::FlipDown && stuck.lowered == 1.0f);
    // Four palettes and round again. The hand goes to the button first, and back.
    assert(Run(c, two, 0.4f, {.palette = true}) == Event::None && c.palette == Palette::WhiteHot && c.reach > 0.7f && c.across == 1.0f);
    assert(Run(c, two, 1.0f) == Event::Palette && c.palette == Palette::BlackHot && c.reach < 1.0f && c.press == 0.0f);
    for (int i = 2; i <= 4; i++) {
        assert(Run(c, two, 1.5f, {.palette = true}) == Event::Palette && static_cast<int>(c.palette) == i % 4 && c.reach == 0.0f);
    }
    // Pressed while the hand is there, it presses again before it leaves; and it waits for a reload as for the goggles.
    Run(c, two, 0.01f, {.palette = true});
    Run(c, two, 0.3f, {.palette = true});
    assert(c.presses == 2 && Run(c, two, 2.0f) == Event::Palette && c.palette == Palette::RedHot && c.reach == 0.0f);
    assert(Run(c, two, 3.0f, {.palette = true, .busy = true}) == Event::None && c.reach == 0.0f && c.presses == 1);
    assert(Run(c, two, 2.0f) == Event::Palette && c.palette == Palette::Ironbow);
    assert(Run(c, two, 1.5f, {.palette = true}) == Event::Palette && c.palette == Palette::WhiteHot);
    // Taken off meanwhile: the press begun is made, no other, and they swing up once the hand is back at the housing.
    Controls off = c;
    Run(off, two, 0.01f, {.palette = true});
    Run(off, two, 0.6f, {.palette = true});
    assert(off.press > 0.0f && off.presses == 2);
    Run(off, two, 0.02f, hold);
    assert(Run(off, two, 3.0f) == Event::FlipUp && off.lowered == 0.0f && off.palette == Palette::BlackHot && off.presses == 0);
    // And if they are up it is no use pressing.
    assert(Run(off, two, 1.0f, {.palette = true}) == Event::None && off.reach == 0.0f);

    // A menu: no key counts, what was held is let go of, and with the game paused nothing moves.
    Controls menu = c;
    Run(menu, two, 0.1f, hold);
    assert(Run(menu, two, 1.0f, {.playing = false}) == Event::None && menu.down && menu.lowered == 1.0f);
    assert(Run(menu, two, 0.5f, hold) == Event::Open && Run(menu, two, 0.1f, {.playing = false}) == Event::None && !menu.picking);
    Run(menu, two, 0.1f, hold);
    Run(menu, two, 0.8f);
    const float half_way = menu.lowered;
    assert(half_way > 0.0f && half_way < 1.0f);
    Run(menu, two, 1.0f, {.playing = false, .pace = 0.0f});
    assert(menu.lowered == half_way && Run(menu, two, 2.0f) == Event::None && menu.lowered == 0.0f);

    // Held: the picker, one step on, and the other pair is swapped in on release.
    assert(Run(c, two, 0.5f, hold) == Event::Open && c.picking && c.down);
    assert(c.Tick(0.01f, {.goggles = true, .step = 1}, two) == Event::Move && c.pick == Device::Gen1);
    assert(c.Tick(0.01f, {}, two) == Event::Choose && c.chosen == Device::Gen1);
    Run(c, two, 2.5f);
    assert(c.wearing == Device::Gen1 && c.lowered == 1.0f && c.mode == Mode::NightVision);
    // The wheel turned with the key just down opens it too, one on already, and what is then let go of is no tap.
    Controls quick = c;
    quick.Tick(0.01f, hold, two);
    assert(quick.Tick(0.01f, {.goggles = true, .step = -1}, two) == Event::Open && quick.picking && quick.pick == Device::ThermalHigh);
    assert(quick.Tick(0.01f, {}, two) == Event::Choose && quick.chosen == Device::ThermalHigh && quick.down);
    // Generation 1 has no thermal picture to step to.
    assert(Run(c, two, 1.0f, {.palette = true}) == Event::None && c.reach == 0.0f);

    // Dropped off the head while picking.
    Run(c, two, 0.5f, hold);
    assert(c.Tick(0.01f, {.goggles = true, .drop = true}, two) == Event::Drop && c.pick == Device::Gen1);
    Run(c, Bit(Device::ThermalHigh), 0.05f, hold);
    assert(c.wearing != Device::Gen1 && c.lowered == 0.0f && c.pick == Device::ThermalHigh);

    // The fused pair: night vision, fused, then the thermal pictures, and back.
    Controls f;
    const uint32_t fusion = Bit(Device::Fusion);
    Run(f, fusion, 0.1f, hold);
    Run(f, fusion, 1.5f);
    // With none on, the key is a thermal sight's, if there is one.
    Controls bare;
    assert(Run(bare, 0, 0.01f, {.palette = true}) == Event::None);
    assert(Run(bare, 0, 0.01f, {.palette = true, .sight = true}) == Event::Palette && bare.palette == Palette::BlackHot);
    assert(Run(bare, 0, 0.01f, {.palette = true, .sight = true}) == Event::Palette && bare.palette == Palette::WhiteHot);
    const Keys palette{.palette = true};
    assert(f.mode == Mode::NightVision);
    Run(f, fusion, 1.5f, palette);
    assert(f.mode == Mode::Fusion);
    Run(f, fusion, 1.5f, palette);
    assert(f.mode == Mode::Thermal && f.palette == Palette::WhiteHot);
    for (int i = 0; i < 4; i++) {
        Run(f, fusion, 1.5f, palette);
    }
    assert(f.mode == Mode::NightVision);
    std::puts("logic: ok");
}
