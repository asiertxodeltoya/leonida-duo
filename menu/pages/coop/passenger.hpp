#pragma once

#include "ol/ol.hpp"

/* Gets the player into the vehicle of a friend who sits at the wheel. The game would pull the friend out instead, so
 * it does not see the button while one is that near. */
class Passenger {
  public:
    struct Lift {
        ol::Vehicle vehicle; /* with a friend at the wheel, or an empty one */
        const char *name = "";
    };

    /* Call it in every frame. */
    void update(ol::List<const Lift> lifts);

    void forget() { *this = {}; }

    static constexpr auto needs = ol::listOf<menu::natives::pedEnterVehicle, menu::natives::pedSeat, ol::natives::pedVehicle,
                                             ol::Vehicle::seatNeeds, ol::Person::enterNeeds>;

  private:
    void getIn();
    void stay(ol::List<const Lift> lifts);

    ol::Vehicle vehicle_; /* the one they are on their way into */
    int32_t seat_ = 0;
    float since_ = 0.0F; /* seconds */
    ol::Vehicle told_;   /* the one that the help was about */
    bool wasInside_ = false;
    float untilSeat_ = 0.0F; /* seconds until their seat is looked at again */
};

/* The first free seat that is not the driver's, from the one beside them on, or the driver's for none. */
int32_t freeSeat(const ol::Vehicle &vehicle);
