#pragma once

#include "coop/arms.hpp"
#include "coop/glide.hpp"
#include "coop/mirror.hpp"
#include "coop/shepherd.hpp"

/* The people and vehicles on the streets of another console, in place of the own ones. That console is called the host
 * here, as it mostly is. */
class Crowd {
  public:
    /* Call it in every frame. `news` is what the host said since the last one, or nullptr. `players` are those who
     * stand for each player here, also the one of this console. */
    void update(const Street *news, ol::List<const ol::Person> players);

    /* Whose people are in the buildings. */
    enum class Rooms : uint8_t {
        Own,      /* each console has its own */
        Together, /* the player is in one with whoever makes the streets, see SharedRoom */
        Theirs,   /* those of the other console only, as in a mission of the host */
    };

    void shareRooms(Rooms rooms);

    /* Takes all of them out of the world, and gives the streets back to the game. */
    void leave();

    /* Gives the streets back too, but whoever is on them stays and goes on by themselves, so that a player who takes
     * the wheel does not see them vanish. */
    void release();

    /* Without touching anybody, for when the game has removed everything. */
    void forget();

    /* The host drives away with this one of the player here. It becomes the one on the streets that they are in, instead
     * of another one like it. Call it in every frame until it has an id. */
    void offer(const ol::Vehicle &vehicle) { offered_ = vehicle; }

    /* Its id, or 0. */
    [[nodiscard]] uint16_t idOf(const ol::Vehicle &vehicle) const;

    /* What this player did to them, for the host. */
    void write(PlayerMessage &message) const;

    /* One of the vehicles, or an empty one. */
    [[nodiscard]] ol::Vehicle vehicle(uint16_t id) const;

    /* The same for people. */
    [[nodiscard]] uint16_t idOf(const ol::Person &person) const;
    [[nodiscard]] ol::Person person(uint16_t id) const;

    /* Whether the player drives away with a vehicle, and the host has not understood it yet. */
    [[nodiscard]] bool isTaking() const { return taken_ != 0; }

    /* Whether the streets are those of the host now. */
    [[nodiscard]] bool isShown() const { return isShown_; }

    static constexpr auto needs =
        ol::listOf<Mirror::needs, glideNeeds, menu::natives::pedCower, menu::natives::pedLeaveVehicle,
                   menu::natives::pedIgnoreEvents, menu::natives::pedSeat, menu::natives::entityOnlyHurtByPlayer,
                   menu::natives::peopleDensity, menu::natives::streetPeopleDensity, menu::natives::scenarioDensity,
                   menu::natives::trafficDensity, menu::natives::peopleFill, menu::natives::trafficFill,
                   menu::addresses::personParts, ol::values::entityId, ol::nearbyNeeds, ol::personNeeds, ol::vehicleNeeds,
                   ol::Entity::keepNeeds, ol::Entity::removeNeeds, ol::Entity::invincibleNeeds, ol::Person::enterNeeds,
                   ol::Person::reviveNeeds, ol::Vehicle::seatNeeds, ol::Vehicle::engineNeeds, ol::natives::pedVehicle>;

  private:
    struct Extra {
        StreetLook look = {}; /* the kind is 0 until the host has said it */
        StreetMove move = {}; /* the id is 0 for a free place */
        ol::Vec3 place;
        ol::Vec3 way;
        float silence = 0.0F; /* seconds since the last move */
        float age = 0.0F;     /* seconds since the first time that the host said this place */
        bool isNews = false;  /* the host has said it since the last frame in which the vehicle was here */
        Track track;          /* of a vehicle */
        ol::Entity entity;
        Mirror mirror;
        int32_t health = 0; /* when they were last looked at, or 0 for not yet */
        uint16_t harm = 0;  /* that the player here did, as in StreetHarm */
        Arms arms;
        float untilSeat = 0.0F; /* seconds until they are put into their seat again */
        float fallen = 0.0F;    /* seconds since they died only here */
        bool isDown = false;    /* as they died on the console of the host */
        bool isCowering = false;
        bool isInside = false; /* of a building, where each console may have people of its own */
        bool isTaken = false; /* the player drives away with it */
        bool isOwn = false;   /* somebody of this console who plays them */
        float hereFor = 0.0F; /* seconds */
        bool isShooting = false; /* at a player, by themselves */
        float sinceOrder = 0.0F; /* seconds since they were told to */
        bool isPlain = false;    /* the game did not make the look of this vehicle */
        uint8_t lost = 0;     /* how many times they were gone right after they were made */
        float fading = -1.0F; /* seconds since it began to appear, or below 0 once it is all there */
    };

