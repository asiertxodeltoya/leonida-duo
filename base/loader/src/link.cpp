#include "ol_loader/link.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstddef>
#include <cstring>

#include <arpa/inet.h>
#include <stdlib.h>
#include <sys/socket.h>

#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

using namespace std::chrono_literals;
using link::Kind;
using link::Sender;

constexpr auto timeBetweenTries = 1s;
constexpr auto timeBetweenCalls = 500ms;
constexpr auto timeBetweenStates = 33ms;

template <typename Session, typename Value>
bool isOneOf(const std::vector<Session> &sessions, const Value &value, Value Session::*member) {
    return std::ranges::find(sessions, value, member) != sessions.end();
}

/* Who have the code and call at the same time. */
constexpr size_t mostNewcomers = 8;

/* So that somebody who floods the port cannot keep the menu from its other work. */
constexpr int mostPacketsAtOnce = 64;

uint64_t anyNumber() {
    uint64_t number = 0;
    while (number == 0) {
        arc4random_buf(&number, sizeof number);
    }
    return number;
}

/* An array that should end with a zero, but may come from anywhere. */
template <size_t size> std::string_view textOf(const char (&text)[size]) {
    return {text, strnlen(text, size)};
}

link::Greeting greetingOf(const LinkBox::Wish &wish, uint64_t console) {
    link::Greeting greeting;
    greeting.console = console;
    static_assert(sizeof greeting.game == sizeof wish.game && sizeof greeting.menu == sizeof wish.menu);
    std::ranges::copy(textOf(wish.game), greeting.game.begin());
    std::ranges::copy(textOf(wish.menu), greeting.menu.begin());
    return greeting;
}

template <typename T> std::optional<T> contentAs(const link::Packet &packet) {
    T value = {};
    if (packet.content.size() != sizeof value) {
        return std::nullopt;
    }
    std::memcpy(&value, packet.content.data(), sizeof value);
    return value;
}

} // namespace

std::optional<sockaddr_in> readAddress(std::string_view text, uint16_t usualPort) {
    const auto isSpace = [](char letter) { return letter == ' '; };
    text.remove_prefix(static_cast<size_t>(std::ranges::find_if_not(text, isSpace) - text.begin()));
    text = text.substr(0, text.find_last_not_of(' ') + 1);
    const size_t colon = text.find(':');
    uint16_t port = usualPort;
    if (colon != std::string_view::npos) {
        const std::string_view digits = text.substr(colon + 1);
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), port);
        if (error != std::errc() || end != digits.data() + digits.size() || port == 0) {
            return std::nullopt;
        }
    }
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, std::string(text.substr(0, colon)).c_str(), &address.sin_addr) != 1 ||
        address.sin_addr.s_addr == htonl(INADDR_ANY) || address.sin_addr.s_addr == htonl(INADDR_BROADCAST)) {
        return std::nullopt;
    }
    return address;
}

Link::Link(const Process &process, uint64_t box, uint16_t port, std::chrono::milliseconds patience)
    : process_(process), box_(box), wantedPort_(port), patience_(patience), console_(anyNumber()) {}

Link::~Link() {
    sayBye();
}

void Link::poll() {
    readWish();
    if (!isOpen()) {
        return;
    }
    if (!socket_) {
        openSocket();
    }
    if (!socket_) {
        return;
    }
    receive();
    if (!isOpen()) {
        return; /* the host refused */
    }
    dropSilent();
    if (!sessions_.empty()) {
        sendStates();
    } else {
        skipMessage();
        if (role_ == LinkRole::Guest) {
            call();
        }
    }
    if (role_ == LinkRole::Host) {
        tellPlayers(0, playersHere());
    } else if (sessions_.empty()) {
        tellPlayers(0, 0); /* until the host says who is there */
    }
    tell(!sessions_.empty()        ? LinkStatus::Connected
         : role_ == LinkRole::Host ? LinkStatus::Waiting
         : isFull_                 ? LinkStatus::Full
                                   : LinkStatus::Connecting);
}

