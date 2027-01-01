#include "check.hpp"

#include "ol_loader/link.hpp"
#include "ol_loader/link_protocol.hpp"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

using namespace ol;
using namespace ol::loader;
using namespace std::chrono_literals;

namespace {

/* One console: the box in the game, and the loader beside it. */
class Console {
  public:
    explicit Console(std::chrono::milliseconds patience = 300ms)
        : link(std::make_unique<Link>(Process(1), reinterpret_cast<uint64_t>(box.get()), 0, patience)) {}

    void wish(LinkRole role, const std::string &address = "", const std::string &code = "",
              const std::string &game = "01.003.001", const std::string &menu = "1.0.0") {
        box->wish = {.role = static_cast<uint32_t>(role), .address = {}, .code = {}, .game = {}, .menu = {}};
        address.copy(box->wish.address, sizeof box->wish.address - 1);
        code.copy(box->wish.code, sizeof box->wish.code - 1);
        game.copy(box->wish.game, sizeof box->wish.game - 1);
        menu.copy(box->wish.menu, sizeof box->wish.menu - 1);
        box->wishNumber++;
        link->poll();
    }

    void say(const std::string &text) const {
        LinkParcel &out = box->out;
        out.number++;
        out.size = static_cast<uint32_t>(text.size());
        std::memcpy(out.bytes, text.data(), text.size());
        out.seal = out.rightSeal();
    }

    [[nodiscard]] std::string heard(int32_t player) const {
        const LinkParcel &in = box->in[player];
        return in.isWhole() ? std::string(reinterpret_cast<const char *>(in.bytes), in.size) : "";
    }

    /* From the only other one. */
    [[nodiscard]] std::string heard() const { return heard(box->own == 0 ? 1 : 0); }

    [[nodiscard]] LinkStatus status() const { return static_cast<LinkStatus>(box->status); }
    [[nodiscard]] std::string code() const { return box->code; }
    [[nodiscard]] std::string address() const { return "127.0.0.1:" + std::to_string(link->port()); }

    std::unique_ptr<LinkBox> box = std::make_unique<LinkBox>();
    std::unique_ptr<Link> link;
};

using Consoles = std::vector<const Console *>;

template <typename Done> bool pollUntil(const Consoles &all, Done done, std::chrono::milliseconds most = 2s) {
    const auto end = std::chrono::steady_clock::now() + most;
    while (!done()) {
        if (std::chrono::steady_clock::now() >= end) {
            return false;
        }
        for (const Console *const each : all) {
            each->link->poll();
        }
        usleep(1000);
    }
    return true;
}

template <typename Done>
bool pollUntil(const Console &a, const Console &b, Done done, std::chrono::milliseconds most = 2s) {
    return pollUntil(Consoles{&a, &b}, done, most);
}

bool connect(Console &host, Console &guest) {
    host.wish(LinkRole::Host);
    guest.wish(LinkRole::Guest, host.address(), host.code());
    return pollUntil(host, guest, [&] {
        return host.status() == LinkStatus::Connected && guest.status() == LinkStatus::Connected;
    });
}

std::vector<uint8_t> countUp(size_t size) {
    std::vector<uint8_t> bytes(size);
    std::iota(bytes.begin(), bytes.end(), uint8_t{0});
    return bytes;
}

} // namespace

TEST(sipHashIsTheRealOne) {
    /* From the paper: the key is 00 01 02 ... 0f. */
    constexpr link::Key key = {.first = 0x0706050403020100ULL, .second = 0x0f0e0d0c0b0a0908ULL};
    CHECK_EQUAL(link::sipHash(key, countUp(0)), 0x726fdb47dd0e0e31ULL);
    CHECK_EQUAL(link::sipHash(key, countUp(15)), 0xa129ca6149be45e5ULL);
}

