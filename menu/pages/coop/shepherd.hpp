#pragma once

#include "common/tasks.hpp"
#include "coop/street.hpp"

class Robbery;

/* Where somebody sits, who is in a vehicle. */
int8_t seatOf(const ol::Person &person);

/* On the console that makes the streets: chooses who and what is on the streets around the player, and tells the
 * others. */
class Shepherd {
  public:
    static constexpr int32_t mostPeople = 64;
    static constexpr int32_t mostVehicles = 24;

    /* Call it in every frame. `players` are those who stand for each player here, also the one of this console, and
     * `theirs` the own vehicles of the guests, who tell about them by themselves. */
    void update(ol::List<const ol::Person> players, ol::List<const ol::Vehicle> theirs);

    /* Knows whom the player here threatens, or nullptr. What the game has those do is not known, so the others see them
     * cower. */
    void setRobbery(const Robbery *robbery) { robbery_ = robbery; }

    /* The stars of each player, or 0. The police here only know of the player of this console, so they are told to go
     * after the others too. */
    void setStars(ol::List<const int32_t> stars);

    /* The next part of all, for a message. */
    void write(Street &street);

    /* What a guest did to them. `guest` stands for them here. */
    void takeHarm(int32_t player, ol::List<const StreetHarm> harm, const ol::Person &guest);

    /* How many people the guests killed since the last call while somebody saw it. */
    int32_t takeCrimes();

    /* A guest drives away with one of the vehicles, so from now on they tell about it. */
    void giveAway(uint16_t vehicle);

    void forget();

    /* The number that the others know a vehicle by, or 0. */
    [[nodiscard]] uint16_t idOf(const ol::Vehicle &vehicle) const;
    [[nodiscard]] ol::Vehicle vehicle(uint16_t id) const;

    /* The same for people. */
    [[nodiscard]] uint16_t idOf(const ol::Person &person) const;
    [[nodiscard]] ol::Person person(uint16_t id) const;

    static constexpr auto needs =
        ol::listOf<ol::nearbyNeeds, menu::natives::pedInCombat, menu::natives::pedSeat, menu::natives::pedDamage,
                   taskNeeds, menu::natives::pedFlee, ol::natives::pedAttack, ol::Entity::removeNeeds,
                   ol::natives::entityMove, ol::natives::entityHealth, ol::natives::pedMaxHealth,
                   ol::natives::pedVehicle, ol::natives::entityVelocity, ol::Vehicle::seatNeeds,
                   menu::natives::pedIgnoreEvents, ol::natives::pedStopTasks>;

  private:
    struct Shared {
        ol::Entity entity;
        StreetLook look = {};
        uint8_t opponent = PeerState::nobody;
        uint8_t target = PeerState::nobody; /* whom one of the police should go after */
        int8_t seat = 0;
        uint16_t vehicle = 0;
        bool isCowering = false;
        bool isLooked = false;  /* the look of a vehicle was read */
        bool isSent = false;    /* one of the police who only minds a guest now */
        uint32_t chasesAt = 0;  /* the frame in which the police were told to go after a guest, or 0 */
        bool isLeftOut = false; /* in a vehicle that the others do not have */
        bool isWanted = false; /* in the last count */
        uint8_t toldNew = 0;   /* in how many parts it came first, as somebody new */
        bool isVictim = false; /* of a guest */
        uint32_t upsetAt = 0;  /* the frame in which they were told to do something about a guest, or 0 */
        uint16_t taken[ol::mostPlayers] = {}; /* the harm that each guest told last */
    };

    struct Candidate {
        uintptr_t object = 0;
        float score = 0.0F; /* the lowest ones are the best */
    };

    void choose(ol::EntityKind kind, ol::List<Shared> places, ol::List<Candidate> best);
    void takeNextId();
    void take(uintptr_t object, ol::EntityKind kind, ol::List<Shared> places);
    void examine(Shared &shared);
    /* Which of those with stars the police go after: a player, or nobody. */
    [[nodiscard]] uint8_t targetOf(const Shared &shared, const ol::Person &person) const;
    void chase(Shared &shared, const ol::Person &person);
    static void callBack(Shared &shared);
    void leaveInnocent(const Shared &shared, const ol::Person &person) const;
    void tellPolice();
    void lookAtVehicle();
    void upset(const Shared &victim, const ol::Person &guest);
    [[nodiscard]] bool isSeen(const Shared &victim) const;
    [[nodiscard]] float scoreOf(ol::EntityKind kind, uintptr_t object, const ol::Vec3 &center) const;
    [[nodiscard]] bool isShared(ol::EntityKind kind, uintptr_t object) const;
    [[nodiscard]] bool isTold(const Shared &shared) const;
    void writeMove(StreetMove &move, const Shared &shared, const ol::Vec3 &origin) const;
    [[nodiscard]] int32_t count() const;
    void writeNew(const ol::Vec3 &origin);

    static constexpr int32_t most = mostPeople + mostVehicles;

    const Robbery *robbery_ = nullptr;
    Shared shared_[most]; /* the vehicles first, as people are in them */
    ol::Person players_[ol::mostPlayers];
    ol::Vehicle theirs_[ol::mostPlayers];
    int32_t stars_[ol::mostPlayers] = {};
    uint16_t lastId_ = 0;
    int32_t examined_ = 0;
    int32_t nextMove_ = 0;
    int32_t nextLook_ = 0;
    float untilCount_ = 0.0F; /* seconds */
    bool isPeoplesTurn_ = false;
    float untilPart_ = 0.0F;
    int32_t crimes_ = 0;
    int32_t told_ = 0; /* how many the log said last */
    int32_t toldPolice_ = 0;   /* the same for the police who go after guests */
    float untilPolice_ = 0.0F; /* seconds */
    Street part_ = {};
};