    void read(const Street &news);
    void takeOffered();
    void takeKept();
    [[nodiscard]] Extra *find(uint16_t id);
    [[nodiscard]] const Extra *find(uint16_t id) const;
    void empty();
    void clearStreet(ol::EntityKind kind);
    void lookForBuilding();
    void settle();
    void findDouble();
    void tellRoom();
    void letGo(Extra &extra);
    void tellInside(bool isInside);
    void remove(Extra &extra);
    [[nodiscard]] bool isDriven(const ol::Vehicle &vehicle) const;
    [[nodiscard]] bool canStay(const Extra &extra) const;
    void setFree(Extra &extra);
    void removeLeft();
    void makeNext();
    void loadAhead();
    void loadAhead(StreetLook::Kind kind, uint16_t asked, uint64_t (&ahead)[4]);
    static bool shoot(Extra &extra, const ol::Person &person, const ol::Person &opponent);
    [[nodiscard]] bool isMissing(const Extra &extra) const;
    static void beginFade(Extra &extra);
    static void fadeIn(Extra &extra);
    static void endFade(Extra &extra);
    static void personAppeared(const ol::Person &person);
    static void vehicleAppeared(const ol::Vehicle &vehicle, ol::VehicleResult result);
    struct Refused {
        uint64_t model = 0;
        int32_t times = 0;
        float wait = 0.0F; /* seconds until it is tried again */
    };

    void refuse(uint64_t model);
    [[nodiscard]] bool isRefused(uint64_t model) const;
    void drive(Extra &extra);
    void act(Extra &extra, ol::List<const ol::Person> players);
    bool sit(Extra &extra, const ol::Person &person);
    static void measureHarm(Extra &extra, const ol::Person &person);
    static bool standsUp(Extra &extra, const ol::Person &person);
    void tellCount();

    KeptRide kept_;

    static constexpr int32_t most = Shepherd::mostPeople + Shepherd::mostVehicles;
    static constexpr int32_t mostRefused = 16;
    static constexpr int32_t mostAhead = 4;

    Extra extras_[most];
    ol::Entity left_[most];              /* those who stayed when the streets became the own ones again */
    Refused refused_[mostRefused];       /* models that did not load */
    int32_t nextRefused_ = 0;
    uint64_t ahead_[mostAhead] = {}; /* models of vehicles that load before their turn, or 0 */
    uint64_t peopleAhead_[mostAhead] = {}; /* the same for people */
    ol::Vec3 center_; /* where the host is */
    Ride ride_ = {};  /* of the host */
    ol::Vehicle offered_;
    uint16_t taken_ = 0;
    int32_t told_ = 0; /* how many the log said last */
    float silence_ = 0.0F; /* seconds since the host said something */
    float sinceShown_ = 0.0F;
    float untilClear_ = 0.0F;
    float untilLook_ = 0.0F;
    float atBuildingFor_ = 0.0F; /* seconds for which the player still counts as at one */
    float insideFor_ = 0.0F;     /* seconds that the player is in one */
    float togetherFor_ = 0.0F;   /* seconds that the player is at the building, or in it, with the other one */
    float untilDouble_ = 0.0F;
    Rooms rooms_ = Rooms::Own;
    bool isSettled_ = false; /* all of the other console are in there, so the own ones can go */
    bool isRoomTold_ = false;
    bool isKnown_ = false;
    bool isShown_ = false;
};
