#include "check.hpp"
#include "game.hpp"

#include "core/external_pad.hpp"
#include "core/host.hpp"
#include "ol/feature.hpp"
#include "ol/second_pad.hpp"

using namespace ol;

namespace {

constexpr int32_t mine = 0; /* which the fake game reads too, so the menu listens to it */
constexpr int32_t theirs = 7;
constexpr uint32_t ofSystem = 0x80000000;

GamePad padWith(uint32_t held, uint8_t leftX = 128) {
    return {.buttons = held, .leftX = leftX, .leftY = 128, .rightX = 128, .rightY = 128, .isConnected = true};
}

GamePad read(int32_t id, GamePad pad) {
    ol_core_external_pad(&pad, id);
    return pad;
}

/* What the game gets of both when it reads them one after the other. */
struct Seen {
    GamePad mine;
    GamePad theirs;
};

Seen readBoth(const GamePad &first, const GamePad &second) {
    const GamePad a = read(mine, first);
    return {.mine = a, .theirs = read(theirs, second)};
}

void share(PadSharing sharing) {
    test::start();
    test::press(buttons::l1); /* the menu listens to this one */
    sharePads(sharing);
    readBoth(padWith(0), padWith(0));
    test::frame();
}

} // namespace

TEST(withoutSharingTheGameGetsBothControllers) {
    test::start();
    const Seen seen = readBoth(padWith(buttons::cross), padWith(buttons::square, 0));
    test::frame();
    CHECK_EQUAL(seen.mine.buttons, buttons::cross);
    CHECK_EQUAL(seen.theirs.buttons, buttons::square);
    CHECK_EQUAL(static_cast<int32_t>(seen.theirs.leftX), 0);
    CHECK(!hasSecondPad());
    CHECK_EQUAL(secondPad().held, 0U);
}

TEST(theSecondControllerIsKeptFromTheGame) {
    share(PadSharing::Separate);
    GamePad second = padWith(buttons::square | buttons::r2, 255);
    second.r2 = 200;
    const Seen seen = readBoth(padWith(buttons::cross), second);
    test::frame();
    CHECK_EQUAL(seen.mine.buttons, buttons::cross);
    CHECK_EQUAL(seen.theirs.buttons, 0U);
    CHECK_EQUAL(static_cast<int32_t>(seen.theirs.leftX), 128);
    CHECK_EQUAL(static_cast<int32_t>(seen.theirs.r2), 0);
    CHECK(seen.theirs.isConnected);
    CHECK(hasSecondPad());
    CHECK(secondPad().isPressed(buttons::square));
    CHECK_EQUAL(static_cast<int32_t>(secondPad().leftStick.x), 127);
}

TEST(aButtonOfTheSecondControllerIsPressedOnce) {
    share(PadSharing::Separate);
    readBoth(padWith(0), padWith(buttons::square));
    test::frame();
    CHECK(secondPad().isPressed(buttons::square));
    readBoth(padWith(0), padWith(buttons::square));
    test::frame();
    CHECK(!secondPad().isPressed(buttons::square));
    CHECK(secondPad().isHeld(buttons::square));
    /* A short tap between two frames counts too. */
    readBoth(padWith(0), padWith(0));
    readBoth(padWith(0), padWith(buttons::cross));
    readBoth(padWith(0), padWith(0));
    test::frame();
    CHECK(secondPad().isPressed(buttons::cross));
    CHECK(!secondPad().isHeld(buttons::cross));
}

TEST(swappedControllersTradePlaces) {
    share(PadSharing::Swapped);
    GamePad second = padWith(buttons::square, 255);
    second.l2 = 90;
    read(theirs, second);
    const Seen seen = readBoth(padWith(buttons::cross | ofSystem, 0), second);
    test::frame();
    CHECK_EQUAL(seen.mine.buttons, buttons::square | ofSystem); /* what the console says stays with its controller */
    CHECK_EQUAL(static_cast<int32_t>(seen.mine.leftX), 255);
    CHECK_EQUAL(static_cast<int32_t>(seen.mine.l2), 90);
    CHECK_EQUAL(seen.theirs.buttons, 0U);
    CHECK_EQUAL(secondPad().held, 0U); /* the console had it for itself */
    readBoth(padWith(buttons::cross, 0), second);
    test::frame();
    CHECK_EQUAL(secondPad().held, buttons::cross);
    CHECK_EQUAL(static_cast<int32_t>(secondPad().leftStick.x), -128);
}

TEST(aSingleControllerKeepsTheGame) {
    for (const PadSharing sharing : {PadSharing::Separate, PadSharing::Swapped}) {
        test::start();
        test::press(buttons::l1);
        sharePads(sharing);
        const GamePad seen = read(mine, padWith(buttons::cross, 0));
        CHECK_EQUAL(seen.buttons, buttons::cross);
        CHECK_EQUAL(static_cast<int32_t>(seen.leftX), 0);
        CHECK(!hasSecondPad());
    }
}

TEST(whoIsLeftGetsTheGame) {
    share(PadSharing::Separate);
    GamePad off = padWith(0);
    off.isConnected = false;
    GamePad seen = {};
    for (int32_t i = 0; i < 200; i++) {
        read(mine, off);
        seen = read(theirs, padWith(buttons::cross));
    }
    CHECK_EQUAL(seen.buttons, buttons::cross);
    CHECK(!hasSecondPad());

    /* The first one is itself again when it comes back, also with another number. */
    read(mine, padWith(0));
    CHECK_EQUAL(read(theirs, padWith(buttons::cross)).buttons, 0U);
    for (int32_t i = 0; i < 200; i++) {
        read(theirs, padWith(0));
    }
    CHECK_EQUAL(read(9, padWith(buttons::circle)).buttons, buttons::circle);
    CHECK_EQUAL(read(theirs, padWith(buttons::cross)).buttons, 0U);
}

TEST(aThirdControllerDoesNothing) {
    share(PadSharing::Separate);
    CHECK_EQUAL(read(9, padWith(buttons::cross)).buttons, 0U);
    readBoth(padWith(0), padWith(0));
    test::frame();
    CHECK(!secondPad().isPressed(buttons::cross));
}

TEST(theGameGetsBothBackAfterwards) {
    share(PadSharing::Separate);
    sharePads(PadSharing::Off);
    CHECK_EQUAL(read(theirs, padWith(buttons::cross)).buttons, buttons::cross);
    test::frame();
    CHECK(!hasSecondPad());
    CHECK_EQUAL(secondPad().held, 0U);
}
