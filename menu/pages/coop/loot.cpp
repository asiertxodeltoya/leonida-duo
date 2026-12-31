#include "coop/loot.hpp"

using namespace ol;

Loot::Money Loot::moneyOf(const Player &player) {
    return {.cash = player.money(Account::Cash), .bank = player.money(Account::Bank)};
}

/* Both together, or taking it to the bank would count as well. In the game, the same money can be in both numbers: then
 * a change is there twice, and only one of them counts. */
int64_t Loot::changeSince(const Money &before, const Money &now) {
    const int64_t cash = now.cash - before.cash;
    const int64_t bank = now.bank - before.bank;
    isBankAll_ = isBankAll_ || (cash != 0 && cash == bank);
    return isBankAll_ ? bank : cash + bank;
}

/* While the game moves money, there may be too much or too little of it for some frames. So only the difference between
 * two moments of rest counts. */
void Loot::count(List<const bool> isNear) {
    constexpr float settles = 1.5F;    /* seconds: a till is emptied bit by bit, too */
    constexpr float neverComes = 8.0F; /* what the game was told to add */
    const Player player = Player::current();
    const void *const owner = player ? player.inventory().data() : nullptr;
    if (!owner || Player::isTeleporting()) {
        owner_ = nullptr;
        return;
    }
    const Money now = moneyOf(player);
    if (owner != owner_) {
        owner_ = owner;
        settled_ = last_ = now;
        quiet_ = 0.0F;
        adding_ = 0;
        return;
    }
    quiet_ = now == last_ ? quiet_ + frameSeconds() : 0.0F;
    last_ = now;
    if (quiet_ < settles || (now == settled_ && (adding_ == 0 || quiet_ < neverComes))) {
        return;
    }
    const int64_t more = changeSince(settled_, now);
    char line[128];
    log(TextWriter(line)
            .append("[loot] changed by ", more, ", from friends ", adding_)
            .append(", cash ", now.cash - settled_.cash, ", bank ", now.bank - settled_.bank)
            .text());
    /* What comes together with a part of theirs is never split, or it might go to and fro. */
    const int64_t earned = adding_ == 0 ? more : 0;
    settled_ = now;
    adding_ = 0;
    if (earned > 0) {
        split(earned, isNear);
    }
}

void Loot::split(int64_t earned, List<const bool> isNear) {
    int32_t others = 0;
    for (const bool each : isNear) {
        others += each ? 1 : 0;
    }
    const int64_t share = earned / (others + 1);
    const Player player = Player::current();
    const int64_t whole = share * others;
    if (others == 0 || share < 1) {
        return;
    }
    const Account account = player.money(Account::Cash) >= whole ? Account::Cash : Account::Bank;
    if (!player.takeMoney(whole, account)) {
        log("[loot] the game did not give it away");
        return;
    }
    settled_ = last_ = moneyOf(player);
    for (int32_t i = 0; i < isNear.size(); i++) {
        given_[i] += isNear[i] ? static_cast<uint32_t>(share) : 0;
    }
    showHelp({"{1} dollars for each of you.", share});
    char line[64];
    log(TextWriter(line).append("[loot] split, for each: ", share).text());
}

void Loot::hear(int32_t player, uint32_t given) {
    constexpr uint32_t most = 100'000'000; /* more is a count that started again */
    const uint32_t more = given - heard_[player];
    if (isHeard_[player] && more > 0 && more <= most) {
        received_ += more;
        showHelp({"Your part: {1} dollars.", static_cast<int64_t>(more)});
        char line[64];
        log(TextWriter(line).append("[loot] got ", static_cast<int64_t>(more)).text());
    }
    heard_[player] = given;
    isHeard_[player] = true;
}

/* One part after the other, and only at rest. */
void Loot::receive() {
    const Player player = Player::current();
    if (received_ <= 0 || !owner_ || adding_ != 0 || last_ != settled_) {
        return;
    }
    const int64_t room = player.mostToAdd();
    const int64_t now = received_ < room ? received_ : room;
    if (quiet_ >= 1.0F && now > 0) {
        quiet_ = 0.0F; /* also before the next try */
        if (player.addMoney(now)) {
            received_ -= now;
            adding_ = now;
        }
    }
}

void Loot::update(List<const bool> isNear) {
    count(isNear);
    receive();
}
