#pragma once

#include "coop/peer.hpp"

/* What a player does besides walking: aiming, shooting, crouching, and whatever takes a while in one place, such as
 * fishing or a dance. */

/* Whether the other consoles can show its shots. What explodes would hurt people there too, so that is left out. */
bool isGun(uint32_t weapon);

/* What somebody needs in their hands for what they do in one place, or 0. */
uint32_t toolOf(const PeerState &state);

/* On the console of that player. */
class Deeds {
  public:
    /* Call it in every frame. The rest of the state has to be there already. */
    void tell(PeerState &state);

    void forget() { *this = {}; }

  private:
    struct Act {
        uint32_t file = 0;
        uint32_t name = 0;
    };

    void aim(PeerState &state);
    void lookIntoBag(const ol::Player &player);
    Act findPlayed(const ol::Player &player);
    Act find(const ol::Player &player, const PeerState &state);

    static constexpr int32_t mostItems = 80;

    uint16_t shots_ = 0;
    float sinceShot_ = 1.0F; /* seconds */
    float stillFor_ = 0.0F;
    ol::Person owner_;                /* of the bag that was looked into */
    int16_t amounts_[mostItems] = {}; /* one more than there are, or 0 for not known yet */
    int32_t nextItem_ = 0;
    uint32_t meal_ = 0;    /* a thing to do */
    float mealFor_ = 0.0F; /* seconds that it still takes */
    Act played_;           /* one that the game began */
    int32_t nextClip_ = 0;
};

/* On the others, for the one who stands for that player. */
class Replay {
  public:
    /* Returns whether they are busy in one place, so nobody should tell them to walk. They only begin once they have
     * the tool, as they do not change what is in their hands any more then. */
    bool act(const ol::Person &person, const PeerState &state, bool hasTool);

    /* Also from a vehicle. Somebody who was told to raise their gun fires it once it is up. All others only get a
     * bullet that begins near them. Returns whether they fire their own one now. */
    bool shoot(const ol::Person &person, const PeerState &state, bool raisesGun);

    void crouch(const ol::Person &person, bool on);

    /* Somebody new stands for them. The shots that they had fired by then are over. */
    void forget() { *this = {}; }

  private:
    void count(const PeerState &state);
    void watchShots(const ol::Person &person, bool raisesGun);
    void prepare(const ol::Person &person, uint32_t weapon);
    void begin(const ol::Person &person);

    uint32_t file_ = 0;
    uint32_t name_ = 0;
    float since_ = 0.0F; /* seconds */
    bool hasBegun_ = false;
    bool isChecked_ = false;
    bool knowsShots_ = false;
    uint16_t shots_ = 0;
    int32_t waiting_ = 0; /* shots that are still to be shown */
    float untilShot_ = 0.0F;
    float raising_ = 0.0F;     /* seconds since they were told to raise it */
    ol::Person harmless_;      /* whose shots hurt nobody here */
    uint32_t loaded_ = 0;      /* the weapon that was made ready to fire */
    bool isFull_ = false;      /* its magazine, too */
    bool isStuck_ = false;     /* the game does not have them fire it */
    int32_t fired_ = 0;        /* shots that they were told to fire since they raised it */
    int32_t seen_ = 0;         /* those that the game did */
    int32_t unseen_ = 0;       /* since the last one that the game did */
    float unseenFor_ = 0.0F;   /* seconds */
    bool wasShooting_ = false;
    float untilCrouch_ = 0.0F;
};
