#include "coop/coop.hpp"

#include "coop/cast.hpp"
#include "coop/chase.hpp"
#include "coop/crowd.hpp"
#include "coop/deeds.hpp"
#include "coop/disguise.hpp"
#include "coop/friend.hpp"
#include "coop/garage.hpp"
#include "coop/hunt.hpp"
#include "coop/lead.hpp"
#include "coop/loot.hpp"
#include "coop/marks.hpp"
#include "coop/outfits.hpp"
#include "coop/passenger.hpp"
#include "coop/peer.hpp"
#include "coop/robbery.hpp"
#include "coop/shepherd.hpp"
#include "coop/street.hpp"
#include "misc/mission_list.hpp"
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
bool robsTogether;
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
Lead lead;           /* whose streets are here */
HostLead hostLead;   /* only on the console of the host */
Visit visit;         /* of the player here, in a building */
SharedRoom room;     /* while the streets are those of another one */
Shepherd shepherd;   /* while others have those of this console */
Crowd crowd;         /* while they are those of another one */
uint32_t streetNumbers[mostPlayers]; /* of the last message with the streets, from each player */
Ride rides[mostPlayers];             /* also that of the player here */
bool isOnMission;                    /* the host, on their own console */
float vehicleToldFor;                /* seconds since the others know the parts of the own vehicle */
uint16_t vehicleTold;                /* its number */
uint32_t vehicleToldTo;              /* a bit for each player */
uint16_t taken[mostPlayers]; /* the id of a vehicle that each player drives away with, or 0 */
float ownTakenFor;           /* seconds since somebody drove away with the one of this player */
Garage garage;
Deeds deeds;              /* of the player here */
Person foes[mostPlayers]; /* on the streets of this console, whom those who stand for the friends cannot hurt */
Loot loot;
Chase chase;
Hunt hunt; /* of the friends, on the streets of this console */
Robbery robbery;
Passenger passenger;
Marks marks;

void shield(const Person &player);
void shieldFoes();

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
    for (const CastOutfit &outfit : castOutfits) {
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
    for (const CastOutfit &outfit : castOutfits) {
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
    hunt.leave();
    shepherd.forget();
    garage.leave();
    passenger.forget();
    chase.forget();
    robbery.leave();
    marks.hideFriends();
    marks.stopSharing();
    lead.forget();
    visit.forget();
    room.forget();
    hostLead.forget();
    isOnMission = false;
    vehicleToldFor = 0.0F;
    ownTakenFor = 0.0F;
    for (int32_t i = 0; i < mostPlayers; i++) {
        rides[i] = {};
        taken[i] = 0;
        streetNumbers[i] = 0;
        loot.leave(i);
    }
    for (Friend &each : friends) {
        each.leave();
    }
    shieldFoes();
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
    if (opponent < mostPlayers && opponent != player) {
        return friends[opponent].person();
    }
    if (isGun(fighter.state().weapon)) {
        return {}; /* they would shoot by themselves */
    }
    const Person foe = shepherd.person(fighter.state().foe);
    return foe ? foe : crowd.person(fighter.state().foe);
}

/* The friends tell how much they hurt them, so their blows here must not do it a second time. */
void shieldFoes() {
    constexpr uint32_t each = 60; /* frames: the game forgets it */
    for (int32_t i = 0; i < mostPlayers; i++) {
        const Friend &fighter = friends[i];
        const bool fights = fighter.isKnown() && fighter.state().is(PeerState::Fighting);
        const Person foe = fights ? shepherd.person(fighter.state().foe) : Person();
        const bool isNew = foe != foes[i];
        if (isNew && foes[i]) {
            menu::natives::entityHurtByGroup.call(foes[i], true, groupOfPlayer);
        }
        if (foe && (isNew || frameNumber() % each == 0)) {
            menu::natives::entityHurtByGroup.call(foe, false, groupOfPlayer);
        }
        foes[i] = foe;
    }
}

/* Somebody on the streets, by their id there, or 0. */
uint16_t foeOfPlayer(const Player &player) {
    const auto target = menu::natives::pedMeleeTarget.call<Person>(player);
    const uint16_t id = shepherd.idOf(target);
    return id != 0 ? id : crowd.idOf(target);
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

const Street *street; /* what whoever makes them said since the last frame, or nullptr */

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
        id = shepherd.idOf(riding);
    }
    if (id == 0) {
        id = crowd.idOf(riding);
    }
    return id != 0 ? Ride{.vehicle = id, .seat = seatOf(player), .unused = 0} : Ride{};
}

