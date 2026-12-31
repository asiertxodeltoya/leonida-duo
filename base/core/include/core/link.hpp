#pragma once

#include "ol/link.hpp"

namespace ol {

void resetLink();

/* Once per frame, before the features run. */
void updateLink(float seconds);

} // namespace ol