TEST(aCodeCanBeTypedInSeveralWays) {
    const std::string code = link::makeCode();
    CHECK_EQUAL(code.size(), link::codeLength);
    CHECK(link::readCode(code) == code);
    CHECK(code != link::makeCode());
    CHECK(link::readCode("abcd-2345") == "ABCD2345");
    CHECK(link::readCode(" ab cd 23 45 ") == "ABCD2345");
    CHECK(!link::readCode("ABCD234"));
    CHECK(!link::readCode("ABCD23456"));
    CHECK(!link::readCode("ABCD234O")); /* looks like a zero, so no code has it */
    CHECK(!link::readCode(""));
}

TEST(aPacketFitsOnlyItsKey) {
    const link::Key key = link::keyOf("ABCD2345");
    const std::vector<uint8_t> content = countUp(100);
    std::vector<uint8_t> bytes = link::write(key, {.session = 5, .number = 7}, content);
    const auto packet = link::read(key, bytes);
    CHECK(packet.has_value());
    CHECK_EQUAL(packet->header.session, 5U);
    CHECK_EQUAL(packet->header.number, 7U);
    CHECK(std::ranges::equal(packet->content, content));
    CHECK(!link::read(link::keyOf("ABCD2346"), bytes));
    CHECK(!link::read(link::keyOf(key, 1, 2), bytes));
    for (size_t i = 0; i < bytes.size(); i++) {
        bytes[i] ^= 1;
        CHECK(!link::read(key, bytes));
        bytes[i] ^= 1;
    }
    for (size_t size = 0; size < bytes.size(); size++) {
        CHECK(!link::read(key, std::span(bytes).first(size)));
    }
}

TEST(readsAnAddress) {
    const auto plain = readAddress(" 192.168.1.20 ");
    CHECK(plain.has_value());
    CHECK_EQUAL(ntohs(plain->sin_port), linkPort);
    CHECK_EQUAL(ntohl(plain->sin_addr.s_addr), 0xC0A80114U);
    CHECK_EQUAL(ntohs(readAddress("203.0.113.5:9000")->sin_port), 9000);
    for (const char *const wrong : {"", " ", "1.2.3", "1.2.3.4.5", "example.com", "1.2.3.4:", "1.2.3.4:0",
                                    "1.2.3.4:70000", "1.2.3.4:80x", "0.0.0.0", "255.255.255.255"}) {
        CHECK(!readAddress(wrong));
    }
}

TEST(twoConsolesConnectAndTalk) {
    Console host;
    Console guest;
    CHECK(connect(host, guest));
    CHECK_EQUAL(host.code().size(), link::codeLength);
    host.say("from the host");
    guest.say("from the guest");
    CHECK(pollUntil(host, guest, [&] { return host.heard() == "from the guest" && guest.heard() == "from the host"; }));
    host.say("again");
    CHECK(pollUntil(host, guest, [&] { return guest.heard() == "again"; }));
    CHECK(pollUntil(host, guest, [&] { return host.box->pings[1] != 0 && guest.box->pings[0] != 0; }));
    CHECK(host.box->pings[1] < 200);
}

TEST(theLongestMessageArrives) {
    Console host;
    Console guest;
    CHECK(connect(host, guest));
    const std::string longest(LinkParcel::mostBytes, 'x');
    guest.say(longest);
    CHECK(pollUntil(host, guest, [&] { return host.heard() == longest; }));
}

TEST(aWrongCodeGetsNoAnswer) {
    Console host;
    Console guest;
    host.wish(LinkRole::Host, "", "ABCD2345");
    CHECK_EQUAL(host.code(), "ABCD2345");
    guest.wish(LinkRole::Guest, host.address(), "ABCD2346");
    CHECK(!pollUntil(host, guest, [&] { return guest.status() == LinkStatus::Connected; }, 700ms));
    CHECK(guest.status() == LinkStatus::Connecting);
    CHECK(host.status() == LinkStatus::Waiting);
}

TEST(tellsWhatIsWrongWithTheWish) {
    Console console;
    console.wish(LinkRole::Guest, "nowhere", "ABCD2345");
    CHECK(console.status() == LinkStatus::BadAddress);
    console.wish(LinkRole::Guest, "127.0.0.1", "ABC");
    CHECK(console.status() == LinkStatus::BadCode);
    CHECK_EQUAL(console.link->port(), 0);
    CHECK_EQUAL(console.box->answered, 2U);
    console.wish(LinkRole::Off);
    CHECK(console.status() == LinkStatus::Off);
}

