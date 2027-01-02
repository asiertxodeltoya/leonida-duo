#pragma once

#include "common/fight.hpp"
#include "common/suspect.hpp"
#include "coop/peer.hpp"
#include "misc/mission_list.hpp"

/* On the console that makes the streets: has the game take those who stand for the guests for wanted, too. Otherwise
 * its police only mind the player here, and soon go back to them whatever else they are told. */
class Hunt {
  public:
    /* Call it in every frame. `players` are those who stand for each player here, and `stars` theirs, or 0. */
    void update(ol::List<const ol::Person> players, ol::List<const int32_t> stars);

    /* Nobody is wanted any more. */
    void leave();

    /* Without touching anybody, for when the game has removed everything. */
    void forget() { *this = {}; }

    static constexpr auto needs = ol::listOf<missionNeeds, suspectNeeds, menu::natives::pedGroup,
                                             ol::natives::pedSetGroup, ol::natives::entityHealth>;

  private:
    struct Suspect {
        ol::Person person;
        PersonGroup group = PersonGroup::None; /* before */
        int32_t number = -1;                   /* of the game's case, once it is open */
        int32_t stars = 0;                     /* what the game was told last */
        uint32_t since = 0;
        uint32_t endedAt = 0;   /* the frame in which they had no stars any more, or 0 */
        bool isRefused = false; /* the game did not want to, until they have no stars any more */
    };

    static void start(Suspect &suspect, const ol::Person &person, int32_t player);
    static void follow(Suspect &suspect, int32_t stars, int32_t player);
    static void end(Suspect &suspect);
    static void calm(Suspect &suspect, int32_t player);

    Suspect suspects_[ol::mostPlayers];
};
