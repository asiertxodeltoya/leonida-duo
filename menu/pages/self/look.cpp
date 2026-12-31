#include "self/self.hpp"

#include "common/crouch.hpp"
#include "self/body_sliders.hpp"

using namespace ol;

namespace {

bool flashing;
bool thin;
bool silent;
bool crouching;
bool walksLikeOther;

void setThin(const Player &player, bool on) {
    constexpr float thickness = 0.05F;
    menu::natives::pedThickness.call(player, on ? thickness : 0.0F, on);
}

/* The game switches this off again all the time. */
void keepThin(const Player &player) {
    static bool applied;
    if (thin || applied) {
        setThin(player, thin);
        applied = thin;
    }
}

void flash(const Player &player) {
    constexpr uint32_t flashFrames = 8;
    static bool isHidden;
    if (flashing ? frameNumber() % flashFrames == 0 : isHidden) {
        isHidden = !isHidden;
        player.setVisible(!isHidden);
    }
}

/* The player stands up by themselves now and then. */
void keepCrouched(const Player &player) {
    static Person crouched;
    if (crouched.handle() && (!crouching || crouched != player)) {
        if (crouched) {
            setCrouched(crouched, false);
        }
        crouched = {};
    }
    if (crouching && player.isAlive() && !player.isAnimal() && !player.vehicle() && setCrouched(player, true)) {
        crouched = player;
    }
}

/* The walk that the model of the other character comes with. The game forgets it now and then. */
void keepOtherWalk(const Player &player) {
    constexpr uint32_t repeatFrames = 120;
    constexpr uint32_t ownWalk = 0;
    constexpr uint32_t walks[characterCount] = {0x1f1bec15, 0x080b4e9b};
    static Person walker;
    const int32_t character = walksLikeOther ? playerCharacter() : noCharacter;
    if (walker.handle() && (character == noCharacter || walker != player)) {
        if (walker) {
            menu::natives::pedWalkStyle.call(walker, ownWalk);
        }
        walker = {};
    }
    if (character != noCharacter && player.isAlive() && (!walker.handle() || frameNumber() % repeatFrames == 0)) {
        menu::natives::pedWalkStyle.call(player, walks[characterCount - 1 - character]);
        walker = player;
    }
}

EntitySwitch silence(silent, [](const Entity &player, bool on) { menu::natives::pedMutePain.call(player, on); });

void frame() {
    const Player player = Player::current();
    keepThin(player);
    silence.update(player);
    flash(player);
    keepCrouched(player);
    keepOtherWalk(player);
}

constexpr Setting settings[] = {
    {"thin_body", thin, false},
    {"mute_pain", silent, false},
    {"walk_like_other", walksLikeOther, false},
};

constexpr Item painSoundItems[] = {
    Toggle("Mute pain sounds", silent)
        .needs(needs<menu::natives::pedMutePain>)
        .about("You make no sound when you get hurt"),
};

constexpr Item walkStyleItems[] = {
    Toggle("Stay crouched", crouching).needs(needs<crouchNeeds>).about("You keep crouching until you switch this off"),
    Toggle("Walk like the other character", walksLikeOther)
        .needs(needs<menu::natives::pedWalkStyle>)
        .about("Your character walks the way the other main character does"),
};

constexpr Item thinBodyItems[] = {
    Toggle("Thin body", thin)
        .needs(needs<menu::natives::pedThickness>)
        .about("You look the same but fit through narrow gaps"),
};

constexpr Item flashInvisibleItems[] = {
    Toggle("Appear and disappear", flashing)
        .foundBy("flash invisibility")
        .needs(needs<natives::entityVisible>)
        .about("You flicker several times a second"),
};

} // namespace

const Feature lookFeature = {.settings = settings, .frame = frame};

const Rows painSoundRows = painSoundItems;
const Rows walkStyleRows = walkStyleItems;
const Rows thinBodyRows = thinBodyItems;
const Rows flashInvisibleRows = flashInvisibleItems;
