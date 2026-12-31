#pragma once

#include "ol/settings.hpp"
#include "ol/text.hpp"
#include "ol/theme.hpp"

namespace ol {

/* The settings behind `config`. */
extern const List<const Setting> baseSettings;

uint32_t openComboButtons();

/* For the whole menu when MenuDefinition::ownPage has the usual ones, or 0. */
uint32_t openAllButtons();

/* Searches on the page while the menu is open. 0 when it is switched off or cannot work. */
uint32_t searchButton();

/* For showHelp, with the icons of the game. */
void writeOpenComboHelp(TextWriter &out);
void writeOpenAllHelp(TextWriter &out);

} // namespace ol
