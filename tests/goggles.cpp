// Holds the housing's swing and meshes to the picture Screen draws. tests/screen.cpp built with REAL_GOGGLES and
// src/goggles.cpp draws the two together.
#include "../src/goggles.cpp"

#undef NDEBUG
#include <cassert>
#include <cstdio>

int main() {
    assert(Angle(1.0f) == 0.0f && Angle(2.0f) == 0.0f && Angle(-1.0f) == Angle(0.0f));
    for (float at = 0.0f; at < 1.0f; at += 0.001f) {
        assert(Angle(at) > 0.0f && std::fabs(Angle(at + 0.001f) - Angle(at)) < 0.01f);
        // From the picture's coming into sight the glass is turned as the picture is squashed.
        const float radius = 0.49f * Squash(at);
        assert(Below(at) + radius < -0.5f || std::fabs(std::cos(Angle(at)) - Squash(at)) < 0.01f);
    }
    for (size_t i = 0; i < kRears.size(); i++) {
        const Rear& rear = kRears[i];
        const Spec& spec = SpecOf(static_cast<Device>(i));
        assert(rear.indexCount % 3 == 0 && rear.vertexCount < 65536);
        // Down, its glass is as wide as the picture and where that is: something is there just past the rim on every side.
        const float radius = (std::min)(0.48f * spec.fieldOfView / 40.0f, 0.49f) * 2.0f * kHalf;
        bool met[4] = {};
        for (uint32_t at = 0; at < rear.indexCount; at++) {
            const uint32_t index = rear.indices[at / 2] >> (at % 2 * 16) & 0xFFFF;
            assert(index < rear.vertexCount);
            const uint32_t* vertex = rear.vertices + index * 4;
            const float x = static_cast<int16_t>(vertex[0]) / 50.0f, y = static_cast<int16_t>(vertex[0] >> 16) / 50.0f;
            const float z = static_cast<int16_t>(vertex[1]) / 50.0f, ahead = y + rear.away;
            if (ahead < 1.0f) {
                continue;
            }
            const float across = std::fabs(x) / ahead - (spec.tubes == 2 ? 0.36f * radius : 0.0f), up = z / ahead;
            const float out = std::sqrt(across * across + up * up) / radius;
            if (out > 0.93f && out < 1.25f) {
                met[across > std::fabs(up) ? (x > 0.0f) : 2 + (up > 0.0f)] = true;
            }
        }
        for (const bool each : met) {
            assert(each);
        }
    }
    std::printf("goggles: the housing goes with the picture\n");
}
