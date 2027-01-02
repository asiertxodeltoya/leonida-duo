#pragma once

#include "coop/arms.hpp"
#include "coop/cast.hpp"
#include "coop/deeds.hpp"
#include "coop/mirror.hpp"
#include "coop/walker.hpp"

/* What somebody on another console has to do with others who are here. */
struct Company {
    ol::Person opponent;  /* whom they fight, or nobody */
    ol::Vehicle vehicle;  /* the one they are in, or an empty one when it is not here */
    int32_t seat = 0;
};

/* Somebody who plays along: the protagonist that the player is not, whom the story has there in some missions and whom
 * this makes in all others, or a player on another console. */
class Companion {
  public:
    struct Options {
        bool isInvincible;
        bool comesAlong; /* gets to the player when they are far apart */
        Walker::Way way;
    };

    /* Call it in every frame in which there should be one. */
    void update(const ol::Input &input, const Options &options);

    /* The same for a player on another console. */
    void mirror(const PeerState &state, float age, const Company &company);

    /* How much the player here hurt them in this frame, in the unit of PeerState::harm. */
    [[nodiscard]] int32_t harm() const { return harm_; }

    /* Nobody is needed any more. */
    void leave();

    /* Without touching anybody, for when the game has removed everything. */
    void forget() { *this = {}; }

    /* Puts them beside the player, or into the same vehicle. */
    void bringHere();

    [[nodiscard]] const ol::Person &person() const { return person_; }

    /* Whether they belong to the story, and not to the menu. */
    [[nodiscard]] bool isOfStory() const { return !isMade_; }

    /* Whether the last tries to make one did not work. */
    [[nodiscard]] bool hasFailed() const;

    static constexpr auto needs =
        ol::listOf<Walker::needs, Mirror::needs, menu::natives::pedPartner, menu::natives::pedIgnoreEvents,
                   menu::natives::pedEnterVehicle, menu::natives::pedLeaveVehicle, menu::natives::pedSeat, menu::natives::cutscenePlaying,
                   ol::natives::pedSetGroup, ol::natives::entityMove, ol::natives::entityVisible, ol::personNeeds, ol::Entity::keepNeeds, ol::Entity::removeNeeds,
                   ol::Entity::invincibleNeeds, ol::Person::reviveNeeds, ol::Person::enterNeeds,
                   menu::natives::entityOnlyHurtByPlayer,
                   ol::Vehicle::seatNeeds>;

  private:
    struct Look {
        uint64_t model = 0;
        uint32_t outfit = 0;

        bool operator==(const Look &) const = default;
    };

    /* Decides now and then who it is. */
    void look(const Look &look, const ol::Vec3 &place, bool takesPartner);
    bool takeNearPartner();
    void letGo(); /* takes a made one out of the world, and gives the one of the story back to it */
    void takeStoryPartner(const ol::Person &partner);
    void make(const Look &look, const ol::Vec3 &place);
    static void appeared(const ol::Person &person);
    void prepare(const ol::Person &person);
    void useVehicle();
    void setHidden(bool on);
    bool standsUp(const PeerState &state);
    void sit(const Company &company);
    void measureHarm();
    void tellAim(bool aims);
    void protect(bool on);

    ol::Person person_;
    Walker walker_;
    Mirror mirror_;
    Arms arms_;
    Replay replay_;
    uint32_t outfit_ = 0; /* what a made one wears */
    uint32_t askedOutfit_ = 0; /* the same of the one that the game is making */
    bool isMade_ = false;
    bool isAsked_ = false; /* the game is making one */
    bool isHidden_ = false;
    bool isRiding_ = false;
    bool isInvincible_ = false;
    uint32_t protected_ = 0; /* the frame in which that was last told */
    int32_t failures_ = 0;
    Look wanted_; /* of a player on another console */
    bool isRefused_ = false; /* it did not load */
    bool isDown_ = false;    /* as they died on their own console */
    float fallen_ = 0.0F;    /* seconds since they died only here */
    int32_t health_ = 0;     /* when they were last looked at, or 0 for not yet */
    int32_t harm_ = 0;
    float untilLook_ = 0.0F; /* seconds */
    float gunUpFor_ = 0.0F; /* seconds of these */
    float aimsFor_ = 0.0F;  /* seconds since their player raised the gun */
    float untilSeat_ = 0.0F; /* the same, until they are put into their seat again */
};

/* Whom others take the made ones for: friends of the player. */
inline constexpr uint32_t groupOfPlayer = 0x6f0783f5;

/* The one on this console, whom the second controller moves. */
extern Companion companion;

bool isInCutscene();

/* The model of the protagonist that this one is not. */
uint64_t otherProtagonist(uint64_t model);
