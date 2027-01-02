#pragma once

#include "ol/ol.hpp"

/* Somebody other than the player whom the police of the game are after. */

/* Tells the police of a crime that somebody saw them do. */
void reportCrime(const ol::Person &person);

bool isWanted(const ol::Person &person);

/* The crime is forgotten too, or the police might still come later. */
void clearSuspect(const ol::Person &person);

inline constexpr auto suspectNeeds =
    ol::listOf<menu::natives::crimeReport, menu::natives::policeCaseOpen, menu::natives::policeCaseSeen,
               menu::natives::policeActive, ol::Player::wantedNeeds>;
