#include "coop/shepherd.hpp"

#include "common/fight.hpp"
#include "coop/arms.hpp"
#include "coop/glide.hpp"
#include "coop/robbery.hpp"

using namespace ol;

namespace {

constexpr float farthest = 130.0F; /* metres */
constexpr float farthestOnFoot = 90.0F;
constexpr float staysFor = 25.0F; /* metres that a new one has to be nearer, so that they do not change all the time */
constexpr float ofMission = 60.0F; /* metres that they count as nearer */
constexpr float atTheWheel = 2.0F * farthest; /* before all others, or their vehicle would drive without anybody */
constexpr float notWanted = 1.0e9F;

bool hasMove(const Street &part, uint16_t id) {
    for (int32_t i = 0; i < part.moveCount; i++) {
        if (part.moves[i].id == id) {
            return true;
        }
    }
    return false;
}

/* Among the first ones. */
bool hasLook(const Street &part, int32_t count, uint16_t id) {
    for (int32_t i = 0; i < count; i++) {
        if (part.looks[i].id == id) {
            return true;
        }
    }
    return false;
}

} // namespace

int8_t seatOf(const Person &person) {
    return static_cast<int8_t>(menu::natives::pedSeat.call<int32_t>(person));
}

void Shepherd::forget() {
    for (Shared &shared : shared_) {
        callBack(shared);
        shared = {};
    }
    for (Person &each : players_) {
        each = {};
    }
    for (Vehicle &each : theirs_) {
        each = {};
    }
    examined_ = 0;
    nextMove_ = 0;
    nextLook_ = 0;
    untilCount_ = 0.0F;
    isPeoplesTurn_ = false;
    untilPart_ = 0.0F;
    crimes_ = 0;
    told_ = 0;
    toldPolice_ = 0;
    untilPolice_ = 0.0F;
    setStars({});
    part_ = {};
}

bool Shepherd::isShared(EntityKind kind, uintptr_t object) const {
    for (const Shared &shared : shared_) {
        if (shared.look.id != 0 && (shared.look.kind == StreetLook::Vehicle) == (kind == EntityKind::Vehicle) &&
            shared.entity.object() == object) {
            return true;
        }
    }
    return false;
}

/* The lowest ones are the best, and notWanted is never one of them: the nearest ones, and those of a mission before the
 * others. */
float Shepherd::scoreOf(EntityKind kind, uintptr_t object, const Vec3 &center) const {
    const bool isVehicle = kind == EntityKind::Vehicle;
    const float distance = objectPosition(object).distance(center);
    if (distance > farthest || isRemoved(object)) {
        return notWanted;
    }
    const bool wasShared = isShared(kind, object);
    const float score = distance - (isFromMission(object) ? ofMission : 0.0F) - (wasShared ? staysFor : 0.0F);
    const Entity entity = Entity::of(object);
    if (isVehicle) {
        const Vehicle vehicle(entity.handle());
        for (const Vehicle &each : theirs_) {
            if (each && each == vehicle) {
                return notWanted;
            }
        }
        if (isOnRails(vehicle)) {
            return notWanted;
        }
        if (vehicle == Player::current().lastVehicle()) {
            return -notWanted; /* they may come back to it */
        }
        /* The others have parked ones of their own. */
        return wasShared || !vehicle.isSeatFree(seats::driver) ? score : notWanted;
    }
    const Person person(entity.handle());
    for (const Person &each : players_) {
        if (each && each == person) {
            return notWanted;
        }
    }
    if (const Vehicle riding = person.vehicle(); riding) {
        if (idOf(riding) == 0) {
            return notWanted;
        }
        return seatOf(person) == seats::driver ? score - atTheWheel : score;
    }
    return distance < farthestOnFoot && person.isOut() ? score : notWanted;
}