void Link::dropSilent() {
    const auto isSilent = [this](const Session &session) { return Clock::now() - session.heardAt > patience_; };
    if (std::erase_if(sessions_, isSilent) == 0) {
        return;
    }
    log("link: another console says nothing any more");
    if (role_ == LinkRole::Guest) {
        guestNumber_ = anyNumber();
    }
}

void Link::readWish() {
    const uint32_t number =
        process_.read<uint32_t>(box_ + offsetof(LinkBox, wishNumber)).value_or(wishNumber_);
    if (number == wishNumber_) {
        return;
    }
    const auto wish = process_.read<LinkBox::Wish>(box_ + offsetof(LinkBox, wish));
    if (!wish) {
        return;
    }
    wishNumber_ = number;
    wish_ = *wish;
    end(true);
    start();
    static_cast<void>(process_.write(box_ + offsetof(LinkBox, answered), bytesOf(number)));
}

void Link::start() {
    role_ = wish_.role <= static_cast<uint32_t>(LinkRole::Guest) ? static_cast<LinkRole>(wish_.role) : LinkRole::Off;
    isStuck_ = false;
    isFull_ = false;
    messageNumber_ = 0;
    message_.clear();
    if (role_ == LinkRole::Off) {
        tell(LinkStatus::Off);
        return;
    }
    const std::string_view typed = textOf(wish_.code);
    const std::optional<std::string> code =
        role_ == LinkRole::Host && typed.empty() ? link::makeCode() : link::readCode(typed);
    if (!code) {
        isStuck_ = true;
        tell(LinkStatus::BadCode);
        return;
    }
    codeKey_ = link::keyOf(*code);
    std::array<char, LinkBox::codeSize> shown = {};
    std::ranges::copy(*code, shown.begin());
    static_cast<void>(process_.write(box_ + offsetof(LinkBox, code), bytesOf(shown)));
    if (role_ == LinkRole::Guest) {
        const auto address = readAddress(textOf(wish_.address));
        if (!address) {
            isStuck_ = true;
            tell(LinkStatus::BadAddress);
            return;
        }
        hostAddress_ = *address;
        guestNumber_ = anyNumber();
    }
    nextTry_ = {};
    nextCall_ = {};
    tell(role_ == LinkRole::Host ? LinkStatus::Waiting : LinkStatus::Connecting);
    log(role_ == LinkRole::Host ? "link: open for guests" : "link: calling the host"); /* no address in the log */
}

void Link::end(bool saysBye) {
    if (saysBye) {
        sayBye();
    }
    sessions_.clear();
    newcomers_.clear();
    socket_ = Socket();
    tellPlayers(0, 0);
}

