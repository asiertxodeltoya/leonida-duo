#pragma once

#include "ol/ol.hpp"

/* Walks a person with a controller. The game moves people by giving them things to do, such as walking to a place. So
 * this always gives them a place a few steps ahead, where the stick points as seen from the camera. */
class Walker {
  public:
    enum class Way : int32_t {
        Around,   /* the game finds a way around what stands there */
        Straight, /* right to it */
    };

    /* Call it in every frame in which the person can walk. */
    void steer(const ol::Person &person, const ol::Input &input, const ol::Vec3 &camera, Way way);

    /* When the person did something else in the meantime. */
    void forget() { *this = {}; }

    [[nodiscard]] bool isWalking() const { return isWalking_; }

    static constexpr auto needs =
        ol::listOf<menu::natives::pedGoTo, menu::natives::pedStandStill, menu::natives::pedJump,
                   menu::natives::pedWantHeading, menu::natives::pedWantPace, ol::natives::pedWalkTo>;

  private:
    [[nodiscard]] bool needsNewPlace(float heading, float pace) const;

    bool isWalking_ = false;
    float heading_ = 0.0F; /* of the last place, in radians */
    float pace_ = 0.0F;    /* on the way there */
    float since_ = 0.0F;   /* seconds since then */
    float jump_ = 0.0F;    /* seconds until the jump is over */
};

/* Where a stick points in the world, as seen from the camera. The length is how far it is pushed: 0 to 1. */
ol::Vec3 stickInWorld(ol::Stick stick, const ol::Vec3 &camera);
