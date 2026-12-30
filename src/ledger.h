// Who has which goggles, with no engine in it: the shop, the ground and Inventory Overhaul's Items settled
// against what the player carries. Kept as text on the player's entity. Tested by tests/gear.cpp.
#pragma once

#include "devices.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace NightVision {

// Items, as Inventory Overhaul keeps it: a record a line, ours "item <id> <count> <sound>". Every other line is
// left as it is.
namespace Items {
    // Inventory Overhaul reads this much, its end included; a longer text would lose its tail.
    inline constexpr size_t kMost = 16384;

    inline std::string_view Word(std::string_view& line) {
        line.remove_prefix((std::min)(line.find_first_not_of(' '), line.size()));
        const std::string_view word = line.substr(0, line.find(' '));
        line.remove_prefix(word.size());
        return word;
    }

    inline int Number(std::string_view word) {
        int number = 0;
        for (const char c : word) {
            if (c < '0' || c > '9' || number > 9999) {
                return 0;
            }
            number = number * 10 + (c - '0');
        }
        return number;
    }

    // How many of `id` the line holds; -1 for another's line.
    inline int CountIn(std::string_view line, std::string_view id) {
        return Word(line) == "item" && Word(line) == id ? Number(Word(line)) : -1;
    }

    template <class Fn>
    void EachLine(std::string_view text, Fn&& each) {
        while (!text.empty()) {
            const std::string_view line = text.substr(0, text.find('\n'));
            text.remove_prefix((std::min)(line.size() + 1, text.size()));
            each(line);
        }
    }

    inline int Count(std::string_view text, std::string_view id) {
        int count = 0;
        EachLine(text, [&](std::string_view line) { count += (std::max)(CountIn(line, id), 0); });
        return count;
    }

    // Leaves one row with the count, where the first was, or none for 0.
    inline void Set(std::string& text, std::string_view id, int count) {
        const std::string row = "item " + std::string(id) + ' ' + std::to_string(count) + " 0\n";
        std::string out;
        bool written = count <= 0;
        EachLine(text, [&](std::string_view line) {
            if (CountIn(line, id) < 0) {
                out.append(line) += '\n';
            } else if (!written) {
                out += row;
                written = true;
            }
        });
        if (!written) {
            out += row;
        }
        if (out.size() < kMost) {
            text = std::move(out);
        }
    }
}

struct Ledger {
    // What the settling asks of the game.
    struct World {
        // The shop's record that a pair is bought, which keeps it from being sold again.
        virtual bool Bought(Device device) = 0;
        // Takes that record away. False when it is still there.
        virtual bool Unbuy(Device device) = 0;
        // Puts a pair on the ground. False when it cannot.
        virtual bool Place(Device device) = 0;
        // Whether what is bought is kept for the player to pick up, not handed over at once.
        virtual bool Keeps() = 0;

    protected:
        ~World() = default;
    };

    // What has become of the shop's record: none seen, its pair handed over, or its pair waiting to be picked up. Saved as
    // these numbers; one from before there was any waiting has only the first two.
    enum class Sale { None, Done, Waiting };

    struct Pair {
        int carried = 0;
        int listed = 0;      // of those, the ones Items showed when it was last settled
        Sale sale = Sale::None;
        bool operator==(const Pair&) const = default;
    };
    std::array<Pair, kDevices> pairs;

    bool operator==(const Ledger&) const = default;

    // Three numbers a device, in the devices' order; what is missing is zero, as from an older version.
    static Ledger Parse(std::string_view text) {
        Ledger ledger;
        for (Pair& pair : ledger.pairs) {
            pair.carried = Items::Number(Items::Word(text));
            pair.listed = Items::Number(Items::Word(text));
            pair.sale = static_cast<Sale>((std::min)(Items::Number(Items::Word(text)), 2));
        }
        return ledger;
    }

    std::string Text() const {
        std::string text;
        for (const Pair& pair : pairs) {
            text += std::to_string(pair.carried) + ' ' + std::to_string(pair.listed) + ' ' + std::to_string(static_cast<int>(pair.sale)) + ' ';
        }
        return text;
    }

    uint32_t Carried() const {
        uint32_t carried = 0;
        for (size_t i = 0; i < kDevices; i++) {
            carried |= pairs[i].carried > 0 ? 1u << i : 0;
        }
        return carried;
    }

    // Bought, and not yet picked up.
    uint32_t Waiting() const {
        uint32_t waiting = 0;
        for (size_t i = 0; i < kDevices; i++) {
            waiting |= pairs[i].sale == Sale::Waiting ? 1u << i : 0;
        }
        return waiting;
    }

    // Settle after any of these: it lists what changed.
    // Picked up off the ground.
    void Take(Device device) { pairs[static_cast<size_t>(device)].carried++; }

    // Picked up where it was waiting, which it can be once.
    void Collect(Device device) {
        Pair& pair = pairs[static_cast<size_t>(device)];
        if (pair.sale == Sale::Waiting) {
            pair.sale = Sale::Done;
            pair.carried++;
        }
    }

    bool Drop(Device device, World& world) {
        Pair& pair = pairs[static_cast<size_t>(device)];
        if (pair.carried <= 0 || !world.Place(device)) {
            return false;
        }
        pair.carried--;
        return true;
    }

    // Sets new purchases aside or hands them over, drops what was dropped from Items, takes in what was added there, and lists the
    // rest. A record that is missing means nothing: a loading save may not have brought it back yet.
    void Settle(std::string& items, World& world) {
        for (size_t i = 0; i < kDevices; i++) {
            const Device device = static_cast<Device>(i);
            Pair& pair = pairs[i];
            if (pair.sale == Sale::None && world.Bought(device)) {
                pair.sale = Sale::Waiting;
            }
            if (!world.Keeps()) {
                Collect(device);
            }
            int change = Items::Count(items, kSpecs[i].item) - pair.listed;
            pair.carried += (std::max)(change, 0);
            // One that cannot be put down gets its row back below.
            while (change < 0 && Drop(device, world)) {
                change++;
            }
            // With the last one gone the shop sells it again. If its record stays, so does the mark: a pair that
            // cannot be bought twice is better than one credited every frame.
            if (pair.carried == 0 && pair.sale == Sale::Done && world.Unbuy(device)) {
                pair.sale = Sale::None;
            }
            if (Items::Count(items, kSpecs[i].item) != pair.carried) {
                Items::Set(items, kSpecs[i].item, pair.carried);
            }
            pair.listed = Items::Count(items, kSpecs[i].item);
        }
    }
};

}