void Shepherd::choose(EntityKind kind, List<Shared> places, List<Candidate> best) {
    const Vec3 center = Player::current().position();
    for (Candidate &each : best) {
        each = {.object = 0, .score = notWanted};
    }
    for (const uintptr_t object : EntityList(kind)) {
        const float score = scoreOf(kind, object, center);
        int32_t place = best.size();
        while (place > 0 && score < best[place - 1].score) {
            place--;
        }
        if (place == best.size()) {
            continue;
        }
        for (int32_t i = best.size() - 1; i > place; i--) {
            best[i] = best[i - 1];
        }
        best[place] = {.object = object, .score = score};
    }
    for (Shared &shared : places) {
        const uintptr_t object = shared.look.id != 0 ? shared.entity.object() : 0;
        shared.isWanted = false;
        for (const Candidate &each : best) {
            shared.isWanted = shared.isWanted || (object != 0 && each.object == object);
        }
        if (!shared.isWanted) {
            callBack(shared);
            shared = {};
        }
    }
    for (const Candidate &each : best) {
        if (each.object != 0 && !isShared(kind, each.object)) {
            take(each.object, kind, places);
        }
    }
}

void Shepherd::takeNextId() {
    const int32_t own = ownPlayer();
    const int32_t before = own > 0 && own < mostPlayers ? own * idsOfEach : 0; /* those of the players before */
    const bool isOneOfOwn = lastId_ > before && lastId_ < before + idsOfEach - 1;
    lastId_ = static_cast<uint16_t>(isOneOfOwn ? lastId_ + 1 : before + 1);
}

void Shepherd::take(uintptr_t object, EntityKind kind, List<Shared> places) {
    for (Shared &shared : places) {
        if (shared.look.id != 0) {
            continue;
        }
        const Entity entity = Entity::of(object);
        if (!entity.handle() || entity.kind() != kind) {
            return;
        }
        takeNextId();
        shared = {};
        shared.entity = entity;
        shared.isWanted = true;
        shared.look.id = lastId_;
        shared.look.kind = kind == EntityKind::Vehicle ? StreetLook::Vehicle : StreetLook::Person;
        shared.look.model = entity.model();
        if (kind == EntityKind::Person) {
            shared.look.variant = Person(entity.handle()).outfit().variant;
            examine(shared);
        }
        return;
    }
}

/* What does not change quickly, for a few of them in each frame. */
void Shepherd::examine(Shared &shared) {
    if (shared.look.kind != StreetLook::Person || !shared.entity) {
        return;
    }
    const Person person(shared.entity.handle());
    const Vehicle riding = person.vehicle();
    shared.vehicle = idOf(riding);
    shared.isLeftOut = riding && shared.vehicle == 0;
    shared.seat = shared.vehicle != 0 ? seatOf(person) : 0;
    shared.look.weapon = weaponOf(person);
    if (shared.isVictim && !person.isAlive()) {
        shared.isVictim = false;
        crimes_ += isSeen(shared) ? 1 : 0;
    }
    chase(shared, person);
    shared.opponent = PeerState::nobody;
    float nearest = farthest;
    for (int32_t i = 0; i < mostPlayers; i++) {
        if (players_[i] && person.distanceTo(players_[i]) < nearest &&
            menu::natives::pedInCombat.call<bool>(person, players_[i])) {
            shared.opponent = static_cast<uint8_t>(i);
            nearest = person.distanceTo(players_[i]);
        }
    }
    /* They can fight several at once. */
    if (shared.target < mostPlayers && players_[shared.target] &&
        menu::natives::pedInCombat.call<bool>(person, players_[shared.target])) {
        shared.opponent = shared.target;
    }
    constexpr float stands = 1.0F; /* metres per second: whoever runs away does not cower */
    const bool isThreatened = robbery_ && robbery_->isThreatened(person) && shared.opponent == PeerState::nobody &&
                              person.velocity().length() < stands;
    shared.isCowering = isThreatened || isDoing(person, TaskKind::Cower);
}

void Shepherd::setStars(List<const int32_t> stars) {
    for (int32_t i = 0; i < mostPlayers; i++) {
        stars_[i] = i < stars.size() ? stars[i] : 0;
    }
}

static bool isOfPolice(const Person &person) {
    return menu::natives::pedGroup.isKnown() && groupOf(person) == PersonGroup::Police;
}

