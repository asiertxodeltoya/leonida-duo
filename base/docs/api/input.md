# The controller and the keyboard

`input.hpp`, `second_pad.hpp`, `link.hpp`, `keyboard.hpp`

`padInput()` is the controller in this frame.

```cpp
void jumpAhead() {
    const Vehicle vehicle = Player::current().vehicle();
    if (vehicle && padInput().isPressed(buttons::l3)) {
        vehicle.push({.z = 1.0F}, 8.0F);
    }
}

const Feature jumpFeature = {.frame = jumpAhead};
```

`isPressed` is true in the frame in which a button goes down, and `isHeld` for as long as it is down. The sticks go from
-128 to 127, and up and left are negative.

While the menu is open, the game does not see the D-pad, Cross and Circle, nor R3 when that searches, nor Square on a
row that it can reset, nor Triangle in a menu where rows can be [added to something](shortcuts.md). Your features do not see them
either. The game keeps the sticks and all other buttons, but not the
left stick, L1, R1, Square and Triangle while the player [picks a color](pages.md#a-color-of-the-players-own).

`hideWhileHeld(buttons::r3, buttons::padUp)` keeps a button of your own from the game while another one is held.
`hideButtons(buttons::l1 | buttons::r1)` keeps buttons from the game in this frame, such as while they fly something.
`slowRightStick(0.5F)` lets the game see the right stick moved half as far in this frame, such as near something that
the player wants to look at. Small movements stay as they are. `pretendRightStick({.x = 60})` lets the game see the
stick there in this frame, wherever the player holds it.

`takeController()` gives you the whole controller for this frame, such as for a camera that flies while the player stays
where they are. The game sees nobody touch it, except for the Options button and `pretendRightStick`, and `padInput()` is
empty for your other features. It returns what is really held:

```cpp
void drift() {
    static Vec3 place = cameraPosition();
    const Input &input = takeController();
    place.x += static_cast<float>(input.leftStick.x) * 0.1F * frameSeconds();
    natives::sceneFocus.call(place, Vec3{});
}
```

## A second person

The game reads the controllers of all users who are signed in on the console. `sharePads(PadSharing::Separate)` keeps the
second one from the game and the menu, and gives it to you:

```cpp
void playTogether() {
    if (secondPad().isPressed(buttons::square)) {
        Player::current().heal();
    }
}

const Feature helperFeature = {
    .init = [] { sharePads(PadSharing::Separate); },
    .frame = playTogether,
    .stop =
        [] {
            sharePads(PadSharing::Off);
            return true;
        },
};
```

With `PadSharing::Swapped`, the two trade places: the second person has the game and the menu, and `secondPad()` is the
first controller. The first one is the one that the menu listened to when the sharing began. `hasSecondPad()` tells
whether there are two. When one of them is switched off, the other one gets the game after a moment.

## Other consoles

`link.hpp` connects up to four consoles that run the same menu. Each sends its newest message, and reads those of the
others:

```cpp
struct Wave {
    uint32_t count;
};

uint32_t ownWaves;

void shareWaves() {
    if (linkStatus() != LinkStatus::Connected) {
        return;
    }
    sendToPlayers(Wave{.count = ownWaves});
    for (int32_t player = 0; player < mostPlayers; player++) {
        if (Wave theirs; readFromPlayer(player, theirs) != 0 && theirs.count > ownWaves) {
            showHelp({"Player {1} waves.", player + 1});
        }
    }
}

constexpr Item linkItems[] = {
    Action("Be the host", [] { openLink({.role = LinkRole::Host}); }),
    Action("Leave", closeLink),
};
```

[LINK.md](../LINK.md) tells how it works.

## Typing a text

`typeText` opens the console's keyboard, and calls you when the player confirms what they typed:

```cpp
char name[longestTyped * 3 + 1];

constexpr Item items[] = {
    Action("Type a name",
           [] { typeText("Name", name, [](const char *text) { TextWriter(name).append(text); }); })
        .needs(needs<typingNeeds>),
};
```
