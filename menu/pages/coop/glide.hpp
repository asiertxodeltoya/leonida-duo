#pragma once

#include "coop/street.hpp"

/* Keeps a vehicle where the one on the other console is. The game still turns its wheels and lets it bump into things.
 * Call it in every frame. */
void glide(const ol::Vehicle &vehicle, const ol::Vec3 &place, const ol::Vec3 &way, const StreetTurn &turn);

/* Takes the parked ones of this console out of the way of a vehicle that was just made here for another console, as each
 * console parks its own ones. Two in one place would throw each other around. */
void clearSpotOf(const ol::Vehicle &vehicle);

/* Takes one out of the world. When the player is in it, it stays, and is theirs. */
void removeOrLeave(const ol::Vehicle &vehicle);

inline constexpr auto glideNeeds = ol::listOf<ol::natives::entityMove, ol::Entity::velocityNeeds,
                                              ol::Entity::spinNeeds, ol::Entity::turnNeeds, ol::nearbyNeeds,
                                              ol::Entity::removeNeeds, ol::Vehicle::seatNeeds>;