TEST(bothNeedTheSameVersions) {
    Console host;
    Console guest;
    host.wish(LinkRole::Host, "", "ABCD2345");
    guest.wish(LinkRole::Guest, host.address(), "ABCD2345", "01.002.001");
    CHECK(pollUntil(host, guest, [&] { return guest.status() == LinkStatus::OtherGame; }));
    guest.wish(LinkRole::Guest, host.address(), "ABCD2345", "01.003.001", "0.9.0");
    CHECK(pollUntil(host, guest, [&] { return guest.status() == LinkStatus::OtherMenu; }));
    CHECK(host.status() == LinkStatus::Waiting);
    guest.wish(LinkRole::Guest, host.address(), "ABCD2345");
    CHECK(pollUntil(host, guest, [&] { return host.status() == LinkStatus::Connected; }));
}

TEST(aGoodbyeIsNoticedAtOnce) {
    Console host(30s);
    Console guest(30s);
    CHECK(connect(host, guest));
    guest.wish(LinkRole::Off);
    CHECK(pollUntil(host, guest, [&] { return host.status() == LinkStatus::Waiting; }));
    CHECK_EQUAL(host.box->pings[1], 0U);
    CHECK_EQUAL(host.box->players, 1U);
}

TEST(whoComesLaterHearsNothingOld) {
    Console host;
    Console guest;
    CHECK(connect(host, guest));
    host.say("old");
    CHECK(pollUntil(host, guest, [&] { return guest.heard() == "old"; }));
    guest.wish(LinkRole::Off);
    CHECK(pollUntil(host, guest, [&] { return host.status() == LinkStatus::Waiting; }));
    host.say("still old"); /* the menu notices it a little later */
    host.link->poll();
    Console next;
    next.wish(LinkRole::Guest, host.address(), host.code());
    CHECK(pollUntil(host, next, [&] { return next.status() == LinkStatus::Connected; }));
    CHECK(!pollUntil(host, next, [&] { return !next.heard().empty(); }, 150ms));
    host.say("new");
    CHECK(pollUntil(host, next, [&] { return !next.heard().empty(); }));
    CHECK(next.heard() == "new");
}

TEST(theyFindEachOtherAgain) {
    Console host;
    Console guest;
    CHECK(connect(host, guest));
    /* The guest stands still, such as in rest mode. */
    Console nobody;
    CHECK(pollUntil(host, nobody, [&] { return host.status() == LinkStatus::Waiting; }));
    CHECK(pollUntil(host, guest, [&] {
        return host.status() == LinkStatus::Connected && guest.status() == LinkStatus::Connected;
    }));
    guest.say("back");
    CHECK(pollUntil(host, guest, [&] { return host.heard() == "back"; }));
}

namespace {

/* A host with three guests, who are the players 1 to 3 in this order. */
struct Four {
    explicit Four(std::chrono::milliseconds patience = 300ms)
        : host(patience), first(patience), second(patience), third(patience) {
        host.wish(LinkRole::Host);
        uint32_t players = 1;
        for (Console *const guest : {&first, &second, &third}) {
            guest->wish(LinkRole::Guest, host.address(), host.code());
            players = (players << 1U) | 1U;
            CHECK(pollUntil(all(), [&] { return host.box->players == players && guest->box->players == players; }));
        }
        CHECK(pollUntil(all(), [&] { return first.box->players == 15 && second.box->players == 15; }));
    }

    [[nodiscard]] Consoles all() const { return {&host, &first, &second, &third}; }

    Console host;
    Console first;
    Console second;
    Console third;
};

} // namespace

