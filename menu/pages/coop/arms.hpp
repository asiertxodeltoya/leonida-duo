#pragma once

#include "ol/ol.hpp"

/* Gives somebody the weapon that the one on the other console has in their hands. */
class Arms {
  public:
    /* Call it in every frame. `weapon` is its hash, or 0 for none. */
    void hold(const ol::Person &person, uint32_t weapon);

  private:
    uint32_t given_ = 0;
    float wait_ = 0.0F; /* seconds until it is looked at again */
};

/* What somebody has in their hands, or 0. */
uint32_t weaponOf(const ol::Person &person);
