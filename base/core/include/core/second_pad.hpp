#pragma once

#include "core/external_pad.hpp"
#include "ol/second_pad.hpp"

namespace ol {

void resetSecondPad();

/* What the game just read of one controller, possibly on another thread. Changes it to what the game may see.
 * `menuPad` is the controller that the menu listens to, or -1 while there is none. */
void sharePad(GamePad &pad, int32_t controllerId, int32_t menuPad);

/* Once per frame, before the features run. */
void updateSecondPad();

} // namespace ol
