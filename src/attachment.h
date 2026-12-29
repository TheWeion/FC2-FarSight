// A model of the layer's, made as an entity of its own and bound to a bone of another's. No save holds one.
#pragma once

#include <cstdint>

namespace NightVision {

class Attachment {
public:
    static constexpr uint32_t kRoot = 0; // the parent's first bone

    static bool Install();

    // One for each place a model may be, for the plugin's whole life.
    Attachment();
    Attachment(const Attachment&) = delete;
    Attachment& operator=(const Attachment&) = delete;

    // Once a frame on the game thread: `archetype`, a literal, on `parent`'s bone of that name's CRC-32, at `matrix` in the
    // bone's space. Null for either takes it off. The entity once it is there, or null while it loads.
    uint8_t* Show(uint8_t* parent, const char* archetype, uint32_t bone, const float (&matrix)[16]);
    // Lets go of it as the world, which frees it, unloads.
    void Forget();
    uint8_t* Entity() const;

    static void SetVisible(uint8_t* entity, bool visible);
    // Drawn when and as its parent is: hidden with it, and close to the eye in the same viewports.
    static void DrawAs(uint8_t* parent, uint8_t* entity);

private:
    void TakeOff();
    void Ask();

    const uint8_t* m_parent = nullptr; // only ever compared
    const char* m_archetype = nullptr;
    uint8_t* m_proxy = nullptr;
    unsigned long long m_asked = 0;
    bool m_warned = false;
    float m_matrix[16] = {};
};

}
