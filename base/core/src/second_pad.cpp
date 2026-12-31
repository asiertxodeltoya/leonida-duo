#include "core/second_pad.hpp"

#include "core/atomic.hpp"
#include "core/nav.hpp"
#include "core/play.hpp"

namespace ol {

namespace {

constexpr int32_t noController = -1;
constexpr uint32_t ofSystem = 0x80000000; /* says that the console has the controller for itself, not a button */
constexpr uint8_t middle = 128;

/* How often the other controller is read before one counts as gone. */
constexpr int32_t mostReads = 120;

/* What a person does with a controller, in parts that fit into one atomic value each. */
struct Hands {
    uint32_t buttons = 0;
    uint8_t leftX = middle;
    uint8_t leftY = middle;
    uint8_t rightX = middle;
    uint8_t rightY = middle;
};
static_assert(sizeof(Hands) == sizeof(uint64_t));

struct Pulls {
    uint8_t l2 = 0;
    uint8_t r2 = 0;
};

/* One of the two controllers. */
struct Side {
    Atomic<int32_t> id{noController};
    Atomic<int32_t> readsOfOther{mostReads}; /* since this one was read */
    Atomic<Hands> hands{Hands{}};
    Atomic<Pulls> pulls;

    [[nodiscard]] bool isThere() const { return id.load() != noController && readsOfOther.load() < mostReads; }

    void keep(const GamePad &pad) {
        hands.store({.buttons = pad.buttons & ~ofSystem,
                     .leftX = pad.leftX,
                     .leftY = pad.leftY,
                     .rightX = pad.rightX,
                     .rightY = pad.rightY});
        pulls.store({.l2 = pad.l2, .r2 = pad.r2});
        readsOfOther.store(0);
    }

    void passBy() {
        const int32_t reads = readsOfOther.load();
        readsOfOther.store(reads < mostReads ? reads + 1 : reads);
    }

    /* It counts as there at once, until it was not read for a while. */
    void become(int32_t controllerId) {
        forget();
        id.store(controllerId);
        readsOfOther.store(0);
    }

    void forget() {
        id.store(noController);
        readsOfOther.store(mostReads);
        hands.store(Hands{});
        pulls.store(Pulls{});
    }
};

Atomic<PadSharing> wanted;
Side first;
Side second;
Atomic<uint32_t> pressed; /* on the one that the game does not get, since the last frame */
Atomic<uint32_t> lastHeld;
Input input;

void show(GamePad &pad, const Hands &hands, const Pulls &pulls) {
    pad.buttons = (pad.buttons & ofSystem) | hands.buttons;
    pad.leftX = hands.leftX;
    pad.leftY = hands.leftY;
    pad.rightX = hands.rightX;
    pad.rightY = hands.rightY;
    pad.l2 = pulls.l2;
    pad.r2 = pulls.r2;
}

/* The console says nothing about a controller that it has for itself, such as while its own menu is open. */
void keepHands(Side &side, GamePad pad) {
    if ((pad.buttons & ofSystem) != 0) {
        show(pad, Hands{}, Pulls{});
    }
    side.keep(pad);
}

void noteForFeatures(const Side &side) {
    const uint32_t held = side.hands.load().buttons;
    pressed.fetchOr(held & ~lastHeld.exchange(held));
}

Stick stickOf(uint8_t x, uint8_t y) {
    return {.x = static_cast<int8_t>(x - middle), .y = static_cast<int8_t>(y - middle)};
}

} // namespace

void sharePads(PadSharing sharing) {
    if (wanted.exchange(sharing) == sharing) {
        return;
    }
    /* Between the two ways of sharing, the controllers stay who they are. */
    if (sharing == PadSharing::Off) {
        first.forget();
        second.forget();
    }
    pressed.store(0);
    input = {};
}

PadSharing padSharing() {
    return wanted.load();
}

bool hasSecondPad() {
    return wanted.load() != PadSharing::Off && first.isThere() && second.isThere();
}

const Input &secondPad() {
    return input;
}

void resetSecondPad() {
    wanted.store(PadSharing::Off);
    first.forget();
    second.forget();
    pressed.store(0);
    lastHeld.store(0);
    input = {};
}

void sharePad(GamePad &pad, int32_t controllerId, int32_t menuPad) {
    const PadSharing sharing = wanted.load();
    if (sharing == PadSharing::Off) {
        return;
    }
    if (first.id.load() == noController) {
        first.become(menuPad != noController ? menuPad : controllerId);
    }
    if (!pad.isConnected) {
        return; /* it is not kept, so after a moment it counts as gone */
    }
    /* One that was off for a while may come back with another number. */
    if (!first.isThere() && second.isThere() && controllerId != second.id.load()) {
        first.become(controllerId);
    }
    const bool isFirst = controllerId == first.id.load();
    if (isFirst) {
        second.passBy();
        keepHands(first, pad);
    } else {
        /* A third one waits until the second one is gone. */
        if (controllerId != second.id.load() && second.isThere()) {
            show(pad, Hands{}, Pulls{});
            return;
        }
        second.id.store(controllerId);
        first.passBy();
        keepHands(second, pad);
    }
    if (!first.isThere() || !second.isThere()) {
        return; /* whoever is left has the game */
    }
    const bool isSwapped = sharing == PadSharing::Swapped;
    noteForFeatures(isSwapped ? first : second);
    if (!isFirst) {
        show(pad, Hands{}, Pulls{});
    } else if (isSwapped) {
        show(pad, second.hands.load(), second.pulls.load());
    }
}

void updateSecondPad() {
    const uint32_t taps = pressed.exchange(0);
    if (!hasSecondPad()) {
        lastHeld.store(0);
        input = {};
        return;
    }
    const Hands hands = (wanted.load() == PadSharing::Swapped ? first : second).hands.load();
    /* What was pressed in the pause menu of the game was not for the features. */
    input = nextInput(input, hands.buttons, wasGamePaused() ? 0 : taps, stickOf(hands.leftX, hands.leftY),
                      stickOf(hands.rightX, hands.rightY));
}

} // namespace ol