/* A guest gets any port. */
void Link::openSocket() {
    if (Clock::now() < nextTry_) {
        return;
    }
    nextTry_ = Clock::now() + timeBetweenTries;
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(role_ == LinkRole::Host ? wantedPort_ : 0);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    Socket socket(::socket(AF_INET, SOCK_DGRAM, 0));
    if (socket && prepare(socket) &&
        bind(socket.file(), reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0) {
        socket_ = std::move(socket);
    } else {
        tell(LinkStatus::NoPort);
    }
}

void Link::receive() {
    std::array<uint8_t, link::longestPacket + 1> bytes; // NOLINT(*-member-init): recvfrom fills it
    for (int i = 0; i < mostPacketsAtOnce && socket_ && isOpen(); i++) {
        sockaddr_in from = {};
        socklen_t fromSize = sizeof from;
        const ssize_t size = recvfrom(socket_.file(), bytes.data(), bytes.size(), 0,
                                      reinterpret_cast<sockaddr *>(&from), &fromSize);
        if (size < 0) {
            /* On some systems, a packet that did not get there is told here. That is no reason to stop. */
            if (!hasToWait() && errno != ECONNREFUSED && errno != EHOSTUNREACH && errno != ENETUNREACH) {
                socket_ = Socket(); /* such as after rest mode */
            }
            return;
        }
        if (fromSize == sizeof from && from.sin_family == AF_INET) {
            take(std::span(bytes).first(static_cast<size_t>(size)), from);
        }
    }
}

void Link::take(std::span<const uint8_t> bytes, const sockaddr_in &from) {
    const std::optional<link::Header> header = link::peek(bytes);
    const Sender other = role_ == LinkRole::Host ? Sender::Guest : Sender::Host;
    if (!header || header->sender != other) {
        return;
    }
    switch (header->kind) {
    case Kind::Hello:
        if (role_ == LinkRole::Host) {
            takeHello(bytes, *header, from);
        }
        return;
    case Kind::Welcome:
    case Kind::Refuse:
        if (role_ == LinkRole::Guest) {
            takeAnswer(bytes, *header, from);
        }
        return;
    case Kind::State:
    case Kind::Bye:
        takeFromSession(bytes, *header, from);
        return;
    }
}

/* Somebody may send an old call once more. So this only answers, and whoever is connected stays until the new one
 * shows that they got the answer. */
void Link::takeHello(std::span<const uint8_t> bytes, const link::Header &header, const sockaddr_in &from) {
    const auto packet = link::read(codeKey_, bytes);
    if (!packet) {
        return;
    }
    const auto refuse = [&](LinkStatus why) {
        const auto reason = static_cast<uint32_t>(why);
        send(codeKey_, {.kind = Kind::Refuse, .sender = Sender::Host, .session = header.session}, bytesOf(reason),
             from);
    };
    const auto greeting = contentAs<link::Greeting>(*packet);
    const link::Greeting own = greetingOf(wish_, console_);
    if (header.protocol != link::protocol || !greeting || greeting->menu != own.menu) {
        refuse(LinkStatus::OtherMenu);
        return;
    }
    if (greeting->game != own.game) {
        refuse(LinkStatus::OtherGame);
        return;
    }
    const bool isKnown = isOneOf(sessions_, greeting->console, &Session::console);
    if (sessions_.size() >= mostSessions && !isKnown) {
        refuse(LinkStatus::Full);
        return;
    }
    auto newcomer = std::ranges::find(newcomers_, header.session, &Session::guest);
    if (newcomer == newcomers_.end()) {
        if (newcomers_.size() >= mostNewcomers) {
            newcomers_.erase(newcomers_.begin());
        }
        const uint64_t number = anyNumber();
        newcomer = newcomers_.insert(newcomers_.end(), {.guest = header.session,
                                                        .host = number,
                                                        .key = link::keyOf(codeKey_, header.session, number),
                                                        .console = greeting->console});
    }
    newcomer->address = from;
    send(codeKey_, {.kind = Kind::Welcome, .sender = Sender::Host, .session = header.session},
         bytesOf(newcomer->host), from);
}

void Link::takeAnswer(std::span<const uint8_t> bytes, const link::Header &header, const sockaddr_in &from) {
    if (!sessions_.empty() || header.session != guestNumber_) {
        return;
    }
    const auto packet = link::read(codeKey_, bytes);
    if (!packet) {
        return;
    }
    if (header.kind == Kind::Refuse) {
        const uint32_t reason = contentAs<uint32_t>(*packet).value_or(0);
        if (reason == static_cast<uint32_t>(LinkStatus::Full)) {
            isFull_ = true; /* until somebody leaves */
            return;
        }
        const bool isGame = reason == static_cast<uint32_t>(LinkStatus::OtherGame);
        log(isGame ? "link: the host has another version of the game" : "link: the host has another menu");
        end(false);
        isStuck_ = true;
        tell(isGame ? LinkStatus::OtherGame : LinkStatus::OtherMenu);
        return;
    }
    const auto number = contentAs<uint64_t>(*packet);
    if (!number) {
        return;
    }
    sessions_.push_back({.guest = guestNumber_,
                         .host = *number,
                         .key = link::keyOf(codeKey_, guestNumber_, *number),
                         .address = from,
                         .heardAt = Clock::now()});
    isFull_ = false;
    nextState_ = {};
    log("link: connected to the host");
}

void Link::takeFromSession(std::span<const uint8_t> bytes, const link::Header &header, const sockaddr_in &from) {
    if (header.player >= mostPlayers) {
        return;
    }
    if (const auto newcomer = std::ranges::find(newcomers_, header.session, &Session::host);
        newcomer != newcomers_.end()) {
        if (!link::read(newcomer->key, bytes)) {
            return;
        }
        const Session known = *newcomer;
        newcomers_.erase(newcomer);
        if (header.kind == Kind::Bye || !admit(known)) {
            return;
        }
    }
    const auto session = std::ranges::find(sessions_, header.session, &Session::host);
    if (session == sessions_.end()) {
        return;
    }
    const auto packet = link::read(session->key, bytes);
    const bool isHost = role_ == LinkRole::Host;
    const uint32_t speaker = isHost ? session->player : header.player; /* a guest speaks only for themselves */
    if (!packet || header.number <= session->received[speaker]) {
        return; /* not theirs, or a newer one was faster */
    }
    session->received[speaker] = header.number;
    session->address = from; /* a router may give them another port at any time */
    session->heardAt = Clock::now();
    if (header.kind == Kind::Bye) {
        log("link: another console said goodbye");
        endSession(session->host);
        return;
    }
    if (speaker == session->player) { /* and not only passed on */
        session->theirClock = header.sentAt;
        session->clockAt = Clock::now();
        if (header.echo != 0) {
            const uint32_t ping = std::max(now() - header.echo, uint32_t{1});
            static_cast<void>(
                process_.write(box_ + offsetof(LinkBox, pings) + (speaker * sizeof ping), bytesOf(ping)));
        }
        if (!isHost) {
            tellPlayers(header.receiver, header.players);
        }
    }
    if (packet->content.empty()) {
        return;
    }
    deliver(speaker, packet->content);
    if (isHost) {
        passOn(speaker, packet->content);
    }
}

/* Gives a guest who used the answer a place. One who calls again gets their old one. */
bool Link::admit(const Session &newcomer) {
    const auto before = std::ranges::find(sessions_, newcomer.console, &Session::console);
    Session session = newcomer;
    if (before != sessions_.end()) {
        session.player = before->player;
        *before = session;
        log("link: a guest is back");
        return true;
    }
    if (sessions_.size() >= mostSessions) {
        return false; /* another one was faster; this one calls again after a while */
    }
    session.player = 1;
    while (isOneOf(sessions_, session.player, &Session::player)) {
        session.player++;
    }
    sessions_.push_back(session);
    nextState_ = {};
    log("link: a guest is connected, player ", session.player);
    return true;
}

void Link::endSession(uint64_t host) {
    std::erase_if(sessions_, [host](const Session &session) { return session.host == host; });
    if (role_ == LinkRole::Guest) {
        guestNumber_ = anyNumber();
    }
}

/* At once, as it is older than what the host says about itself. */
void Link::passOn(uint32_t player, std::span<const uint8_t> content) {
    for (Session &session : sessions_) {
        if (session.player != player) {
            sendTo(session, Kind::State, player, content, false);
        }
    }
}

void Link::deliver(uint32_t player, std::span<const uint8_t> content) {
    LinkParcel parcel; // NOLINT(*-member-init): only its first part is used
    uint32_t &number = delivered_[player];
    number = number == UINT32_MAX ? 1 : number + 1;
    parcel.number = number;
    parcel.size = static_cast<uint32_t>(content.size());
    std::ranges::copy(content, parcel.bytes);
    const uint32_t seal = parcel.rightSeal();
    const uint64_t place = box_ + offsetof(LinkBox, in) + (player * sizeof(LinkParcel));
    const Bytes filled = bytesOf(parcel).first(offsetof(LinkParcel, bytes) + content.size());
    static_cast<void>(process_.write(place, filled) &&
                      process_.write(place + offsetof(LinkParcel, seal), bytesOf(seal)));
}

void Link::call() {
    if (Clock::now() < nextCall_) {
        return;
    }
    nextCall_ = Clock::now() + timeBetweenCalls;
    send(codeKey_, {.kind = Kind::Hello, .sender = Sender::Guest, .session = guestNumber_},
         bytesOf(greetingOf(wish_, console_)), hostAddress_);
}

/* While nobody is there. What the menu said last to those who were must not be the first that the next one hears. */
void Link::skipMessage() {
    message_.clear();
    const uint64_t number = box_ + offsetof(LinkBox, out) + offsetof(LinkParcel, number);
    messageNumber_ = process_.read<uint32_t>(number).value_or(messageNumber_);
}

/* The game may stand still, such as in its pause menu. The old message goes on, so that the two stay connected. */
void Link::sendStates() {
    if (Clock::now() < nextState_) {
        return;
    }
    nextState_ = Clock::now() + timeBetweenStates;
    if (const auto parcel = process_.read<LinkParcel>(box_ + offsetof(LinkBox, out));
        parcel && parcel->number != messageNumber_ && parcel->isWhole()) {
        messageNumber_ = parcel->number;
        message_.assign(parcel->bytes, parcel->bytes + parcel->size);
    }
    const uint32_t own = role_ == LinkRole::Host ? 0 : toldOwn_;
    for (Session &session : sessions_) {
        sendTo(session, Kind::State, own, message_, true);
    }
}

void Link::sendTo(Session &session, Kind kind, uint32_t player, std::span<const uint8_t> content, bool hasEcho) {
    const bool isHost = role_ == LinkRole::Host;
    const auto silence = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - session.clockAt);
    send(session.key,
         {.kind = kind,
          .sender = isHost ? Sender::Host : Sender::Guest,
          .player = static_cast<uint8_t>(player),
          .session = session.host,
          .number = ++session.sent,
          .sentAt = now(),
          .echo = hasEcho && session.theirClock != 0 ? session.theirClock + static_cast<uint32_t>(silence.count()) : 0,
          .players = static_cast<uint8_t>(isHost ? playersHere() : 0),
          .receiver = static_cast<uint8_t>(session.player)},
         content, session.address);
}

