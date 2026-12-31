#pragma once

#include "ol/ol.hpp"

/* Whom the friends on the other consoles can look like. */

inline constexpr uint64_t lucia = ol::hashOf("player_story000_00");
inline constexpr uint64_t jason = ol::hashOf("player_story000_01");

/* The two main characters, and whom the story and its missions need. The lists are those of OpenLeonidaMenu, without
 * the few who are young or wear nothing. */
extern const ol::List<const ol::CatalogGroup> castGroups;

/* What somebody is called there, or nullptr for who is on none of the lists. */
const char *castName(uint64_t model);
