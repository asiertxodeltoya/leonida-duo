#include "coop/passenger.hpp"

#include "coop/companion.hpp"

using namespace ol;

namespace {

constexpr float reach = 6.0F; /* metres to the middle of the vehicle */

/* On that side, the game would send them through the door of the driver and throw the friend out on the way. */
bool isAtTheDriver(const Vehicle &vehicle) {
    return (Player::current().position() - vehicle.position()).dot(vehicle.right()) < 0.0F;
}

} // namespace

int32_t freeSeat(const Vehicle &vehicle) {
    const int32_t end = vehicle.insideSeatCount() + seats::driver; /* the driver's counts too */
    for (int32_t seat = seats::passenger; seat < end; seat++) {
        if (vehicle.isSeatFree(seat)) {
            return seat;
        }
    }
    return seats::driver;
}

/* They walk to the door. When that takes too long, such as when the friend already drives off, they sit there at
 * once. */
void Passenger::getIn() {
    constexpr float longEnough = 5.0F; /* seconds */
    constexpr float tooFar = 15.0F;    /* metres */
    constexpr float settles = 0.6F;    /* seconds */
    constexpr int32_t moved = 70;      /* of 128 */
    const Player player = Player::current();
    const Stick stick = padInput().leftStick;
    const bool isMoving = stick.x > moved || stick.x < -moved || stick.y > moved || stick.y < -moved;
    since_ += frameSeconds();
    if (!vehicle_ || player.distanceTo(vehicle_) > tooFar || (isMoving && since_ > settles)) {
        vehicle_ = {}; /* they think better of it */
        return;
    }
    if (since_ < longEnough) {
        return;
    }
    if (vehicle_.isSeatFree(seat_)) {
        player.enter(vehicle_, seat_);
        player.setStaysInSeat(true);
    }
    vehicle_ = {};
}

/* With D-pad Left, the game lets a passenger take the wheel and throws the driver out. So it does not see that button
 * while a friend drives. Should they get there in another way, they go back to a seat beside or behind. */
void Passenger::stay(List<const Lift> lifts) {
    constexpr float each = 0.5F; /* seconds */
    const Player player = Player::current();
    const Vehicle vehicle = player.vehicle();
    untilSeat_ -= frameSeconds();
    for (const Lift &lift : lifts) {
        if (!lift.vehicle || lift.vehicle != vehicle) {
            continue;
        }
        ridden_ = vehicle;
        hideButtons(buttons::padLeft);
        if (untilSeat_ > 0.0F) {
            return;
        }
        untilSeat_ = each;
        player.setStaysInSeat(true);
        const int32_t seat = freeSeat(vehicle);
        if (menu::natives::pedSeat.call<int32_t>(player) == seats::driver && seat != seats::driver) {
            log("[cars] a friend drives, so back to the other seat");
            player.enter(vehicle, seat);
            untilSeat_ = 4.0F * each;
        }
        return;
    }
}

/* The game does that when the vehicle jerks, as it follows the one on another console, or hits something that is only
 * here. Then it may stand for a moment. */
bool Passenger::isThrownOut(List<const Lift> lifts) const {
    constexpr float getsOut = 4.0F; /* seconds from the button until they are out */
    constexpr float tries = 1.0F;   /* seconds */
    constexpr float stands = 1.5F;  /* seconds: from one that stands, the police may have taken them */
    constexpr float tooFar = 25.0F; /* metres */
    if (!ridden_ || riddenSeat_ == seats::driver || sinceButton_ < getsOut || sinceOut_ > tries ||
        sinceMoving_ > stands || Player::current().distanceTo(ridden_) > tooFar || isInCutscene()) {
        return false;
    }
    for (const Lift &lift : lifts) {
        if (lift.vehicle == ridden_) {
            return ridden_.isSeatFree(riddenSeat_);
        }
    }
    return false;
}

void Passenger::update(List<const Lift> lifts) {
    constexpr int32_t noLimit = -1;
    constexpr float run = 2.0F;
    constexpr float stands = 1.0F; /* metres per second */
    const Player player = Player::current();
    if (!player || !player.isAlive() || Player::isTeleporting()) {
        vehicle_ = {};
        ridden_ = {};
        return;
    }
    if (const Vehicle inside = player.vehicle(); inside || ridden_) {
        constexpr float moves = 5.0F; /* metres per second */
        sinceMoving_ = (inside ? inside : ridden_).speed() < moves ? sinceMoving_ + frameSeconds() : 0.0F;
    }
    if (const Vehicle riding = player.vehicle(); riding) {
        vehicle_ = {};
        wasInside_ = true;
        sinceOut_ = 0.0F;
        sinceButton_ = padInput().isPressed(buttons::triangle) ? 0.0F : sinceButton_ + frameSeconds();
        riddenSeat_ = menu::natives::pedSeat.call<int32_t>(player);
        ridden_ = {};
        stay(lifts);
        return;
    }
    if (isThrownOut(lifts)) {
        if (sinceOut_ == 0.0F) {
            log("[cars] thrown out of the vehicle of a friend, so back in");
        }
        sinceOut_ += frameSeconds();
        player.enter(ridden_, riddenSeat_);
        return;
    }
    sinceButton_ = 1000.0F;
    ridden_ = {};
    if (wasInside_) {
        wasInside_ = false;
        untilSeat_ = 0.0F;
        player.setStaysInSeat(false);
    }
    const Lift *nearest = nullptr;
    for (const Lift &lift : lifts) {
        if (lift.vehicle && player.distanceTo(lift.vehicle) < reach &&
            (!nearest || player.distanceTo(lift.vehicle) < player.distanceTo(nearest->vehicle))) {
            nearest = &lift;
        }
    }
    if (vehicle_ || nearest) {
        hideButtons(buttons::triangle);
    }
    if (vehicle_) {
        getIn();
        return;
    }
    if (!nearest) {
        told_ = {};
        return;
    }
    const int32_t seat = freeSeat(nearest->vehicle);
    if (told_ != nearest->vehicle && seat != seats::driver) {
        told_ = nearest->vehicle;
        showHelp({"Triangle: ride with {1}.", Name{nearest->name}});
    }
    if (!padInput().isPressed(buttons::triangle) || isMenuOpen()) {
        return;
    }
    if (seat == seats::driver) {
        showHelp("There is no free seat.");
        return;
    }
    if (isAtTheDriver(nearest->vehicle) || nearest->vehicle.speed() > stands) {
        player.enter(nearest->vehicle, seat);
        log("[cars] sits down with a friend at once");
        return;
    }
    vehicle_ = nearest->vehicle;
    seat_ = seat;
    since_ = 0.0F;
    player.setStaysInSeat(true); /* or they would move over to the wheel when it is free */
    menu::natives::pedEnterVehicle.call(player, vehicle_, noLimit, seat_, run, 1);
    log("[cars] gets in with a friend");
}