TEST(fourConsolesHearEachOther) {
    const Four four;
    CHECK_EQUAL(four.host.box->own, 0U);
    CHECK_EQUAL(four.first.box->own, 1U);
    CHECK_EQUAL(four.second.box->own, 2U);
    CHECK_EQUAL(four.third.box->own, 3U);
    four.host.say("host");
    four.first.say("first");
    four.second.say("second");
    four.third.say("third");
    const char *const said[] = {"host", "first", "second", "third"};
    CHECK(pollUntil(four.all(), [&] {
        return std::ranges::all_of(four.all(), [&](const Console *console) {
            for (uint32_t player = 0; player < LinkBox::mostPlayers; player++) {
                if (player != console->box->own && console->heard(static_cast<int32_t>(player)) != said[player]) {
                    return false;
                }
            }
            return true;
        });
    }));
    /* Nobody hears themselves. */
    CHECK_EQUAL(four.host.heard(0), "");
    CHECK_EQUAL(four.first.heard(1), "");
}

TEST(aFifthConsoleHasToWait) {
    Four four(2s);
    Console fifth;
    fifth.wish(LinkRole::Guest, four.host.address(), four.host.code());
    const Consoles all = {&four.host, &four.first, &four.second, &four.third, &fifth};
    CHECK(pollUntil(all, [&] { return fifth.status() == LinkStatus::Full; }));
    CHECK_EQUAL(four.host.box->players, 15U);

    /* It keeps asking, and gets the place of the one who leaves. */
    four.second.wish(LinkRole::Off);
    CHECK(pollUntil(all, [&] { return fifth.status() == LinkStatus::Connected && fifth.box->own == 2; }));
    fifth.say("fifth");
    CHECK(pollUntil(all, [&] { return four.host.heard(2) == "fifth" && four.third.heard(2) == "fifth"; }));
}

TEST(theOthersGoOnWithoutOne) {
    Four four;
    four.first.wish(LinkRole::Off);
    CHECK(pollUntil(four.all(), [&] {
        return four.host.box->players == 13 && four.second.box->players == 13 && four.third.box->players == 13;
    }));
    CHECK_EQUAL(four.second.box->own, 2U);
    /* The third one only stops, such as in rest mode. */
    const Consoles rest = {&four.host, &four.second};
    CHECK(pollUntil(rest, [&] { return four.host.box->players == 5 && four.second.box->players == 5; }));
    four.second.say("still here");
    CHECK(pollUntil(rest, [&] { return four.host.heard(2) == "still here"; }));
}

TEST(aGuestWhoCallsAgainGetsTheirOldPlace) {
    Four four(30s);
    four.second.wish(LinkRole::Guest, four.host.address(), four.host.code());
    four.second.say("it is me");
    CHECK(pollUntil(four.all(), [&] { return four.host.heard(2) == "it is me" && four.third.heard(2) == "it is me"; }));
    CHECK_EQUAL(four.host.box->players, 15U);
    CHECK_EQUAL(four.second.box->own, 2U);
}

TEST(aGuestSpeaksOnlyForThemselves) {
    Console host;
    Console guest;
    CHECK(connect(host, guest));
    guest.box->own = 3; /* a guest who does it wrong */
    guest.say("me");
    CHECK(pollUntil(host, guest, [&] { return host.heard(1) == "me"; }));
    CHECK_EQUAL(host.heard(3), "");
}

TEST(strangersChangeNothing) {
    Console host;
    Console guest;
    CHECK(connect(host, guest));
    guest.say("right");
    CHECK(pollUntil(host, guest, [&] { return host.heard() == "right"; }));

    const Socket stranger(socket(AF_INET, SOCK_DGRAM, 0));
    const auto to = readAddress(host.address());
    const auto send = [&](std::span<const uint8_t> bytes) {
        sendto(stranger.file(), bytes.data(), bytes.size(), 0, reinterpret_cast<const sockaddr *>(&*to), sizeof *to);
    };
    send(countUp(3));
    send(countUp(200));
    send(countUp(1400));
    const std::vector<uint8_t> content = countUp(20);
    for (const link::Kind kind : {link::Kind::Hello, link::Kind::State, link::Kind::Bye, link::Kind::Refuse}) {
        send(link::write(link::keyOf("AAAAAAAA"), {.kind = kind, .sender = link::Sender::Guest, .number = 9999},
                         content));
    }
    CHECK(!pollUntil(host, guest, [&] { return host.heard() != "right"; }, 200ms));
    CHECK(host.status() == LinkStatus::Connected);
}
