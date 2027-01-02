#pragma once

#include "ol/ol.hpp"

/* Gives somebody the weapon that the one on the other console has in their hands. */
class Arms {
  public:
    /* Call it in every frame. `weapon` is its hash, or 0 for none. */
    void hold(const ol::Person &person, uint32_t weapon);

    /* Whether it really is in their hands. */
    [[nodiscard]] bool has(uint32_t weapon) const { return weapon == wanted_ && has_; }

    /* Whether they have it in their hands by now, or do not seem to get it any more. */
    [[nodiscard]] bool isDone(uint32_t weapon) const;

  private:
    void show(const ol::Person &person, bool on);

    uint32_t wanted_ = 0;
    uint32_t given_ = 0;
    float since_ = 0.0F; /* seconds, since this one is wanted */
    float wait_ = 0.0F;  /* seconds until it is looked at again */
    bool has_ = false;
    bool isHidden_ = false;
};

/* What somebody has in their hands, or 0. */
uint32_t weaponOf(const ol::Person &person);
