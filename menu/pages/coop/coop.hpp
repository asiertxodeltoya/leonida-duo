#pragma once

#include "ol/ol.hpp"

/* Two people play the story together: on one console with two controllers, or each on their own. */
extern const ol::Page coopPage;
extern const ol::Feature coopFeature;

extern const ol::Page onlinePage;
extern const ol::Feature onlineFeature;

/* There is one companion, so only one of the two ways goes at a time. */
void endSameConsole();
void endOnline();
