#pragma once

#include "coop/glide.hpp"
#include "coop/street.hpp"

/* The vehicles of the guests: the one of this player for the others, and theirs as they are here. Those of the host are
 * among the others on the streets. */
class Garage {
  public:
    /* What another player said about theirs, and where that player is. */
    void hear(int32_t player, const OwnVehicle &theirs, const ol::Vec3 &place);

    /* The same without the parts, which stay as they were said before. */
    void hearPlace(int32_t player, const OwnVehiclePlace &theirs, const ol::Vec3 &place);

    /* Call it in every frame. `isGuest` is whether this player's vehicle has to be told, and `isOfStreet` whether the
     * one they drive is among those of the host. */
    void update(bool isGuest, bool isOfStreet);

    /* Another player drives away with a vehicle that was here before. From now on, it is where they say, with whoever
     * sits in it. Returns false until they have told about it, or when it is not true. */
    bool adopt(int32_t player, const ol::Vehicle &vehicle);

    /* The own one is somebody else's now, and stays here or not. */
    void giveOwn() { own_ = {}; }
    void removeOwn(); /* may take another try, while the player is still in it */

    void write(OwnVehicle &own) const;

    /* Another one for each vehicle that this player drives. */
    [[nodiscard]] uint16_t ownNumber() const { return number_; }

    /* The id of one that this player drives away with, or 0. */
    [[nodiscard]] uint16_t taken() const { return taken_; }

    /* One of any player, also of this one, or an empty one. */
    [[nodiscard]] ol::Vehicle vehicle(uint16_t id) const;
    [[nodiscard]] uint16_t idOf(const ol::Vehicle &vehicle) const;

    /* Takes a player's one out of the world, and all of them. */
    void leave(int32_t player);
    void leave();

    /* Without touching anything, for when the game has removed everything. */
    void forget();

    static constexpr auto needs =
        ol::listOf<glideNeeds, menu::natives::pedSeat, ol::vehicleNeeds, ol::Entity::keepNeeds,
                   ol::Entity::removeNeeds, ol::Entity::invincibleNeeds, ol::Vehicle::seatNeeds,
                   ol::Vehicle::engineNeeds, ol::natives::pedVehicle>;

  private:
    struct Place {
        OwnVehicle told = {};
        ol::Vec3 place;
        ol::Vec3 way;
        float silence = 0.0F; /* seconds */
        float age = 0.0F;     /* seconds since they first said this place */
        bool isNews = false;  /* they have said it since the last frame in which the vehicle was here */
        Track track;
        ol::Vehicle vehicle;
        uint16_t made = 0;    /* the number of the one that is here */
        uint16_t refused = 0; /* the number of one that did not load, or that is this player's now */
    };

    void place(int32_t player, const ol::Vec3 &center);
    void chooseOwn(bool isOfStreet);
    void show(int32_t player);
    void make(int32_t player);
    void drive(int32_t player);
    static void appeared(const ol::Vehicle &vehicle, ol::VehicleResult result);

    Place places_[ol::mostPlayers];
    KeptRide kept_[ol::mostPlayers]; /* also while they are not connected */
    ol::Vehicle own_;
    uint16_t number_ = 0; /* another one for each own vehicle */
    uint16_t taken_ = 0;
};
