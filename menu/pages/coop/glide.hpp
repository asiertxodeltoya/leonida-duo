#pragma once

#include "coop/street.hpp"

/* Keeps a vehicle where the one on the other console is. The game still turns its wheels and lets it bump into things.
 * Call it in every frame. */
void glide(const ol::Vehicle &vehicle, const ol::Vec3 &place, const ol::Vec3 &way, const Turn &turn);

/* Takes one out of the world. When the player is in it, it stays, and is theirs. */
void removeOrLeave(const ol::Vehicle &vehicle);

inline constexpr auto glideNeeds = ol::listOf<ol::natives::entityMove, ol::Entity::velocityNeeds,
                                              ol::Entity::spinNeeds, ol::Entity::turnNeeds>;