/* Those who are about as near share the police: each goes after whoever has the fewest of them. */
uint8_t Shepherd::targetOf(const Shared &shared, const Person &person) const {
    constexpr float reach = 60.0F;  /* metres */
    constexpr float beside = 15.0F; /* metres that somebody may be further away than the nearest one */
    if (!isOfPolice(person) || !person.isAlive() || person.vehicle()) {
        return PeerState::nobody;
    }
    float distances[mostPlayers];
    int32_t others[mostPlayers] = {}; /* of the police who go after each */
    float nearest = reach;
    for (int32_t i = 0; i < mostPlayers; i++) {
        const int32_t stars = i == ownPlayer() ? Player::current().wantedLevel() : stars_[i];
        const bool isWanted = stars > 0 && players_[i] && players_[i].isAlive();
        distances[i] = isWanted ? person.distanceTo(players_[i]) : notWanted;
        nearest = distances[i] < nearest ? distances[i] : nearest;
    }
    for (const Shared &each : shared_) {
        if (&each != &shared && each.look.id != 0 && each.target < mostPlayers) {
            others[each.target]++;
        }
    }
    const auto canBe = [&](int32_t i) { return distances[i] < reach && distances[i] <= nearest + beside; };
    uint8_t best = PeerState::nobody;
    for (int32_t i = 0; i < mostPlayers; i++) {
        const bool isBetter = best == PeerState::nobody || others[i] < others[best] ||
                              (others[i] == others[best] && distances[i] < distances[best]);
        if (canBe(i) && isBetter) {
            best = static_cast<uint8_t>(i);
        }
    }
    /* They only change their mind when it evens things out. */
    const bool stays = shared.target < mostPlayers && canBe(shared.target) && others[shared.target] <= others[best];
    return stays ? shared.target : best;
}

/* They mind everything again, and the game decides what they do. */
void Shepherd::callBack(Shared &shared) {
    if (!shared.isSent) {
        return;
    }
    shared.isSent = false;
    if (shared.entity) {
        const Person person(shared.entity.handle());
        menu::natives::pedIgnoreEvents.call(person, false);
        person.stop();
    }
}

/* The game does not know that a guest lost their stars. The police would fight them for ever, and more of them would
 * come to help. Those whom a guest gave a reason go on. */
void Shepherd::leaveInnocent(const Shared &shared, const Person &person) const {
    if (shared.upsetAt != 0 || !person.isAlive() || person.vehicle() || !isOfPolice(person)) {
        return;
    }
    for (int32_t i = 0; i < mostPlayers; i++) {
        if (i != ownPlayer() && players_[i] && stars_[i] <= 0 &&
            menu::natives::pedInCombat.call<bool>(person, players_[i])) {
            person.stop();
            return;
        }
    }
}

/* How well the police obey cannot be seen in any other way. */
void Shepherd::tellPolice() {
    constexpr float each = 5.0F; /* seconds */
    untilPolice_ -= frameSeconds();
    if (untilPolice_ > 0.0F) {
        return;
    }
    untilPolice_ = each;
    int32_t sent = 0;
    int32_t obey = 0;
    int32_t here = 0;
    for (const Shared &shared : shared_) {
        if (!shared.isSent || !shared.entity || shared.target >= mostPlayers || !players_[shared.target]) {
            continue;
        }
        const Person person(shared.entity.handle());
        sent++;
        obey += menu::natives::pedInCombat.call<bool>(person, players_[shared.target]) ? 1 : 0;
        here += menu::natives::pedInCombat.call<bool>(person, Player::current()) ? 1 : 0;
    }
    const int32_t all = (sent * most * most) + (obey * most) + here;
    if (all != toldPolice_) {
        char line[96];
        log(TextWriter(line)
                .append("[street] police sent after guests ", sent, ", fight them ", obey, ", fight the player here ",
                        here)
                .text());
        toldPolice_ = all;
    }
}

/* The game itself has them go after the player here, and sends them back there whenever they notice them. So those who
 * go after a guest mind nothing else meanwhile. */