void Link::sayBye() {
    if (!socket_) {
        return;
    }
    for (Session &session : sessions_) {
        sendTo(session, Kind::Bye, 0, {}, false);
    }
}

/* One that gets lost is no loss, as the next one follows soon. */
void Link::send(const link::Key &key, const link::Header &header, std::span<const uint8_t> content,
                const sockaddr_in &to) const {
    const std::vector<uint8_t> bytes = link::write(key, header, content);
    static_cast<void>(sendto(socket_.file(), bytes.data(), bytes.size(), sendFlags,
                             reinterpret_cast<const sockaddr *>(&to), sizeof to));
}

void Link::tell(LinkStatus status) {
    if (status == told_) {
        return;
    }
    const auto number = static_cast<uint32_t>(status);
    if (process_.write(box_ + offsetof(LinkBox, status), bytesOf(number))) {
        told_ = status;
    }
}

uint32_t Link::playersHere() const {
    uint32_t players = 1; /* the host */
    for (const Session &session : sessions_) {
        players |= 1U << session.player;
    }
    return players;
}

void Link::tellPlayers(uint32_t own, uint32_t players) {
    if (own >= mostPlayers || (own == toldOwn_ && players == toldPlayers_)) {
        return;
    }
    if (process_.write(box_ + offsetof(LinkBox, own), bytesOf(own)) &&
        process_.write(box_ + offsetof(LinkBox, players), bytesOf(players))) {
        toldOwn_ = own;
        toldPlayers_ = players;
    }
    for (uint32_t player = 0; player < mostPlayers; player++) {
        if (((players >> player) & 1U) == 0) {
            const uint64_t place = box_ + offsetof(LinkBox, pings) + (player * sizeof(uint32_t));
            static_cast<void>(process_.write(place, bytesOf(uint32_t{0})));
        }
    }
}

/* Never 0, which stands for an unknown time. */
uint32_t Link::now() const {
    const auto passed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - startedAt_);
    return static_cast<uint32_t>(passed.count()) + 1;
}

} // namespace ol::loader
