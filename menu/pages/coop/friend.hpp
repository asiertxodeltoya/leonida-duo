#pragma once

#include "coop/companion.hpp"

/* One of the others who play on their own consoles: what they told last, and the person who stands for them here. */
class Friend {
  public:
    /* Call it in every frame while the link is there. `player` is their number in it, `newest` what they said last, or
     * nullptr, and `company` who and what they have to do with here. */
    void update(int32_t player, const PeerState *newest, const Company &company);

    /* Takes their person out of the world. */
    void leave();

    /* Without touching anybody, for when the game has removed everything. */
    void forget() { *this = {}; }

    [[nodiscard]] bool isHere() const { return isHere_; }

    /* Whether it is known where they are. */
    [[nodiscard]] bool isKnown() const { return isKnown_; }
    [[nodiscard]] const PeerState &state() const { return state_; }

    /* Who stands for them here, if anybody. */
    [[nodiscard]] const ol::Person &person() const { return companion_.person(); }

    /* What the player here did to them in this frame, and what they did to the player since the last one, in the unit
     * of PeerState::harm. */
    [[nodiscard]] int32_t harmDone() const { return isKnown_ ? companion_.harm() : 0; }
    [[nodiscard]] int32_t harmTaken() const { return harmTaken_; }

    /* What they typed, or "Player 2". */
    [[nodiscard]] const char *name() const { return name_; }
    [[nodiscard]] uint32_t color() const;

    static constexpr auto needs = ol::listOf<Companion::needs, menu::natives::screenPosition>;

  private:
    void rename(int32_t player);
    void showName(int32_t player) const;
    void readHarm(bool isFirst);

    Companion companion_;
    PeerState state_ = {};
    char name_[24] = "";
    int32_t player_ = 0;
    int32_t harmedPlayer_ = 0; /* the number that this console had */
    int32_t harmTaken_ = 0;
    uint16_t harm_ = 0; /* what they said last */
    bool isHere_ = false;
    bool isKnown_ = false;
};