void Shepherd::chase(Shared &shared, const Person &person) {
    constexpr uint32_t untilNext = 5 * 60; /* frames */
    const uint8_t before = shared.target;
    shared.target = targetOf(shared, person);
    if (shared.target == PeerState::nobody || shared.target == ownPlayer()) {
        callBack(shared);
        leaveInnocent(shared, person);
        return;
    }
    const bool isTooSoon = shared.chasesAt != 0 && frameNumber() - shared.chasesAt < untilNext;
    const Person &guest = players_[shared.target];
    const bool isHere = menu::natives::pedInCombat.call<bool>(person, Player::current());
    const bool obeys = shared.isSent && !isHere && menu::natives::pedInCombat.call<bool>(person, guest);
    if (shared.target == before && (isTooSoon || obeys)) {
        return;
    }
    shared.chasesAt = frameNumber();
    shared.isSent = true;
    menu::natives::pedIgnoreEvents.call(person, true);
    if (isHere) {
        person.stop(); /* or they would go on with the player here */
    }
    person.attack(guest);
}

/* One in each frame, as it takes a while. Until then the others do not hear of it, or theirs would look like any. */
void Shepherd::lookAtVehicle() {
    const bool canLook = areKnown(::needs<Vehicle::partNeeds>);
    for (int32_t i = 0; i < mostVehicles; i++) {
        Shared &shared = shared_[i];
        if (shared.look.id == 0 || shared.isLooked) {
            continue;
        }
        shared.isLooked = true;
        if (canLook) {
            const Vehicle vehicle(shared.entity.handle());
            shared.look.variant = vehicle.readyLook();
            shared.look.weapon = shared.look.variant != 0 ? vehicle.partIn(PartSlot::Respray).id : 0;
            return;
        }
    }
}

int32_t Shepherd::count() const {
    int32_t count = 0;
    for (const Shared &shared : shared_) {
        count += shared.look.id != 0 ? 1 : 0;
    }
    return count;
}

void Shepherd::update(List<const Person> players, List<const Vehicle> theirs) {
    constexpr float eachCount = 0.125F; /* seconds: the vehicles, and then the people */
    constexpr int32_t eachFrame = 6;
    static Candidate best[mostPeople];
    if (!Player::current() || Player::isTeleporting()) {
        forget();
        return;
    }
    for (int32_t i = 0; i < mostPlayers; i++) {
        players_[i] = i < players.size() ? players[i] : Person();
        theirs_[i] = i < theirs.size() ? theirs[i] : Vehicle();
    }
    untilCount_ -= frameSeconds();
    if (untilCount_ <= 0.0F) {
        untilCount_ = eachCount;
        if (isPeoplesTurn_) {
            choose(EntityKind::Person, {shared_ + mostVehicles, mostPeople}, {best, mostPeople});
        } else {
            choose(EntityKind::Vehicle, {shared_, mostVehicles}, {best, mostVehicles});
        }
        isPeoplesTurn_ = !isPeoplesTurn_;
        constexpr int32_t matters = 15;
        const int32_t now = count();
        if ((now == 0) != (told_ == 0) || now - told_ > matters || told_ - now > matters) {
            char line[64];
            log(TextWriter(line).append("[street] shares ", now).text());
            told_ = now;
        }
    }
    lookAtVehicle();
    for (int32_t i = 0; i < eachFrame; i++) {
        examined_ = (examined_ + 1) % most;
        examine(shared_[examined_]);
    }
    tellPolice();
    untilPart_ -= frameSeconds();
}

bool Shepherd::isTold(const Shared &shared) const {
    return shared.look.id != 0 && !shared.isLeftOut && shared.entity &&
           (shared.isLooked || shared.look.kind != StreetLook::Vehicle);
}

