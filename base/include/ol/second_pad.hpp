#pragma once

#include "ol/input.hpp"

/*
 * The controller of a second person who plays along on the same console. They sign in as another user, or as a guest.
 *
 *     sharePads(PadSharing::Separate);         // once
 *     if (secondPad().isPressed(buttons::square)) {
 *         companion.jump();
 *     }
 *
 * The first controller is the one that the menu listens to when the sharing starts. It keeps the game and the menu.
 */

namespace ol {

enum class PadSharing : uint8_t {
    Off,      /* the game gets every controller, as without the menu */
    Separate, /* the game and the menu only get the first one, and secondPad() has the other */
    Swapped,  /* the other way round: the second person has the game and the menu, and secondPad() is the first one */
};

/* Takes effect with the next time the game reads the controllers. While there is no second one, the game keeps the
 * first one in any case, so nobody is left without a character. */
void sharePads(PadSharing sharing);
PadSharing padSharing();

/* Whether there are two controllers to share. It is only known while they are shared. */
bool hasSecondPad();

/* What the game does not get, in this frame. Nothing is held while there is no second controller. */
const Input &secondPad();

} // namespace ol
