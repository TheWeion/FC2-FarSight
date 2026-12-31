// A model of the layer's, made as an entity of its own and bound to a bone of another's, or set down in the world. No save
// holds one: a bound one is left out of it, and one that is not has an archetype whose persist level is none.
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
    // bone's space. Null for either takes it off. The entity once it is there, or null while it loads. A gun, unlike a body, does not
    // tell what is on it how its own place is rounded, so that is seen to.
    uint8_t* Show(uint8_t* parent, const char* archetype, uint32_t bone, const float (&matrix)[16], bool onGun = false);
    // The same, but bound to nothing and `matrix` in the world's space.
    uint8_t* Put(const char* archetype, const float (&matrix)[16]);
    // Lets go of it as the world, which frees it, unloads.
    void Forget();
    uint8_t* Entity() const;
    // What binds it to its bone, only to be compared; null while it is bound to none.
    const uint8_t* Binding() const;

    // Where an entity's bone was last posed, in its skeleton's space.
    static bool Pose(uint8_t* entity, uint32_t bone, float (&matrix)[16]);

    static void SetVisible(uint8_t* entity, bool visible);
    // Drawn when and as its parent is: hidden with it, and close to the eye in the same viewports.
    static void DrawAs(uint8_t* parent, uint8_t* entity);
    // Whether it is drawn close to the eye in any, as a gun in his hands is, and not with the world.
    static bool Near(uint8_t* entity);
    // The engine's, as it tells a graphic component what the world's floats leave out of its place.
    void Settle(const uint8_t* graphic);

private:
    uint8_t* Keep(const uint8_t* parent, const char* archetype);
    void SetMatrix(uint8_t* entity, const float (&matrix)[16]);
    void TakeOff();
    void Ask();

    const uint8_t* m_parent = nullptr; // only ever compared
    const char* m_archetype = nullptr;
    uint8_t* m_proxy = nullptr;
    unsigned long long m_asked = 0;
    bool m_warned = false;
    bool m_set = false; // whether it has been given m_matrix
    float m_matrix[16] = {};
    // On a gun, its graphic component and its parent's, and what its own place leaves out.
    uint8_t* m_graphic = nullptr;
    const uint8_t* m_parentGraphic = nullptr;
    float m_rest[3] = {};
};

}
