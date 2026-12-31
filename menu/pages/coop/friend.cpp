#include "coop/friend.hpp"

#include "ol/box.hpp"

using namespace ol;

namespace {

constexpr uint32_t friendColors[] = {0xF5C542, 0x4FC3F7, 0xFF79B0, 0x8BE07A};
static_assert(count(friendColors) == mostPlayers);

constexpr int32_t textSize = 34;

/* Above their head, while they are near enough to be seen. */
bool showAbove(const Vec3 &place, const TextSpan &text) {
    constexpr float overHead = 1.15F; /* metres over the middle of the body */
    constexpr float width = 800.0F;
    constexpr float height = 60.0F;
    float x = 0.0F;
    float y = 0.0F;
    if (!menu::natives::screenPosition.call<bool>(place + Vec3{.z = overHead}, &x, &y)) {
        return false;
    }
    const TextBox box = {
        .x = (x * stageWidth) - (width / 2.0F),
        .y = (y * stageHeight) - height,
        .width = width,
        .height = height,
        .align = Align::Center,
    };
    showOverlayText(box, {&text, 1});
    return true;
}

/* Without the name, as people send their logs around. */
void logPlayer(const char *what, int32_t player) {
    char line[64];
    log(TextWriter(line).append(what, player + 1).text());
}

} // namespace

uint32_t Friend::color() const {
    return friendColors[player_];
}

void Friend::rename(int32_t player) {
    if (state_.name[0] != '\0') {
        TextWriter(name_).append(state_.name);
    } else {
        ShownWriter(name_).write("Player {1}", player + 1);
    }
}

/* In one line for each at the top, or above their head once they can be seen. */
void Friend::showName(int32_t player) const {
    constexpr float near = 60.0F; /* metres */
    constexpr float top = 60.0F;
    constexpr float lineHeight = 50.0F;
    const Person &person = companion_.person();
    const auto distance = static_cast<int32_t>(Player::current().distanceTo(state_.place()));
    const bool isShown = person && !state_.is(PeerState::Riding) && !state_.is(PeerState::Away);
    if (isShown && static_cast<float>(distance) < near) {
        if (!isInCutscene()) {
            showAbove(person.position(), {.text = name_, .size = textSize, .color = color()});
        }
        return;
    }
    char line[96];
    ShownWriter out(line);
    if (state_.is(PeerState::Away)) {
        out.write("{1}: {2} m, in a scene", Name{name_}, distance);
    } else if (state_.is(PeerState::Riding)) {
        out.write("{1}: {2} m, in a vehicle", Name{name_}, distance);
    } else {
        out.write("{1}: {2} m", Name{name_}, distance);
    }
    const TextBox box = {.x = 1320.0F,
                         .y = top + (lineHeight * static_cast<float>(player)),
                         .width = 1200.0F,
                         .height = lineHeight,
                         .align = Align::Center};
    const TextSpan spans[] = {{.text = line, .size = textSize, .color = color()}};
    showOverlayText(box, spans);
}

/* What they said at first is from before, and may be about somebody else who had this number. */
void Friend::readHarm(bool isFirst) {
    constexpr int32_t mostAtOnce = 2 * PeerState::fullHealth; /* more is no hit, but a count that started again */
    const int32_t own = ownPlayer();
    if (own < 0 || own >= mostPlayers) {
        return;
    }
    const uint16_t now = state_.harm[own];
    const int32_t more = static_cast<uint16_t>(now - harm_);
    harm_ = now;
    if (!isFirst && own == harmedPlayer_ && more <= mostAtOnce) {
        harmTaken_ = more;
    }
    harmedPlayer_ = own;
}

void Friend::update(int32_t player, const Person &opponent) {
    harmTaken_ = 0;
    if (!isPlayerHere(player)) {
        if (isKnown_) {
            showHelp({"{1} is gone.", Name{name_}});
            logPlayer("[coop] a friend is gone, player ", player);
        }
        leave();
        return;
    }
    if (!isHere_) {
        isHere_ = true;
        player_ = player;
        rename(player);
    }
    PeerState newest;
    if (readFromPlayer(player, newest) != 0 && newest.makesSense()) {
        const bool isFirst = !isKnown_;
        state_ = newest;
        isKnown_ = true;
        rename(player);
        readHarm(isFirst);
        if (isFirst) {
            showHelp({"{1} is here.", Name{name_}});
            logPlayer("[coop] a friend is here, player ", player);
        }
    }
    if (isKnown_) {
        companion_.mirror(state_, playerSilence(player), opponent);
        showName(player);
    }
}

void Friend::leave() {
    if (!isHere_) {
        return;
    }
    companion_.leave();
    forget();
}