/* The mission is only looked for now and then, as that takes a while. */
void lookForMission() {
    constexpr uint32_t each = 60; /* frames */
    if (role == LinkRole::Host && frameNumber() % each == 0 && areKnown(needs<missionNeeds>)) {
        const bool was = isOnMission;
        isOnMission = isAnyMissionRunning();
        if (isOnMission != was) {
            log(isOnMission ? "[street] a mission: the host makes the streets of all" : "[street] no mission any more");
        }
    }
}

bool isHostOnMission() {
    return role == LinkRole::Host ? isOnMission : friends[0].isKnown() && friends[0].state().is(PeerState::OnMission);
}

/* As it comes from another console, it may be somebody who is not here. */
Travellers everybody() {
    int32_t ofHost = role == LinkRole::Host ? hostLead.leader() : 0;
    if (role == LinkRole::Guest && friends[0].isKnown()) {
        const int32_t told = friends[0].state().leader;
        ofHost = told < mostPlayers && (told == ownPlayer() || isPlayerHere(told)) ? told : 0;
    }
    return {.rides = rides, .ofHost = ofHost, .isHostOnMission = isHostOnMission()};
}

void updateHostLead() {
    if (role != LinkRole::Host) {
        return;
    }
    const int32_t leader = hostLead.leader();
    const bool isHere = leader == 0 || friends[leader].isKnown();
    const float distance = leader == 0 ? 0.0F : Player::current().distanceTo(friends[leader].state().place());
    hostLead.update(rides, isHere ? distance : -1.0F, isOnMission);
    const Player player = Player::current();
    const int32_t building = buildingAt(player.position());
    if (hostLead.leader() != 0 || isOnMission || !hasStreetsOfHost || building == 0 || player.vehicle()) {
        return;
    }
    uint32_t longest = visit.seconds() + 1; /* they have to be there for clearly longer */
    int32_t first = 0;
    for (int32_t i = 1; i < mostPlayers; i++) {
        const bool isInside = friends[i].isKnown() && !friends[i].state().is(PeerState::Riding) &&
                              buildingAt(friends[i].state().place()) == building;
        if (isInside && friends[i].state().visit() > longest) {
            longest = friends[i].state().visit();
            first = i;
        }
    }
    if (first != 0) {
        hostLead.joinGuest(first);
        log("[street] a guest was in this building first");
    }
}

/* Whoever makes the streets may be in a building, and the player with them. */
void updateRoom() {
    const Friend &leader = friends[lead.leader()];
    const Player player = Player::current();
    if (!leader.isKnown() || !player || Player::isTeleporting()) {
        room.forget();
        return;
    }
    const Vec3 place = leader.state().place();
    room.update({
        .own = player.vehicle() ? 0 : buildingAt(player.position()),
        .theirs = leader.state().is(PeerState::Riding) ? 0 : buildingAt(place),
        .distance = player.distanceTo(place),
    });
}

bool isOwnLead() {
    return lead.leader() == ownPlayer();
}

/* The host always tells, as nobody else would for those on foot. */
bool hasFollowers() {
    return role == LinkRole::Host || isFollowed(ownPlayer(), everybody());
}

