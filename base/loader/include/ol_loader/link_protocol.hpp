#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/*
 * The packets between two consoles. base/docs/LINK.md tells about them.
 *
 * Each one is signed with a key that is made from the host's code, so what others send to the open port is dropped
 * without an answer. The signature is SipHash-2-4. Nothing is encrypted: where somebody stands in a game is no secret.
 */
namespace ol::loader::link {

struct Key {
    uint64_t first = 0;
    uint64_t second = 0;

    bool operator==(const Key &) const = default;
};

uint64_t sipHash(const Key &key, std::span<const uint8_t> bytes);

/* --- Codes ----------------------------------------------------------------------------------- */

inline constexpr size_t codeLength = 8;

/* Without letters that look like a digit. */
inline constexpr std::string_view codeLetters = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

std::string makeCode();

/* As people type it: small letters, spaces and hyphens are fine. Nothing when it can be no code. */
std::optional<std::string> readCode(std::string_view typed);

Key keyOf(std::string_view code);

/* For one connection, from a number that each of the two chose. A packet of another connection does not fit. */
Key keyOf(const Key &code, uint64_t guest, uint64_t host);

/* --- Packets --------------------------------------------------------------------------------- */

inline constexpr uint32_t magic = 0x4F55444C; /* "LDUO" */
inline constexpr uint8_t protocol = 1;

enum class Kind : uint8_t {
    Hello = 1, /* the guest calls; the session is the guest's number, and a Greeting follows */
    Welcome,   /* the host answers with its own number */
    Refuse,    /* or with a LinkStatus */
    State,     /* the session is the host's number, and a message of a player follows, or nothing */
    Bye,       /* the same session */
};

enum class Sender : uint8_t { Host, Guest };

struct Header {
    uint32_t magic = link::magic;
    uint8_t protocol = link::protocol;
    Kind kind = Kind::State;
    Sender sender = Sender::Host;
    uint8_t player = 0; /* whose message follows: the host also sends those of the other guests */
    uint64_t session = 0;
    uint32_t number = 0; /* goes up in a session */
    uint32_t sentAt = 0; /* milliseconds on the sender's own clock */
    uint32_t echo = 0;   /* what that of the other one is now, or 0 while it is not known */
    uint16_t size = 0;   /* of what follows */
    uint8_t players = 0; /* from the host: a bit for each one who is there */
    uint8_t receiver = 0; /* from the host: which player the receiver is */
};
static_assert(sizeof(Header) == 32);

struct Greeting {
    std::array<char, 16> game = {};
    std::array<char, 16> menu = {};
    uint64_t console = 0; /* the same for as long as the menu runs, to know a guest who calls again */
};

struct Packet {
    Header header;
    std::span<const uint8_t> content;
};

inline constexpr size_t mostContent = 1024;
inline constexpr size_t longestPacket = sizeof(Header) + mostContent + sizeof(uint64_t);

/* Fills in the size and signs it. */
std::vector<uint8_t> write(const Key &key, Header header, std::span<const uint8_t> content);

/* Without looking at the signature, to find the key for it. Nothing when it is not one of these packets. */
std::optional<Header> peek(std::span<const uint8_t> bytes);

/* Nothing when the signature does not fit. The content is in `bytes`. */
std::optional<Packet> read(const Key &key, std::span<const uint8_t> bytes);

} // namespace ol::loader::link
