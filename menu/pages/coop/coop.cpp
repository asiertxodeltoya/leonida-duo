#include "coop/coop.hpp"

#include "coop/companion.hpp"

using namespace ol;

namespace {

constexpr const char *wayNames[] = {"Finds a way around", "Straight ahead", nullptr};

bool isOn;
bool isSwapped;
bool isInvincible;
bool comesAlong;
int32_t way;
bool hadPad;

void apply() {
    if (!isOn) {
        endSameConsole();
        return;
    }
    endOnline();
    sharePads(isSwapped ? PadSharing::Swapped : PadSharing::Separate);
}

void tellAboutPad() {
    const bool hasPad = hasSecondPad();
    if (hasPad != hadPad) {
        hadPad = hasPad;
        showHelp(hasPad ? "The second player is here." : "The second controller is gone.");
        log(hasPad ? "[coop] second controller found" : "[coop] second controller gone");
    }
}

void update() {
    if (!isOn) {
        return;
    }
    tellAboutPad();
    companion.update(secondPad(), {
                                      .isInvincible = isInvincible,
                                      .comesAlong = comesAlong,
                                      .way = static_cast<Walker::Way>(way),
                                  });
    if (companion.hasFailed()) {
        endSameConsole();
        showProblem("The other protagonist did not load. Try again somewhere else.");
    }
}

void bringHere() {
    if (!isOn) {
        showProblem("Switch on \"Second player\" first.");
        return;
    }
    companion.bringHere();
}

void writePad(TextWriter &out) {
    if (!isOn) {
        out.write("Off");
    } else if (!hasSecondPad()) {
        out.write("Not found");
    } else {
        const Stick stick = secondPad().leftStick;
        out.append(static_cast<int32_t>(stick.x)).append(", ").append(static_cast<int32_t>(stick.y));
    }
}

void writeCompanion(TextWriter &out) {
    const Person &person = companion.person();
    if (!person) {
        out.append("--");
        return;
    }
    out.append(companion.isOfStory() ? "Story, " : "Made, ");
    out.append(static_cast<int32_t>(person.distanceTo(Player::current()))).append(" m");
}

bool stop() {
    endSameConsole();
    return true;
}

constexpr Setting settings[] = {
    {"coop_invincible", isInvincible, true},
    {"coop_comes_along", comesAlong, true},
    {"coop_way", way, wayNames, 0},
};

constexpr Item items[] = {
    Submenu("Online", onlinePage)
        .icon(icons::screen)
        .about("Up to four consoles. Each plays their own game with their own camera, at home or over the internet"),
    Section("One console, two controllers"),
    Toggle("Second player", isOn)
        .icon(icons::people)
        .onChange(apply)
        .needs(needs<Companion::needs>)
        .about("Somebody else plays the other protagonist, with their own controller and user"),
    Toggle("Swap characters", isSwapped)
        .onChange(apply)
        .about("The second player has the protagonist and this menu, and you have the other one"),
    Action("Bring them here", bringHere)
        .needs(needs<Companion::needs>)
        .about("Beside the player or into the same vehicle, also when they are dead"),
    Section("Options"),
    Toggle("Cannot be hurt", isInvincible),
    Toggle("Comes along", comesAlong).about("Gets to the player when they are far apart, unless the story has them"),
    Choice("Walking", way, wayNames).about("Try the other one when they get stuck or turn slowly"),
    Section("What the menu sees"),
    Info("Second left stick", writePad).about("Sign in a second user on the console and give them a controller"),
    Info("Other protagonist", writeCompanion),
};

} // namespace

void endSameConsole() {
    if (padSharing() != PadSharing::Off) {
        companion.leave();
    }
    isOn = false;
    hadPad = false;
    sharePads(PadSharing::Off);
}

const Feature coopFeature = {
    .settings = settings,
    .init =
        [] {
            isOn = false;
            isSwapped = false;
            hadPad = false;
            companion.forget();
        },
    .frame = update,
    .stop = stop,
};

const Page coopPage = {.title = "Co-op Menu", .items = items};
