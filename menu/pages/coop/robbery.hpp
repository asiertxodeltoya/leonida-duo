#pragma once

#include "common/tasks.hpp"
#include "coop/peer.hpp"
#include "ol/nearby.hpp"

class Crowd;

/* Robbing a place together. A robbery is between the game and the one behind the counter. Friends who are in there
 * together have the people of one console, see SharedRoom, and the others tell it whom they threaten. Before that, each
 * console has people of its own: it tells whom its player frightens, and the others frighten their own person in the
 * same place. The money is split as always. */
class Robbery {
  public:
    /* Before the state is sent. The rest of it has to be there already. */
    void tell(PeerState &state);

    /* What another player said last. */
    void hear(int32_t player, const PeerState &state);

    /* Call both in every frame. During a mission of the host, the people in buildings are theirs. */
    void setMission(bool on) { isMission_ = on; }

    /* Those in the building are copies of the people of a friend, or nullptr when they are the own ones. Then the
     * friend is told whom the player threatens, and the rest comes with the copies. */
    void setCopies(const Crowd *copies) { copies_ = copies; }
    void update();

    /* Whether the player here aims at them, or did a moment ago. */
    [[nodiscard]] bool isThreatened(const ol::Person &person) const;

    /* Lets go of all whom it frightened. */
    void leave();

    /* Without touching anybody, for when the game has removed everything. */
    void forget() { *this = {}; }

    static constexpr auto needs =
        ol::listOf<menu::natives::interiorAt, menu::natives::pedCower, taskNeeds,
                   ol::natives::pedStopTasks, ol::nearbyNeeds, ol::values::entityCell, ol::values::entityPlace,
                   ol::values::entityOrigin, ol::values::entityPresence, ol::Person::healthNeeds, ol::natives::cameraPosition,
                   ol::addresses::cameraForward>;

  private:
    /* Somebody here whom the player frightens. */
    struct Victim {
        ol::Person person;
        ol::Vec3 place;
        Scare::Kind kind = Scare::Nobody;
        uint8_t id = 0;
        float silence = 0.0F; /* seconds since they were last seen like that */
    };

    /* Somebody whom another player frightens, and who it is here. */
    struct Echo {
        ol::Person person;
        ol::Vec3 place;
        Scare::Kind kind = Scare::Nobody;
        uint8_t id = 0; /* 0 for none */
        int32_t player = 0;
        float silence = 0.0F;
        float untilSearch = 0.0F;
        bool hasFound = false; /* nobody else takes their place */
        bool hasLogged = false;
        bool isCowering = false;
        bool isLeft = false; /* to the player here, who robs them too */
    };

    void look(const PeerState &state);
    void remember(const ol::Person &person, Scare::Kind kind);
    void watch(const ol::Person &person);
    void search(Echo &echo);
    void act(Echo &echo) const;
    void letGo(Echo &echo) const;
    [[nodiscard]] bool isHeldByAnother(const Echo &echo) const;
    [[nodiscard]] bool isEcho(const ol::Person &person) const;

    static constexpr int32_t most = 8;

    Victim victims_[most];
    Echo echoes_[most * 2];
    uint8_t lastId_ = 0;
    int32_t told_ = 0; /* whom of them the last messages spoke of */
    float untilNext_ = 0.0F;
    float untilLook_ = 0.0F;
    float untilWatch_ = 0.0F;
    uint32_t doing_ = 0; /* what the threatened one did last, as one number */
    int32_t lines_ = 0;  /* about that, in the log */
    const Crowd *copies_ = nullptr;
    bool isMission_ = false;
};
