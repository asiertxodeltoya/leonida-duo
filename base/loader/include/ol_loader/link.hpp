#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <netinet/in.h>

#include "core/link_box.hpp"
#include "ol/link.hpp"
#include "ol_loader/link_protocol.hpp"
#include "ol_loader/process.hpp"
#include "ol_loader/socket.hpp"

namespace ol::loader {

/* "192.168.1.20" or "192.168.1.20:8116". Names are not looked up, as that can take long. */
std::optional<sockaddr_in> readAddress(std::string_view text, uint16_t usualPort = linkPort);

/*
 * Connects this menu with those on other consoles, and carries the newest message of each to all others. The guests only
 * talk to the host, who passes on what they say. See base/docs/LINK.md.
 */
class Link {
  public:
    static constexpr std::chrono::milliseconds usualPatience{5000};

    /* Somebody who says nothing for longer than `patience` is gone. */
    Link(const Process &process, uint64_t box, uint16_t port = linkPort,
         std::chrono::milliseconds patience = usualPatience);
    ~Link();

    Link(const Link &) = delete;
    Link &operator=(const Link &) = delete;

    /* Never waits. Call it often. */
    void poll();

    /* 0 while it is closed. */
    [[nodiscard]] uint16_t port() const { return portOf(socket_); }

  private:
    using Clock = std::chrono::steady_clock;

    static constexpr size_t mostSessions = mostPlayers - 1;

    /* With a guest who called, or with the host who answered. */
    struct Session {
        uint64_t guest = 0; /* the numbers that the two chose */
        uint64_t host = 0;
        link::Key key;
        sockaddr_in address = {};
        uint64_t console = 0; /* of the guest */
        uint32_t player = 0;  /* who the other one is */
        uint32_t sent = 0;    /* packets */
        std::array<uint32_t, mostPlayers> received = {}; /* the number of the newest one, for each who spoke */
        uint32_t theirClock = 0;
        Clock::time_point clockAt; /* when that was so */
        Clock::time_point heardAt;
    };

    void readWish();
    void start();
    void end(bool saysBye);
    void openSocket();
    void receive();
    void take(std::span<const uint8_t> bytes, const sockaddr_in &from);
    void takeHello(std::span<const uint8_t> bytes, const link::Header &header, const sockaddr_in &from);
    void takeAnswer(std::span<const uint8_t> bytes, const link::Header &header, const sockaddr_in &from);
    void takeFromSession(std::span<const uint8_t> bytes, const link::Header &header, const sockaddr_in &from);
    bool admit(const Session &newcomer);
    void endSession(uint64_t host);
    void dropSilent();
    void passOn(uint32_t player, std::span<const uint8_t> content);
    void deliver(uint32_t player, std::span<const uint8_t> content);
    void call();
    void sendStates();
    void skipMessage();
    void sendTo(Session &session, link::Kind kind, uint32_t player, std::span<const uint8_t> content, bool hasEcho);
    void send(const link::Key &key, const link::Header &header, std::span<const uint8_t> content,
              const sockaddr_in &to) const;
    void sayBye();
    void tell(LinkStatus status);
    void tellPlayers(uint32_t own, uint32_t players);
    [[nodiscard]] uint32_t playersHere() const;
    [[nodiscard]] uint32_t now() const;
    [[nodiscard]] bool isOpen() const { return role_ != LinkRole::Off && !isStuck_; }

    Process process_;
    uint64_t box_;
    uint16_t wantedPort_;
    std::chrono::milliseconds patience_;
    Clock::time_point startedAt_ = Clock::now();

    uint32_t wishNumber_ = 0;
    LinkBox::Wish wish_ = {};
    LinkRole role_ = LinkRole::Off;
    bool isStuck_ = false; /* until the player changes something */
    link::Key codeKey_;
    sockaddr_in hostAddress_ = {};
    uint64_t guestNumber_ = 0;
    uint64_t console_;
    bool isFull_ = false; /* the host had no room when it was asked last */

    Socket socket_;
    std::vector<Session> sessions_;  /* a guest has one, with the host */
    std::vector<Session> newcomers_; /* got an answer, but did not use it yet; the oldest first */
    std::vector<uint8_t> message_;    /* the newest one of the menu */
    uint32_t messageNumber_ = 0;
    std::array<uint32_t, mostPlayers> delivered_ = {};
    uint32_t toldOwn_ = 0;
    uint32_t toldPlayers_ = 0;
    LinkStatus told_ = LinkStatus::Off;
    Clock::time_point nextTry_;
    Clock::time_point nextCall_;
    Clock::time_point nextState_;
};

} // namespace ol::loader
