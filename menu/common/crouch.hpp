#pragma once

#include "ol/ol.hpp"

/* Returns false when they cannot now. */
bool setCrouched(const ol::Person &person, bool on);

bool isCrouched(const ol::Person &person);

inline constexpr auto crouchNeeds = ol::listOf<ol::addresses::entityObject, ol::values::entityId,
                                               menu::addresses::pedMovement, menu::addresses::pedSignalCrouch>;
