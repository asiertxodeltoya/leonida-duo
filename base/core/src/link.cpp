#include "core/link.hpp"

#include "core/host.hpp"
#include "core/link_box.hpp"
#include "core/shared.hpp"
#include "ol/game.hpp"
#include "ol/text.hpp"
#include "ol_version.hpp"

namespace ol {

namespace {

static_assert(LinkBox::mostPlayers == mostPlayers);

constexpr float longAgo = 3600.0F; /* seconds */

/* What came from one of the others. */
struct Peer {
    LinkParcel received = {}; /* the newest one that is whole */
    uint32_t seen = 0;        /* its number, also when it was of somebody who had this place before */
    float silence = longAgo;

    void forget() {
        received.number = 0;
        silence = longAgo;
    }
};

LinkRole role;
Peer peers[mostPlayers];
char code[LinkBox::codeSize];

LinkBox &box() {
    return host()->shared->link;
}

/* What the loader says is about the wish from before until it has seen the new one. */
bool isAnswered() {
    return __atomic_load_n(&box().answered, __ATOMIC_ACQUIRE) == box().wishNumber;
}

void forgetMessages() {
    for (Peer &peer : peers) {
        peer.forget();
    }
    box().out.number = 0;
}

} // namespace

void resetLink() {
    role = LinkRole::Off;
    code[0] = '\0';
    for (Peer &peer : peers) {
        peer.forget();
    }
}

void openLink(const LinkWish &wish) {
    role = wish.role;
    forgetMessages();
    LinkBox::Wish &to = box().wish;
    to.role = static_cast<uint32_t>(wish.role);
    copyText(to.address, wish.address);
    copyText(to.code, wish.code);
    copyText(to.game, gameVersion());
    copyText(to.menu, version::menu);
    code[0] = '\0'; /* only now, as the wish may have it */
    __atomic_store_n(&box().wishNumber, box().wishNumber + 1, __ATOMIC_RELEASE);
}

void closeLink() {
    if (role != LinkRole::Off) {
        openLink({});
    }
}

LinkStatus linkStatus() {
    if (role == LinkRole::Off) {
        return LinkStatus::Off;
    }
    return isAnswered() ? static_cast<LinkStatus>(box().status) : LinkStatus::Starting;
}

const char *linkCode() {
    return code;
}

int32_t ownPlayer() {
    return linkStatus() == LinkStatus::Connected ? static_cast<int32_t>(box().own) : 0;
}

bool isPlayerHere(int32_t player) {
    return player >= 0 && player < mostPlayers && linkStatus() == LinkStatus::Connected && player != ownPlayer() &&
           ((box().players >> static_cast<uint32_t>(player)) & 1U) != 0;
}

int32_t linkPing(int32_t player) {
    return isPlayerHere(player) ? static_cast<int32_t>(box().pings[player]) : 0;
}

float playerSilence(int32_t player) {
    return isPlayerHere(player) ? peers[player].silence : longAgo;
}

bool sendToPlayers(const void *message, size_t size) {
    if (size > LinkParcel::mostBytes) {
        return false;
    }
    LinkParcel &out = box().out;
    out.number = out.number == UINT32_MAX ? 1 : out.number + 1;
    out.size = static_cast<uint32_t>(size);
    __builtin_memcpy(out.bytes, message, size);
    __atomic_store_n(&out.seal, out.rightSeal(), __ATOMIC_RELEASE);
    return true;
}

uint32_t readFromPlayer(int32_t player, void *message, size_t size) {
    if (!isPlayerHere(player)) {
        return 0;
    }
    const LinkParcel &received = peers[player].received;
    if (received.number == 0 || received.size != size) {
        return 0;
    }
    __builtin_memcpy(message, received.bytes, size);
    return received.number;
}

void updateLink(float seconds) {
    if (role == LinkRole::Off) {
        return;
    }
    if (isAnswered()) {
        copyText(code, box().code);
    }
    for (int32_t player = 0; player < mostPlayers; player++) {
        Peer &peer = peers[player];
        if (!isPlayerHere(player)) {
            peer.forget();
            peer.seen = box().in[player].number;
            continue;
        }
        peer.silence = peer.silence < longAgo ? peer.silence + seconds : peer.silence;
        if (box().in[player].number == peer.seen) {
            continue;
        }
        static LinkParcel copy; /* too much for the stack of a script */
        copy = box().in[player];
        if (copy.isWhole()) { /* or else the loader is writing it, and the next frame will do */
            peer.received = copy;
            peer.seen = copy.number;
            peer.silence = 0.0F;
        }
    }
}

} // namespace ol
