#pragma once

#include "coop/peer.hpp"

/* Lets a person do what the player on the other console does. They walk by themselves, so that it looks right, and this
 * keeps them where the other one is. */
class Mirror {
  public:
    /* Call it in every frame. `age` is how old the state is, in seconds, and `opponent` whom they fight, if anybody.
     * `aimed` is where they point the gun in their hands, or null when it is down. */
    void follow(const ol::Person &person, const PeerState &state, float age, const ol::Person &opponent,
                const ol::Vec3 *aimed = nullptr);

    /* For one of many: whoever walks slowly hears less often where to go, as finding a way takes time. */
    void beOneOfMany() { isOneOfMany_ = true; }

    /* Lets them feel a hit for a moment, before they are told anything again. */
    void flinch();

    /* Whether they were told to have the gun up. */
    [[nodiscard]] bool isAiming() const { return isAiming_; }

    /* They fire now, and a new order would cut that off. */
    void letShoot() { sinceShot_ = 0.0F; }

    void forget() { *this = {}; }

    static constexpr auto needs = ol::listOf<menu::natives::pedGoTo, menu::natives::pedStandStill,
                                             menu::natives::pedJump, menu::natives::pedWantHeading,
                                             menu::natives::pedWantPace, menu::natives::pedRagdoll,
                                             menu::natives::pedGettingUp, ol::natives::entityMove,
                                             ol::natives::pedAttack, ol::natives::pedStopTasks>;

  private:
    void walk(const ol::Person &person, const ol::Vec3 &place, float heading, float pace);
    void stand(const ol::Person &person, float heading);
    void aim(const ol::Person &person, const ol::Vec3 &way, const ol::Vec3 &aimed, float pace);
    void beginAnew();
    bool fight(const ol::Person &person, const ol::Person &opponent, float distance);

    bool isOneOfMany_ = false;
    bool isWalking_ = false;
    bool isFighting_ = false;
    bool isAiming_ = false;
    bool knowsJumps_ = false;
    uint32_t jumps_ = 0;
    float jump_ = 0.0F; /* seconds until it is over */
    float flinch_ = 0.0F; /* the same */
    float since_ = 0.0F; /* seconds since they were told where to go */
    float heading_ = 0.0F;
    float pace_ = 0.0F;
    float sinceShot_ = 1.0F; /* seconds */
    ol::Vec3 gaze_; /* to where they aim, 1 long */
};

/* How they have to walk to be as fast: 1, 2 or 3. `behind` is how many metres they lack, or a negative number when they
 * are too far. */
float paceFor(float speed, float behind);
