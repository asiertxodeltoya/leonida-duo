#pragma once

#include "ol/types.hpp"

namespace ol {

/* One message of a feature, on its way between the core and the loader. The other side may read it while it is being
 * written, so it has a seal that only fits the whole of it. */
struct LinkParcel {
    static constexpr uint32_t mostBytes = 1024; /* so that a packet with it is never split on its way */

    uint32_t number; /* 0 for none */
    uint32_t size;
    uint8_t bytes[mostBytes];
    uint32_t seal;

    [[nodiscard]] constexpr uint32_t rightSeal() const {
        uint32_t hash = 0x811c9dc5U;
        const auto add = [&hash](uint32_t byte) { hash = (hash ^ byte) * 0x01000193U; };
        for (uint32_t shift = 0; shift < 32; shift += 8) {
            add((number >> shift) & 0xFFU);
            add((size >> shift) & 0xFFU);
        }
        for (uint32_t i = 0; i < size && i < mostBytes; i++) {
            add(bytes[i]);
        }
        return hash;
    }

    [[nodiscard]] constexpr bool isWhole() const { return number != 0 && size <= mostBytes && seal == rightSeal(); }
};

/* The connection to the menus on other consoles. The loader has it, as the game itself may not use the network like
 * that. Each field is written by one side only. */
struct LinkBox {
    static constexpr int32_t mostPlayers = 4;
    static constexpr int32_t codeSize = 12;
    static constexpr int32_t versionSize = 16;

    /* What the player wants. All texts end with a zero. */
    struct Wish {
        uint32_t role;    /* a LinkRole */
        char address[48]; /* for a guest */
        char code[codeSize];
        char game[versionSize];
        char menu[versionSize];
    };

    /* From the core. */
    uint32_t wishNumber; /* goes up after each change of the wish */
    Wish wish;
    LinkParcel out;

    /* From the loader. */
    uint32_t answered; /* the number of the wish that the rest is about */
    uint32_t status;   /* a LinkStatus */
    uint32_t own;      /* which player this console is; the host is 0 */
    uint32_t players;  /* a bit for each one who is there, also this one */
    char code[codeSize];
    uint32_t pings[mostPlayers]; /* milliseconds there and back, or 0 */
    LinkParcel in[mostPlayers];  /* the newest message of each */
};

} // namespace ol
