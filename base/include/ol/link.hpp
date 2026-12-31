#pragma once

#include "ol/types.hpp"

/*
 * A direct connection between up to four consoles with the same menu, over the local network or the internet. One is the
 * host, and the others are guests who know the host's address and code.
 *
 *     openLink({.role = LinkRole::Host});
 *
 *     // in every frame
 *     sendToPlayers(Position{...});
 *     for (int32_t player = 0; player < mostPlayers; player++) {
 *         Position theirs;
 *         if (readFromPlayer(player, theirs) != 0) {
 *             ...
 *         }
 *     }
 *
 * Only the newest message counts: some get lost on the way, and those that are overtaken are left out. So put the whole
 * state of something into it, and not what changed.
 */

namespace ol {

enum class LinkRole : uint8_t { Off, Host, Guest };

/* With the host. */
inline constexpr int32_t mostPlayers = 4;

enum class LinkStatus : uint8_t {
    Off,
    Starting,   /* the loader has not answered yet */
    Waiting,    /* the host waits for the first guest */
    Connecting, /* the guest calls the host */
    Connected,
    NoPort,     /* another program has the host's port, or the console has no network */
    BadAddress, /* not such as 192.168.1.20 or 203.0.113.5:8116 */
    BadCode,    /* too short, or with something in it that no code has */
    OtherGame,  /* the two have different versions of the game */
    OtherMenu,  /* or of this menu */
    Full,       /* the host has no more room; the guest goes on trying */
};

inline constexpr uint16_t linkPort = 8116; /* UDP */

struct LinkWish {
    LinkRole role = LinkRole::Off;
    const char *address = ""; /* of the host, for a guest */
    const char *code = "";    /* for a host, an empty one makes a new one */
};

/* Ends the connection from before. */
void openLink(const LinkWish &wish);
void closeLink();

LinkStatus linkStatus();

/* What a guest has to type, or an empty text while the host has none yet. */
const char *linkCode();

/* Which player this console is, from 0 for the host. It may be another one after each connection. */
int32_t ownPlayer();

/* Whether another player is connected. A guest knows this about the other guests too. */
bool isPlayerHere(int32_t player);

/* Milliseconds there and back, or 0 while it is not known. A guest only knows it for the host. */
int32_t linkPing(int32_t player);

/* Seconds since the last message of a player arrived. */
float playerSilence(int32_t player);

/* To all others. Returns false when it is too long. */
bool sendToPlayers(const void *message, size_t size);

/* The number of the player's newest message, which is another one each time, or 0 for none of this size. */
uint32_t readFromPlayer(int32_t player, void *message, size_t size);

/* All consoles run the same menu, so a plain struct without pointers will do. */
template <typename T> bool sendToPlayers(const T &message) {
    static_assert(__is_trivially_copyable(T));
    return sendToPlayers(&message, sizeof message);
}

template <typename T> uint32_t readFromPlayer(int32_t player, T &message) {
    static_assert(__is_trivially_copyable(T));
    return readFromPlayer(player, &message, sizeof message);
}

} // namespace ol
