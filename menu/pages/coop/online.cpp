#include "coop/coop.hpp"

#include "coop/cast.hpp"
#include "coop/chase.hpp"
#include "coop/crowd.hpp"
#include "coop/disguise.hpp"
#include "coop/friend.hpp"
#include "coop/garage.hpp"
#include "coop/loot.hpp"
#include "coop/marks.hpp"
#include "coop/outfits.hpp"
#include "coop/passenger.hpp"
#include "coop/peer.hpp"
#include "coop/shepherd.hpp"
#include "coop/street.hpp"
#include "ol/world.hpp"

using namespace ol;

namespace {

char hostAddress[48];
char hostCode[24]; /* as typed */
char ownCode[24];  /* stays the same, so that friends type it once */
char ownName[16];
uint32_t ownModel[2]; /* its two halves, or 0 for the protagonist that is played */
uint32_t ownOutfit[1]; /* one of its variants */
bool isShownHere; /* the look is also on the player here */
bool canBeHurt;   /* by friends */
bool hasTimeOfHost;
bool hasStreetsOfHost;
bool sharesMoney;
bool sharesPolice;
bool hasFriendsOnMap;
bool sharesWaypoint;

LinkRole role;
bool wasConnected;
uint32_t jumps; /* of the player here */
int32_t visited; /* whom the player went to last */
Friend friends[mostPlayers]; /* by their number in the link; that of this console stays empty */
uint16_t harmDone[mostPlayers]; /* to each of them so far, as in PeerState */
Person shielded; /* the player, whom those who stand for the friends cannot hurt */
uint32_t shieldedAt; /* the frame in which the game was last told */
Shepherd shepherd;   /* on the console of the host */
Crowd crowd;         /* on the consoles of the guests */
uint32_t streetNumber; /* of the last message with the streets */
Ride rides[mostPlayers];
uint16_t taken[mostPlayers]; /* the id of a vehicle that each player drives away with, or 0 */
float ownTakenFor;           /* seconds since somebody drove away with the one of this player */
Garage garage;
Loot loot;
Chase chase;
Passenger passenger;
Marks marks;

void shield(const Person &player);

/* --- How this player looks ------------------------------------------------------------------- */

/* 0 for the protagonist that is played. */
uint64_t chosenModel() {
    const uint64_t model = (static_cast<uint64_t>(ownModel[1]) << 32U) | ownModel[0];
    return castName(model) ? model : 0;
}

uint64_t shownModel() {
    const uint64_t model = chosenModel();
    return model != 0 ? model : disguise.protagonist();
}

void chooseModel(uint64_t model) {
    if (model != chosenModel()) {
        ownModel[0] = static_cast<uint32_t>(model);
        ownModel[1] = static_cast<uint32_t>(model >> 32U);
        ownOutfit[0] = 0; /* it is one of the other model */
    }
}

constexpr Item whomIPlay = Action("Whom I play", [] {
    chooseModel(0);
    showHelp("You look like whom you play.");
});

extern Page charactersPage;

void openCharacters(const Page & /*page*/) {
    static const Catalog characters = {
        .groups = castGroups,
        .choose =
            [](const CatalogEntry &entry) {
                chooseModel(entry.id);
                showHelp({"You look like {1}.", Name{entry.name}});
            },
        .above = &whomIPlay,
        .areNames = true,
    };
    characters.open(charactersPage);
}

Page charactersPage = {.title = "Character", .opened = openCharacters, .keepsRows = true};

void writeCharacter(TextWriter &out) {
    if (const uint64_t model = chosenModel(); model != 0) {
        out.append(Name{castName(model)});
    } else {
        out.write("Whom I play");
    }
}

extern Page outfitsPage;

/* Those that the character has. */
void openOutfits(const Page & /*page*/) {
    static CatalogEntry entries[Catalog::mostEntries];
    static CatalogGroup group;
    static Catalog outfits;
    const uint64_t model = shownModel();
    int32_t size = 0;
    entries[size++] = {.name = "Normal", .id = 0};
    for (const OutfitName &outfit : outfitNames) {
        if (size < count(entries) && Outfit::exists(model, outfit.variant)) {
            entries[size++] = {.name = outfit.name, .id = outfit.variant};
        }
    }
    group.entries = {entries, size};
    outfits = {
        .groups = {&group, 1},
        .choose =
            [](const CatalogEntry &entry) {
                ownOutfit[0] = static_cast<uint32_t>(entry.id);
                showHelp({"Outfit: {1}", Name{entry.name}});
            },
        .areNames = true,
    };
    outfits.openGroup(outfitsPage, 0);
}

Page outfitsPage = {.title = "Outfit", .opened = openOutfits};

void writeOutfit(TextWriter &out) {
    for (const OutfitName &outfit : outfitNames) {
        if (ownOutfit[0] != 0 && outfit.variant == ownOutfit[0]) {
            out.append(Name{outfit.name});
            return;
        }
    }
    out.append(Name{"Normal"});
}

/* --- Connecting ------------------------------------------------------------------------------ */

void leaveFriends() {
    crowd.leave();
    shepherd.forget();
    garage.leave();
    passenger.forget();
    chase.forget();
    marks.hideFriends();
    marks.stopSharing();
    streetNumber = 0;
    ownTakenFor = 0.0F;
    for (int32_t i = 0; i < mostPlayers; i++) {
        rides[i] = {};
        taken[i] = 0;
        loot.leave(i);
    }
    for (Friend &each : friends) {
        each.leave();
    }
    shield({});
    wasConnected = false;
}

void begin(LinkRole wanted) {
    endSameConsole();
    leaveFriends();
    role = wanted;
    openLink({
        .role = wanted,
        .address = hostAddress,
        .code = wanted == LinkRole::Host ? ownCode : hostCode,
    });
}

void host() {
    begin(LinkRole::Host);
    showHelp("Up to three friends can join now.");
}

void join() {
    if (hostAddress[0] == '\0' || hostCode[0] == '\0') {
        showProblem("Type the address and the code of the host first.");
        return;
    }
    begin(LinkRole::Guest);
}

void makeNewCode() {
    ownCode[0] = '\0';
    if (role == LinkRole::Host) {
        begin(LinkRole::Host);
    }
    showHelp("The old code does not work any more.");
}

void typeAddress() {
    typeText("Address of the host", hostAddress, [](const char *text) { TextWriter(hostAddress).append(text); });
}

void typeCode() {
    typeText("Code of the host", hostCode, [](const char *text) { TextWriter(hostCode).append(text); });
}

void typeName() {
    typeText("Your name", ownName, [](const char *text) {
        copyText(ownName, text);
        for (char &letter : ownName) {
            letter = letter == '~' ? '-' : letter; /* the game takes it for a code */
        }
    });
}

const char *textOf(LinkStatus status) {
    switch (status) {
    case LinkStatus::Off:
        return "Off";
    case LinkStatus::Starting:
        return "Starting";
    case LinkStatus::Waiting:
        return "Waiting for friends";
    case LinkStatus::Connecting:
        return "Calling the host";
    case LinkStatus::Connected:
        return "Connected";
    case LinkStatus::NoPort:
        return "No network";
    case LinkStatus::BadAddress:
        return "Wrong address";
    case LinkStatus::BadCode:
        return "Wrong code";
    case LinkStatus::OtherGame:
        return "Other game version";
    case LinkStatus::OtherMenu:
        return "Other mod version";
    case LinkStatus::Full:
        return "The host has no more room";
    }
    return "Off";
}

/* --- Playing --------------------------------------------------------------------------------- */

/* Those who stand for the friends fight by themselves, and only what the friends really do should hurt. The game forgets
 * it now and then, and the player may become somebody else. */
void shield(const Person &player) {
    constexpr uint32_t each = 60; /* frames */
    if (player == shielded && (!player || frameNumber() - shieldedAt < each)) {
        return;
    }
    if (shielded && shielded != player) {
        menu::natives::entityHurtByGroup.call(shielded, true, groupOfPlayer);
    }
    if (player) {
        menu::natives::entityHurtByGroup.call(player, false, groupOfPlayer);
    }
    shielded = player;
    shieldedAt = frameNumber();
}

bool isAnybodyKnown() {
    for (const Friend &each : friends) {
        if (each.isKnown()) {
            return true;
        }
    }
    return false;
}

/* Without the names, as people send their logs around. */
void logHarm(const char *what, int32_t player, int32_t harm) {
    char line[64];
    log(TextWriter(line).append(what, player + 1, ": ", harm).text());
}

void takeHarm(int32_t player, int32_t harm) {
    const Player own = Player::current();
    if (harm <= 0 || !canBeHurt || !own || !own.isAlive() || Player::isTeleporting() || isInCutscene()) {
        return;
    }
    logHarm("[coop] hurt by player ", player, harm);
    const int32_t points = own.maxHealth() * harm / PeerState::fullHealth;
    own.setHealth(own.health() - (points < 1 ? 1 : points));
}

/* Whom a friend fights, as they are in this world: the player here, or the one who stands for another friend. */
Person opponentOf(int32_t player) {
    const Friend &fighter = friends[player];
    if (!fighter.isKnown() || !fighter.state().is(PeerState::Fighting)) {
        return {};
    }
    const int32_t opponent = fighter.state().opponent;
    if (opponent == ownPlayer()) {
        return Player::current();
    }
    return opponent < mostPlayers && opponent != player ? friends[opponent].person() : Person();
}

uint8_t opponentOfPlayer(const Player &player) {
    const auto target = menu::natives::pedMeleeTarget.call<Person>(player);
    for (int32_t i = 0; target && i < mostPlayers; i++) {
        if (friends[i].person() == target) {
            return static_cast<uint8_t>(i);
        }
    }
    return PeerState::nobody;
}

/* The clocks run alike, so this is only needed after joining, sleeping or a mission. */
void followTimeOfHost() {
    constexpr int32_t day = 24 * 60;
    constexpr int32_t slack = 10; /* minutes in the game */
    constexpr uint32_t each = 120; /* frames */
    const Friend &hosting = friends[0];
    if (role != LinkRole::Guest || !hasTimeOfHost || !hosting.isKnown() || frameNumber() % each != 0 ||
        isInCutscene()) {
        return;
    }
    const int32_t wanted = hosting.state().minutes;
    const TimeOfDay now = World::time();
    const int32_t ahead = (wanted - ((now.hour * 60) + now.minute) + day) % day;
    if (ahead > slack && ahead < day - slack) {
        World::setTime({.hour = wanted / 60, .minute = wanted % 60});
    }
}

const Street *street; /* what the host said about it since the last frame, or nullptr */

/* What happens to the friends is told by themselves. */
void tellAboutHost(bool isConnected) {
    if (isConnected == wasConnected) {
        return;
    }
    wasConnected = isConnected;
    log(isConnected ? "[coop] connected" : "[coop] not connected any more");
    if (!isConnected && role == LinkRole::Guest) {
        showHelp("The host is gone. Calling them again.");
    }
}

/* The vehicle that this player is in, whoever tells about it. */
Ride ownRide(const Player &player) {
    const Vehicle riding = player.vehicle();
    uint16_t id = garage.idOf(riding);
    if (id == 0) {
        id = role == LinkRole::Host ? shepherd.idOf(riding) : crowd.idOf(riding);
    }
    return id != 0 ? Ride{.vehicle = id, .seat = seatOf(player), .unused = 0} : Ride{};
}

void sendOwnState() {
    const Player player = Player::current();
    if (!player) {
        return;
    }
    if (padInput().isPressed(buttons::square) && !isMenuOpen() && !player.vehicle()) {
        jumps++;
    }
    PeerState state = ownState(jumps, {.name = ownName, .model = chosenModel(), .outfit = ownOutfit[0]});
    if (menu::natives::pedInMelee.call<bool>(player)) {
        state.flags |= PeerState::Fighting;
        state.opponent = opponentOfPlayer(player);
    }
    for (int32_t i = 0; i < mostPlayers; i++) {
        state.harm[i] = harmDone[i];
        state.given[i] = loot.given(i);
    }
    if (areKnown(needs<Chase::needs>)) {
        state.stars = static_cast<uint8_t>(player.wantedLevel());
    }
    state.waypoint = marks.waypoint();
    if (role == LinkRole::Host) {
        static HostMessage message;
        message.player = state;
        shepherd.write(message.street);
        message.street.ride = ownRide(player);
        message.street.taken = garage.taken();
        sendToPlayers(message);
    } else {
        GuestMessage message = {};
        message.player = state;
        crowd.write(message);
        garage.write(message.vehicle);
        message.ride = ownRide(player);
        if (garage.taken() != 0) {
            message.taken = garage.taken();
        }
        sendToPlayers(message);
    }
}

/* Those who stand for each player here, by their number. */
List<const Person> playersHere() {
    static Person players[mostPlayers];
    for (int32_t i = 0; i < mostPlayers; i++) {
        players[i] = i == ownPlayer() ? Person(Player::current().handle()) : friends[i].person();
    }
    return players;
}

/* Returns what the player said last, or nullptr. The host also speaks of the streets, and the guests of what they did
 * there. */
const PeerState *readPlayer(int32_t player) {
    if (player == 0) {
        static HostMessage message;
        const uint32_t number = isPlayerHere(player) ? readFromPlayer(player, message) : 0;
        if (number == 0) {
            return nullptr;
        }
        if (role == LinkRole::Guest && number != streetNumber && message.street.makesSense() &&
            message.player.makesSense()) {
            streetNumber = number;
            rides[player] = message.street.ride;
            taken[player] = message.street.taken;
            street = &message.street;
        }
        return &message.player;
    }
    static GuestMessage message;
    if (!isPlayerHere(player) || readFromPlayer(player, message) == 0) {
        return nullptr;
    }
    if (!message.player.makesSense()) {
        return nullptr;
    }
    rides[player] = message.ride;
    taken[player] = message.taken;
    garage.hear(player, message.vehicle, message.player.place());
    if (role == LinkRole::Host && friends[player].isKnown()) {
        shepherd.takeHarm(player, message.harm, friends[player].person());
    }
    return &message.player;
}

Vehicle vehicleOf(uint16_t id) {
    if (id >= firstOwnVehicle) {
        return garage.vehicle(id);
    }
    return role == LinkRole::Host ? shepherd.vehicle(id) : crowd.vehicle(id);
}

Company companyOf(int32_t player) {
    const Ride &ride = rides[player];
    return {.opponent = opponentOf(player), .vehicle = vehicleOf(ride.vehicle), .seat = ride.seat};
}

/* Whoever takes the wheel decides where a vehicle is. The others stay in their seats meanwhile. */
void handOver() {
    constexpr float longEnough = 2.0F; /* seconds */
    const auto ownId = static_cast<uint16_t>(firstOwnVehicle + ownPlayer());
    bool isOwnTaken = false;
    for (int32_t player = 0; player < mostPlayers; player++) {
        const Vehicle vehicle = isPlayerHere(player) ? vehicleOf(taken[player]) : Vehicle();
        if (!vehicle || player == ownPlayer()) {
            continue;
        }
        if (role == LinkRole::Host && taken[player] < firstOwnVehicle) {
            if (garage.adopt(player, vehicle)) {
                shepherd.giveAway(taken[player]);
            }
        } else if (role == LinkRole::Guest && taken[player] == ownId) {
            isOwnTaken = true;
            if (player == 0) {
                crowd.offer(vehicle);
            } else if (garage.adopt(player, vehicle)) {
                garage.giveOwn();
            }
        }
    }
    ownTakenFor = isOwnTaken ? ownTakenFor + frameSeconds() : 0.0F;
    if (ownTakenFor > longEnough) {
        ownTakenFor = 0.0F;
        garage.removeOwn(); /* it is not to be seen here where they drive it */
    }
}

/* After the streets, as those may have become the place of the own one. */
void updateVehicles() {
    if (!areKnown(needs<Garage::needs>)) {
        return;
    }
    const auto ownId = static_cast<uint16_t>(firstOwnVehicle + ownPlayer());
    if (role == LinkRole::Guest && crowd.idOf(garage.vehicle(ownId)) != 0) {
        garage.giveOwn();
    }
    garage.update(role == LinkRole::Guest, crowd.idOf(Player::current().vehicle()) != 0);
}

void updatePassenger() {
    if (!areKnown(needs<Passenger::needs>)) {
        return;
    }
    Passenger::Lift lifts[mostPlayers];
    for (int32_t i = 0; i < mostPlayers; i++) {
        if (friends[i].isKnown() && rides[i].seat == seats::driver) {
            lifts[i] = {.vehicle = vehicleOf(rides[i].vehicle), .name = friends[i].name()};
        }
    }
    passenger.update(lifts);
}

bool isBeside(int32_t player) {
    constexpr float near = 250.0F; /* metres: somebody may wait outside in the car */
    return friends[player].isKnown() && Player::current().distanceTo(friends[player].state().place()) < near;
}

void shareMoney() {
    if (!areKnown(needs<Loot::needs>)) {
        return;
    }
    bool isNear[mostPlayers];
    for (int32_t i = 0; i < mostPlayers; i++) {
        isNear[i] = sharesMoney && isBeside(i);
    }
    loot.update(isNear);
}

void sharePolice() {
    if (!sharesPolice || !areKnown(needs<Chase::needs>) || isInCutscene()) {
        return;
    }
    if (role == LinkRole::Host) {
        chase.report(shepherd.takeCrimes());
    }
    int32_t stars[mostPlayers];
    for (int32_t i = 0; i < mostPlayers; i++) {
        stars[i] = isBeside(i) ? friends[i].state().stars : -1;
    }
    chase.update(stars, role == LinkRole::Guest && crowd.isShown());
}

void updateMap() {
    Marks::Spot spots[mostPlayers];
    for (int32_t i = 0; i < mostPlayers; i++) {
        if (friends[i].isKnown()) {
            spots[i] = {.isKnown = true, .place = friends[i].state().place(), .waypoint = friends[i].state().waypoint};
        }
    }
    if (hasFriendsOnMap && areKnown(needs<Marks::friendNeeds>)) {
        marks.showFriends(spots);
    } else {
        marks.hideFriends();
    }
    if (!sharesWaypoint || !areKnown(needs<Marks::waypointNeeds>)) {
        marks.stopSharing();
    } else if (!Player::isTeleporting() && !isInCutscene()) {
        marks.shareWaypoint(spots);
    }
}

void updateStreets() {
    if (role == LinkRole::Host) {
        if (areKnown(needs<Shepherd::needs>)) {
            Vehicle theirs[mostPlayers];
            for (int32_t i = 0; i < mostPlayers; i++) {
                theirs[i] = garage.vehicle(static_cast<uint16_t>(firstOwnVehicle + i));
            }
            shepherd.update(playersHere(), theirs);
        }
    } else if (!hasStreetsOfHost || !areKnown(needs<Crowd::needs>)) {
        crowd.leave();
    } else {
        crowd.update(street, playersHere());
    }
    street = nullptr;
}

void updateLook() {
    disguise.update(isShownHere ? Disguise::Look{.model = chosenModel(), .outfit = ownOutfit[0]} : Disguise::Look());
}

void update() {
    updateLook();
    if (role == LinkRole::Off) {
        return;
    }
    if (role == LinkRole::Host && ownCode[0] == '\0') {
        TextWriter(ownCode).append(linkCode());
    }
    const bool isConnected = linkStatus() == LinkStatus::Connected;
    if (isConnected) {
        sendOwnState();
    }
    for (int32_t player = 0; player < mostPlayers; player++) {
        Friend &each = friends[player];
        const PeerState *const newest = readPlayer(player);
        each.update(player, newest, companyOf(player));
        if (!isPlayerHere(player)) {
            garage.leave(player);
            loot.leave(player);
            rides[player] = {};
            taken[player] = 0;
        } else if (newest && each.isKnown() && ownPlayer() >= 0 && ownPlayer() < mostPlayers) {
            loot.hear(player, each.state().given[ownPlayer()]);
        }
        if (const int32_t harm = each.harmDone(); harm > 0) {
            harmDone[player] = static_cast<uint16_t>(harmDone[player] + harm);
            logHarm("[coop] hit player ", player, harm);
        }
        takeHarm(player, each.harmTaken());
    }
    shield(isAnybodyKnown() ? Player::current() : Person());
    if (isConnected) {
        handOver();
        updateStreets();
        updateVehicles();
        updatePassenger();
        shareMoney();
        sharePolice();
        updateMap();
    } else {
        crowd.leave();
        shepherd.forget();
        garage.leave();
        passenger.forget();
        chase.forget();
        marks.hideFriends();
        marks.stopSharing();
    }
    followTimeOfHost();
    tellAboutHost(isConnected);
}

/* To the next one each time. */
void goToFriend() {
    constexpr float beside = 1.5F; /* metres */
    for (int32_t i = 1; i <= mostPlayers; i++) {
        const int32_t player = (visited + i) % mostPlayers;
        const Friend &wanted = friends[player];
        if (!wanted.isKnown()) {
            continue;
        }
        if (!Player::teleport(wanted.state().place() + Vec3{.x = beside}, Arrival::OnFloor)) {
            showProblem("You are still on your way.");
            return;
        }
        visited = player;
        showHelp({"Going to {1}.", Name{wanted.name()}});
        return;
    }
    showProblem("No friend is here.");
}

/* --- The page -------------------------------------------------------------------------------- */

void writeStatus(TextWriter &out) {
    out.write(textOf(linkStatus()));
}

void writeTyped(TextWriter &out, const char *text) {
    out.append(text[0] != '\0' ? text : "--");
}

template <int32_t player> void writePlayer(TextWriter &out) {
    if (linkStatus() == LinkStatus::Connected && player == ownPlayer()) {
        out.write("You");
        return;
    }
    const Friend &shown = friends[player];
    if (!shown.isHere()) {
        out.append("--");
        return;
    }
    out.append(Name{shown.name()});
    if (const int32_t ping = linkPing(player); ping > 0) {
        out.append(", ", ping, " ms");
    }
}

constexpr Setting settings[] = {
    {"link_host_address", hostAddress},
    {"link_host_code", hostCode},
    {"link_own_code", ownCode},
    {"link_name", ownName},
    {"link_model", ownModel},
    {"link_outfit", ownOutfit},
    {"link_look_here", isShownHere, true},
    {"link_can_be_hurt", canBeHurt, true},
    {"link_time_of_host", hasTimeOfHost, true},
    {"link_streets_of_host", hasStreetsOfHost, true},
    {"link_share_money", sharesMoney, true},
    {"link_share_police", sharesPolice, true},
    {"link_friends_on_map", hasFriendsOnMap, true},
    {"link_share_waypoint", sharesWaypoint, true},
};

constexpr auto onlineNeeds =
    needs<Friend::needs, menu::natives::pedInMelee, menu::natives::pedMeleeTarget, menu::natives::entityHurtByGroup,
          addresses::clock, natives::timeSet>;

constexpr Item items[] = {
    Info("Connection", writeStatus),
    Action("Disconnect", endOnline),
    Action("Go to a friend", goToFriend).needs(needs<Player::teleportNeeds>).about("Each time to the next one"),
    Section("Who is here"),
    Info("Host", writePlayer<0>).about("The delay is there and back. Up to 100 ms feels right"),
    Info("Player 2", writePlayer<1>),
    Info("Player 3", writePlayer<2>),
    Info("Player 4", writePlayer<3>),
    Section("You"),
    Info("Name", [](TextWriter &out) { writeTyped(out, ownName); }),
    Action("Type your name", typeName).needs(needs<typingNeeds>),
    Submenu("Character", charactersPage)
        .shows(writeCharacter)
        .about("For you and your friends. The story goes on with whom you play; a few faces may look odd on you"),
    Submenu("Outfit", outfitsPage)
        .shows(writeOutfit)
        .needs(needs<addresses::outfitFind>)
        .about("Ready-made clothes that the game has for this character"),
    Toggle("See myself like that", isShownHere)
        .needs(needs<Disguise::needs>)
        .about("When this is off, only your friends see your character and outfit"),
    Section("Together"),
    Toggle("Friends can hurt me", canBeHurt)
        .about("Their blows, shots and cars. It can kill you, and that ends a mission, so switch it off for those"),
    Toggle("Time of the host", hasTimeOfHost).about("When you go to a friend, it gets as late as it is there"),
    Toggle("Streets of the host", hasStreetsOfHost)
        .needs(needs<Crowd::needs>)
        .about("Near the host, you have their traffic and people instead of your own. Switch it off for own missions"),
    Toggle("Share the money", sharesMoney)
        .needs(needs<Loot::needs>)
        .about("Whatever you earn is split between all who are near. The others decide the same about theirs"),
    Toggle("Share the police", sharesPolice)
        .needs(needs<Chase::needs>)
        .about("When they are after one of you, they are after all who are near"),
    Toggle("Friends on the map", hasFriendsOnMap)
        .needs(needs<Marks::friendNeeds>)
        .about("A dot for each of them, wherever they are"),
    Toggle("Share the waypoint", sharesWaypoint)
        .needs(needs<Marks::waypointNeeds>)
        .about("When one of you sets one on the map, all of you have it"),
    Section("Your friends come to you"),
    Action("Be the host", host)
        .needs(onlineNeeds)
        .about("Your router has to send UDP port 8116 to this console. At home, no router is needed"),
    Info("Your code", [](TextWriter &out) { writeTyped(out, ownCode); })
        .about("Your friends type it once, with your address. Give it to nobody else"),
    Action("Make a new code", makeNewCode),
    Section("You go to a friend"),
    Action("Join the host", join).needs(onlineNeeds),
    Info("Address", [](TextWriter &out) { writeTyped(out, hostAddress); }),
    Action("Type the address", typeAddress).needs(needs<typingNeeds>).about("Four numbers, such as 192.168.1.20"),
    Info("Code", [](TextWriter &out) { writeTyped(out, hostCode); }),
    Action("Type the code", typeCode).needs(needs<typingNeeds>),
};

bool stop() {
    endOnline();
    return disguise.stop();
}

} // namespace

void endOnline() {
    if (role != LinkRole::Off) {
        role = LinkRole::Off;
        closeLink();
        leaveFriends();
    }
}

const Feature onlineFeature = {
    .settings = settings,
    .init =
        [] {
            role = LinkRole::Off;
            wasConnected = false;
            jumps = 0;
            visited = 0;
            shielded = {};
            shieldedAt = 0;
            crowd.forget();
            shepherd.forget();
            garage.forget();
            loot.forget();
            chase.forget();
            passenger.forget();
            marks.forget();
            for (int32_t i = 0; i < mostPlayers; i++) {
                rides[i] = {};
                taken[i] = 0;
            }
            ownTakenFor = 0.0F;
            street = nullptr;
            streetNumber = 0;
            for (uint16_t &each : harmDone) {
                each = 0;
            }
            disguise.forget();
            for (Friend &each : friends) {
                each.forget();
            }
        },
    .frame = update,
    .stop = stop,
};

const Page onlinePage = {.title = "Online", .items = items};
