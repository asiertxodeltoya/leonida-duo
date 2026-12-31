#pragma once

#include "ol/ol.hpp"

/* Things people do by themselves in the street, and how the player looks and walks. */
extern ol::Page thingsToDoPage;

/* The number that the game knows a thing to do by, from its name in the list, or 0. */
uint32_t thingNamed(const char *name);

/* Whether it is one of the list. */
bool isThingToDo(uint32_t thing);

extern const ol::Page facePage;
extern const ol::Feature behaviourFeature;