/* The parts of the own vehicle do not fit beside the streets, so everybody has to know them before. */
bool isVehicleTold() {
    constexpr float longEnough = 1.0F; /* seconds */
    uint32_t players = 0;
    for (int32_t i = 0; i < mostPlayers; i++) {
        players |= isPlayerHere(i) ? 1U << static_cast<uint32_t>(i) : 0U;
    }
    const bool isNew = (players & ~vehicleToldTo) != 0 || vehicleTold != garage.ownNumber();
    vehicleToldTo = players;
    vehicleTold = garage.ownNumber();
    vehicleToldFor = isNew ? 0.0F : vehicleToldFor + frameSeconds();
    return role == LinkRole::Host || vehicleToldFor >= longEnough;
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
        state.foe = state.opponent == PeerState::nobody ? foeOfPlayer(player) : uint16_t{0};
    }
    deeds.tell(state);
    if (robsTogether && areKnown(needs<Robbery::needs>)) {
        robbery.tell(state);
    }
    for (int32_t i = 0; i < mostPlayers; i++) {
        state.harm[i] = harmDone[i];
        state.given[i] = loot.given(i);
    }
    if (areKnown(needs<Chase::needs>)) {
        state.stars = static_cast<uint8_t>(player.wantedLevel());
    }
    state.waypoint = marks.waypoint();
    lookForMission();
    if (isOnMission) {
        state.flags |= PeerState::OnMission;
    }
    const Ride ride = ownRide(player);
    if (const int32_t own = ownPlayer(); own >= 0 && own < mostPlayers) {
        rides[own] = ride;
    }
    visit.update(player.vehicle() ? 0 : buildingAt(player.position()));
    state.flags |= visit.seconds() << PeerState::visitShift;
    updateHostLead();
    state.leader = static_cast<uint8_t>(hostLead.leader());
    static OwnVehicle vehicle;
    garage.write(vehicle);
    const bool isTold = isVehicleTold();
    if (isOwnLead() && hasFollowers() && isTold) {
        static StreetMessage message;
        message.player = state;
        message.vehicle = vehicle;
        shepherd.write(message.street);
        message.street.ride = ride;
        message.street.taken = garage.taken();
        sendToPlayers(message);
    } else {
        PlayerMessage message = {};
        message.player = state;
        crowd.write(message);
        message.vehicle = vehicle;
        message.ride = ride;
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

/* Whoever makes the streets speaks of them too. */
const PeerState *readLeader(int32_t player) {
    static StreetMessage message;
    static Street newest; /* the message of the next player takes the place of this one */
    const uint32_t number = readFromPlayer(player, message);
    if (number == 0) {
        return nullptr;
    }
    if (message.street.makesSense() && message.player.makesSense()) {
        rides[player] = message.street.ride;
        taken[player] = message.street.taken;
        if (player != 0) {
            garage.hearPlace(player, message.vehicle, message.player.place());
        }
        if (player == lead.leader() && number != streetNumbers[player]) {
            newest = message.street;
            street = &newest;
        }
        streetNumbers[player] = number;
    }
    return &message.player;
}

/* Returns what the player said last, or nullptr. */
const PeerState *readPlayer(int32_t player) {
    static PlayerMessage message;
    if (!isPlayerHere(player) || player == ownPlayer()) {
        return nullptr;
    }
    if (readFromPlayer(player, message) == 0) {
        return readLeader(player);
    }
    if (!message.player.makesSense()) {
        return nullptr;
    }
    rides[player] = message.ride;
    taken[player] = message.taken;
    if (player != 0) {
        garage.hear(player, message.vehicle, message.player.place());
    }
    if (friends[player].isKnown()) {
        shepherd.takeHarm(player, message.harm, friends[player].person());
    }
    return &message.player;
}

Vehicle vehicleOf(uint16_t id) {
    if (id >= firstOwnVehicle) {
        return garage.vehicle(id);
    }
    const Vehicle shared = shepherd.vehicle(id);
    return shared ? shared : crowd.vehicle(id);
}

Company companyOf(int32_t player) {
    const Ride &ride = rides[player];
    return {.opponent = opponentOf(player), .vehicle = vehicleOf(ride.vehicle), .seat = ride.seat};
}

/* Whoever takes the wheel decides where a vehicle is. The others stay in their seats meanwhile. */
void handOver() {
    constexpr float longEnough = 3.0F; /* seconds: the streets may have to become those of the host first */
    const auto ownId = static_cast<uint16_t>(firstOwnVehicle + ownPlayer());
    bool isOwnTaken = false;
    for (int32_t player = 0; player < mostPlayers; player++) {
        const Vehicle vehicle = isPlayerHere(player) ? vehicleOf(taken[player]) : Vehicle();
        if (!vehicle || player == ownPlayer()) {
            continue;
        }
        if (taken[player] < firstOwnVehicle) {
            if (player != 0 && shepherd.vehicle(taken[player]) && garage.adopt(player, vehicle)) {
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
    chase.report(shepherd.takeCrimes());
    int32_t stars[mostPlayers];
    for (int32_t i = 0; i < mostPlayers; i++) {
        stars[i] = isBeside(i) ? friends[i].state().stars : -1;
    }
    chase.update(stars, crowd.isShown() ? lead.leader() : -1);
}

void robTogether() {
    if (!robsTogether || !areKnown(needs<Robbery::needs>)) {
        robbery.leave();
        return;
    }
    robbery.setMission(isHostOnMission());
    robbery.setCopies(room.isShared() && crowd.isShown() ? &crowd : nullptr);
    robbery.update();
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

/* The others have those of this console. */
void shareStreets() {
    if (!hasFollowers() || !areKnown(needs<Shepherd::needs>)) {
        hunt.leave();
        shepherd.forget();
        return;
    }
    Vehicle theirs[mostPlayers];
    for (int32_t i = 0; i < mostPlayers; i++) {
        theirs[i] = garage.vehicle(static_cast<uint16_t>(firstOwnVehicle + i));
    }
    int32_t stars[mostPlayers] = {};
    for (int32_t i = 0; sharesPolice && i < mostPlayers; i++) {
        stars[i] = isBeside(i) ? friends[i].state().stars : 0;
    }
    shepherd.setStars(stars);
    shepherd.setRobbery(&robbery);
    shepherd.update(playersHere(), theirs);
    if (sharesPolice && !isInCutscene() && areKnown(needs<Hunt::needs>)) {
        hunt.update(playersHere(), stars);
    } else {
        hunt.leave();
    }
}

void updateStreets() {
    const int32_t wanted = leaderOf(ownPlayer(), everybody());
    /* Whoever made them has to hear first that a guest drives away with one of the vehicles. */
    if (!crowd.isTaking() || role == LinkRole::Host || wanted != ownPlayer()) {
        lead.update(wanted);
    }
    if (isOwnLead()) {
        room.forget();
        crowd.release();
        shareStreets();
    } else {
        hunt.leave();
        shepherd.forget();
        if (hasStreetsOfHost && areKnown(needs<Crowd::needs>)) {
            updateRoom();
            crowd.shareRooms(isHostOnMission() ? Crowd::Rooms::Theirs
                             : room.isShared() ? Crowd::Rooms::Together
                                               : Crowd::Rooms::Own);
            crowd.update(street, playersHere());
        } else {
            room.forget();
            crowd.leave();
        }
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
            rides[player] = player == ownPlayer() ? rides[player] : Ride();
            taken[player] = 0;
        } else if (newest && each.isKnown() && ownPlayer() >= 0 && ownPlayer() < mostPlayers) {
            loot.hear(player, each.state().given[ownPlayer()]);
            robbery.hear(player, each.state());
        }
        if (const int32_t harm = each.harmDone(); harm > 0) {
            harmDone[player] = static_cast<uint16_t>(harmDone[player] + harm);
            logHarm("[coop] hit player ", player, harm);
        }
        takeHarm(player, each.harmTaken());
    }
    shield(isAnybodyKnown() ? Player::current() : Person());
    shieldFoes();
    if (isConnected) {
        handOver();
        updateStreets();
        updateVehicles();
        updatePassenger();
        shareMoney();
        sharePolice();
        robTogether();
        updateMap();
    } else {
        crowd.leave();
        hunt.leave();
        shepherd.forget();
        garage.leave();
        passenger.forget();
        chase.forget();
        robbery.leave();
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
    {"link_rob_together", robsTogether, true},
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
        .about("Their blows, shots and cars. That can kill you, so switch it off for missions"),
    Toggle("Time of the host", hasTimeOfHost).about("When you go to a friend, it gets as late as it is there"),
    Toggle("Streets of the host", hasStreetsOfHost)
        .needs(needs<Crowd::needs>)
        .about("Near the host, you have their traffic and people. Switch it off for missions of your own"),
    Toggle("Share the money", sharesMoney)
        .needs(needs<Loot::needs>)
        .about("Whatever you earn is split between all who are near. The others decide the same about theirs"),
    Toggle("Share the police", sharesPolice)
        .needs(needs<Chase::needs>)
        .about("When they are after one of you, they are after all who are near"),
    Toggle("Rob places together", robsTogether)
        .needs(needs<Robbery::needs>)
        .about("Whoever one of you frightens in a building is afraid for all of you"),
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
            hunt.forget();
            shepherd.forget();
            garage.forget();
            deeds.forget();
            for (Person &foe : foes) {
                foe = {};
            }
            loot.forget();
            chase.forget();
            robbery.forget();
            passenger.forget();
            marks.forget();
            for (int32_t i = 0; i < mostPlayers; i++) {
                rides[i] = {};
                taken[i] = 0;
            }
            ownTakenFor = 0.0F;
            street = nullptr;
            for (uint32_t &number : streetNumbers) {
                number = 0;
            }
            lead.forget();
            visit.forget();
            room.forget();
            isOnMission = false;
            vehicleToldFor = 0.0F;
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