void Shepherd::writeMove(StreetMove &move, const Shared &shared, const Vec3 &origin) const {
    const Vec3 place = shared.entity.position() - origin;
    const Vec3 way = shared.entity.velocity();
    const bool isPerson = shared.look.kind == StreetLook::Person;
    uint8_t flags = 0;
    if (isPerson && !Person(shared.entity.handle()).isAlive()) {
        flags |= StreetMove::Dead;
    }
    if (shared.isCowering) {
        flags |= StreetMove::Cowering;
    }
    if (shared.opponent != PeerState::nobody) {
        flags |= StreetMove::Fighting;
    }
    move = {
        .id = shared.look.id,
        .flags = flags,
        .opponent = shared.opponent,
        .place = {},
        .way = {},
        .turn = packTurn({.forward = shared.entity.forward(), .right = shared.entity.right()}),
        .vehicle = shared.vehicle,
        .seat = shared.seat,
        .unused = 0,
    };
    packVector(move.place, place);
    packVector(move.way, way);
}

/* Those that the others do not know yet come first, twice in case that a message gets lost: the vehicles, whoever is in
 * them, and then the people on foot. Each has its place in the same part, as a look alone is of no use. */
void Shepherd::writeNew(const Vec3 &origin) {
    constexpr int32_t times = 2;
    constexpr int32_t atOnce = Street::mostLooks - 1; /* one is left for the others, whose weapon may be another one */
    constexpr int32_t ranks = 3;
    for (int32_t step = 0; step < times * ranks; step++) {
        for (Shared &shared : shared_) {
            const int32_t rank = shared.look.kind == StreetLook::Vehicle ? 0 : shared.vehicle != 0 ? 1 : 2;
            if (part_.lookCount >= atOnce) {
                return;
            }
            if (isTold(shared) && shared.toldNew == step / ranks && rank == step % ranks &&
                !hasMove(part_, shared.look.id)) {
                shared.toldNew++;
                writeMove(part_.moves[part_.moveCount++], shared, origin);
                part_.looks[part_.lookCount++] = shared.look;
            }
        }
    }
}

/* The loader sends slower than the frames go by, so each part stays for long enough to be sent. */
void Shepherd::write(Street &street) {
    constexpr float eachPart = 0.04F; /* seconds */
    if (untilPart_ <= 0.0F) {
        /* With what the last one was late, or each would wait for a whole frame more. */
        untilPart_ = untilPart_ > -eachPart ? untilPart_ + eachPart : 0.0F;
        const Player player = Player::current();
        const Vec3 origin = player.position();
        part_ = {};
        part_.origin[0] = origin.x;
        part_.origin[1] = origin.y;
        part_.origin[2] = origin.z;
        part_.total = static_cast<uint8_t>(count());
        if (const uint16_t ridden = idOf(player.vehicle()); ridden != 0) {
            part_.ride = {.vehicle = ridden, .seat = seatOf(player), .unused = 0};
        }
        writeNew(origin);
        const int32_t newLooks = part_.lookCount;
        for (int32_t i = 0; i < most && part_.moveCount < Street::mostMoves; i++) {
            const Shared &shared = shared_[nextMove_];
            nextMove_ = (nextMove_ + 1) % most;
            if (isTold(shared) && !hasMove(part_, shared.look.id)) {
                writeMove(part_.moves[part_.moveCount++], shared, origin);
            }
        }
        for (int32_t i = 0; i < most && part_.lookCount < Street::mostLooks; i++) {
            const Shared &shared = shared_[nextLook_];
            nextLook_ = (nextLook_ + 1) % most;
            if (isTold(shared) && !hasLook(part_, newLooks, shared.look.id)) {
                part_.looks[part_.lookCount++] = shared.look;
            }
        }
    }
    street = part_;
}

int32_t Shepherd::takeCrimes() {
    const int32_t crimes = crimes_;
    crimes_ = 0;
    return crimes;
}

bool Shepherd::isSeen(const Shared &victim) const {
    constexpr float inSight = 30.0F; /* metres */
    for (const Shared &shared : shared_) {
        if (&shared != &victim && shared.look.kind == StreetLook::Person && shared.entity &&
            Person(shared.entity.handle()).isAlive() && shared.entity.distanceTo(victim.entity) < inSight) {
            return true;
        }
    }
    return false;
}

/* The game does not see who did it, as nobody struck a blow or fired a shot here. So the victim, and whoever stands
 * nearby, are told to do something about it. Those of a mission go by the mission. */
