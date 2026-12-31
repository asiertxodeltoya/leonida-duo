#include "coop/chase.hpp"

using namespace ol;

void Chase::update(List<const int32_t> stars, bool followsHost) {
    constexpr float untilTold = 3.0F; /* seconds, in which the host hears of it and gets as many */
    const Player player = Player::current();
    if (!player || !player.isAlive() || Player::isTeleporting()) {
        return;
    }
    const int32_t now = player.wantedLevel();
    if (now > own_) {
        wait_ = untilTold;
    }
    if (now == 0 && own_ > 0) {
        crimes_ = 0; /* they got away with it */
        punished_ = 0;
    }
    own_ = now;
    wait_ -= wait_ > 0.0F ? frameSeconds() : 0.0F;
    int32_t wanted = now;
    if (crimes_ > punished_) {
        constexpr int32_t eachStar = 3;
        constexpr int32_t most = 3;
        const int32_t stars = 1 + (crimes_ / eachStar);
        punished_ = crimes_;
        wanted = stars > most ? most : stars;
        wanted = wanted > now ? wanted : now;
    }
    for (int32_t i = 0; i < stars.size() && i < mostPlayers; i++) {
        /* Only when it gets worse, so that everybody can shake them off. */
        if (stars[i] > before_[i] && stars[i] > wanted) {
            wanted = stars[i];
        }
        before_[i] = stars[i] > 0 ? stars[i] : 0;
    }
    if (followsHost && wait_ <= 0.0F && stars[0] >= 0) {
        wanted = stars[0];
    }
    if (wanted == now) {
        return;
    }
    player.setWantedLevel(wanted);
    own_ = wanted;
    wait_ = followsHost ? untilTold : wait_; /* the game needs a moment for it */
    char line[64];
    log(TextWriter(line).append("[police] stars like the others: ", wanted).text());
}
