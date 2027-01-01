#pragma once

#include "coop/street.hpp"

/* Keeps a vehicle where the one on the other console is. The game still turns its wheels and lets it bump into things.
 * Call it in every frame. */
void glide(const ol::Vehicle &vehicle, const ol::Vec3 &place, const ol::Vec3 &way, const StreetTurn &turn);

/* Where a vehicle on the other console is by now. The messages arrive unevenly, so each one only corrects the guess a
 * bit. Taking each for the truth would make the vehicle speed up and slow down all the time. */
class Track {
  public:
    /* Call it once in every frame. `isNews` is whether they have said another place or way since the last one, and `age`
     * how many seconds ago that was. */
    ol::Vec3 follow(const ol::Vec3 &told, const ol::Vec3 &way, bool isNews, float age);

  private:
    ol::Vec3 place_;
};

/* Trains stay those of each console. The game makes a new one as soon as a part of one is gone, in the place of what is
 * left of it, and they throw each other into the air. */
bool isOnRails(const ol::Vehicle &vehicle);

/* Takes the parked ones of this console out of the way of a vehicle that was just made here for another console, as each
 * console parks its own ones. Two in one place would throw each other around. */
void clearSpotOf(const ol::Vehicle &vehicle);

/* Takes one out of the world. When the player is in it, it stays, and is theirs. */
void removeOrLeave(const ol::Vehicle &vehicle);

inline constexpr auto glideNeeds = ol::listOf<ol::natives::entityMove, ol::Entity::velocityNeeds,
                                              ol::Entity::spinNeeds, ol::Entity::turnNeeds, ol::nearbyNeeds,
                                              ol::Entity::removeNeeds, ol::Vehicle::seatNeeds>;