void Shepherd::upset(const Shared &victim, const Person &guest) {
    constexpr float near = 12.0F;           /* metres */
    constexpr uint32_t untilNext = 5 * 60;  /* frames: they need time for it */
    if (!guest) {
        return;
    }
    for (Shared &shared : shared_) {
        const bool isBusy = shared.upsetAt != 0 && frameNumber() - shared.upsetAt < untilNext;
        if (shared.look.kind != StreetLook::Person || isBusy || !shared.entity || !shared.entity.isStreetLife()) {
            continue;
        }
        const Person person(shared.entity.handle());
        const bool isVictim = &shared == &victim;
        if (!person.isAlive() || person.vehicle() || (!isVictim && person.distanceTo(victim.entity) > near) ||
            menu::natives::pedInCombat.call<bool>(person, guest)) {
            continue;
        }
        shared.upsetAt = frameNumber();
        if (shared.look.weapon != 0) {
            person.attack(guest);
        } else {
            menu::natives::pedFlee.call(person, guest, 0, 0);
        }
    }
}

/* The game here decides whether they fall. */
void Shepherd::takeHarm(int32_t player, List<const StreetHarm> harm, const Person &guest) {
    constexpr int32_t mostAtOnce = 2 * PeerState::fullHealth;
    constexpr int32_t anywhere = -1;
    for (const StreetHarm &each : harm) {
        if (each.id == 0) {
            continue;
        }
        for (Shared &shared : shared_) {
            if (shared.look.id != each.id || shared.look.kind != StreetLook::Person) {
                continue;
            }
            uint16_t &before = shared.taken[player];
            const int32_t more = each.harm >= before ? each.harm - before : each.harm; /* or they count anew */
            before = each.harm;
            const Person person(shared.entity.handle());
            if (more == 0 || more > mostAtOnce || !person.isAlive()) {
                continue;
            }
            const int32_t points = person.maxHealth() * more / PeerState::fullHealth;
            menu::natives::pedDamage.call(person, points < 1 ? 1 : points, anywhere, guest, 0, anywhere);
            shared.isVictim = true;
            upset(shared, guest);
            char line[64];
            log(TextWriter(line).append("[street] player ", player + 1, " hurt somebody: ", more).text());
        }
    }
}

/* People of the street who are still in it get out. The players may ride along. */
void Shepherd::giveAway(uint16_t id) {
    constexpr float beside = 2.5F; /* metres */
    const Vehicle taken = vehicle(id);
    if (!taken) {
        return;
    }
    for (Shared &shared : shared_) {
        const Person rider(shared.entity.handle());
        if (shared.look.kind == StreetLook::Person && rider.vehicle() == taken) {
            const auto row = static_cast<float>(shared.seat + 1); /* 0 for the driver */
            rider.setPosition(taken.position() - (taken.right() * beside) - (taken.forward() * row));
        }
    }
    for (Shared &shared : shared_) {
        if (shared.look.id == id) {
            shared = {};
        }
    }
    log("[street] a guest drives away with a vehicle");
}

uint16_t Shepherd::idOf(const Vehicle &vehicle) const {
    for (int32_t i = 0; vehicle && i < mostVehicles; i++) {
        if (shared_[i].look.id != 0 && shared_[i].entity == vehicle) {
            return shared_[i].look.id;
        }
    }
    return 0;
}

Vehicle Shepherd::vehicle(uint16_t id) const {
    for (int32_t i = 0; id != 0 && i < mostVehicles; i++) {
        if (shared_[i].look.id == id) {
            return Vehicle(shared_[i].entity.handle());
        }
    }
    return {};
}

uint16_t Shepherd::idOf(const Person &person) const {
    for (int32_t i = mostVehicles; person && i < most; i++) {
        if (shared_[i].look.id != 0 && shared_[i].entity == person) {
            return shared_[i].look.id;
        }
    }
    return 0;
}

Person Shepherd::person(uint16_t id) const {
    for (int32_t i = mostVehicles; id != 0 && i < most; i++) {
        if (shared_[i].look.id == id) {
            return Person(shared_[i].entity.handle());
        }
    }
    return {};
}
