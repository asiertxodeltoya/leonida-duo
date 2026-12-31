#include "check.hpp"
#include "core/money_abi.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "recorded.hpp"

#include "coop/chase.hpp"
#include "coop/loot.hpp"
#include "ol/ol.hpp"

#include <cstring>

/* What friends share: money, and the police. */

using namespace ol;

namespace {

/* The game's functions for money, and the memory they use. */
constexpr uint32_t refusedRequest = 7;
constexpr uint32_t cashItem = 0x64c35a35;
constexpr uint32_t cashBalance = 0x96f2de61;

using Stack = detail::Stack;
using Plan = detail::Plan;

int64_t cash;
int64_t bank;
int32_t frees;
bool refuses;
bool needsMoreRoom;
bool hasCommitted;
bool isBankAll; /* the bank tells the cash as well, as in the game */
int64_t taken;

InventoryData bag;
Stack heap[8];
int32_t transaction;
alignas(8) uint8_t component[0x20];
alignas(8) uint8_t catalog[0xc0];
const void *catalogPointer = catalog;
uint32_t catalogItems[2][8] = {{0x11}, {cashBalance}};

template <typename T> T fieldAt(const uint8_t *data, size_t place) {
    T value;
    std::memcpy(&value, data + place, sizeof value);
    return value;
}

template <typename T> void putAt(uint8_t *data, size_t place, const T &value) {
    std::memcpy(data + place, &value, sizeof value);
}

int64_t readBalance(const InventoryData *from, uint32_t /*kind*/, uint32_t account) {
    CHECK(from == &bag);
    return account == cashBalance ? cash : isBankAll ? bank + cash : bank;
}

void add(uint32_t *request, InventoryData *to, const detail::Deposit *deposit) {
    const auto *what = reinterpret_cast<const uint8_t *>(deposit);
    const auto *reward = fieldAt<const uint8_t *>(what, 0x28);
    const auto amount = static_cast<int64_t>(fieldAt<float>(reward, 4));
    CHECK(to == &bag);
    *request = refuses ? refusedRequest : 1;
    if (refuses) {
        return;
    }
    if (fieldAt<uint32_t>(reward, 0) == cashItem) {
        cash += amount;
    } else {
        bank += amount * 2;
    }
}

bool makePlan(InventoryData * /*from*/, uint32_t /*kind*/, int64_t amount, Plan *out, const void *item,
              int32_t /*unknown*/) {
    CHECK(item == &catalogItems[1][2]);
    CHECK_EQUAL(out->capacity, 4);
    CHECK(out->stacks == out->first);
    if (needsMoreRoom) {
        out->stacks = heap;
    }
    out->stacks[0].amount = amount;
    out->stacks[0].used = 1;
    out->count = 1;
    return true;
}

void start() {
    test::start();
    test::putRest(needs<Loot::needs, Chase::needs>);
    cash = 500;
    bank = 100;
    frees = 0;
    refuses = false;
    needsMoreRoom = false;
    hasCommitted = false;
    isBankAll = false;
    putAt(fake::playerObject, 0x9c, 5U);
    putAt(component, 0x18, &bag);
    putAt(catalog, 0xb0, &catalogItems[0][0]);
    putAt(catalog, 0xb8, uint16_t{2});
    test::put(values::entityId, 0x9c);
    test::put(values::cashReward, 1);
    test::put(values::bankReward, 2);
    test::put(
        addresses::inventoryOf,
        +[](uint32_t number) { return number == 5 ? reinterpret_cast<uintptr_t>(component) : uintptr_t{0}; });
    test::put(addresses::noRequest, &refusedRequest);
    test::put(addresses::itemCatalog, &catalogPointer);
    test::put(addresses::inventoryBalance, readBalance);
    test::put(addresses::moneyAdd, add);
    test::put(addresses::moneyReward, component);
    test::put(addresses::moneyChange, component);
    test::put(addresses::moneyPlan, makePlan);
    test::put(
        addresses::moneyTransaction,
        +[](InventoryData *, int32_t, uint32_t, int32_t) -> void * { return &transaction; });
    test::put(
        addresses::moneyApply, +[](void *to, const detail::Withdrawal *withdrawal, int32_t) {
            const auto *what = reinterpret_cast<const uint8_t *>(withdrawal);
            CHECK(to == &transaction);
            taken = fieldAt<int64_t>(what, 0x28);
        });
    test::put(
        addresses::moneyCommit, +[](InventoryData *, void *what) {
            hasCommitted = what == &transaction;
            if (refuses) {
                return false;
            }
            cash -= taken;
            return true;
        });
    test::put(addresses::moneyCancel, +[](void *) {});
    test::put(addresses::moneyDiscard, +[](void *) {});
    test::put(
        addresses::gameFree, +[](void *memory) {
            CHECK(memory == heap);
            frees++;
        });
}


Loot loot;

void lootFrames(int32_t count, List<const bool> isNear) {
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        loot.update(isNear);
    }
}

constexpr bool nobody[mostPlayers] = {};
constexpr bool one[mostPlayers] = {false, true};
constexpr bool three[mostPlayers] = {false, true, true, true};

void startLoot() {
    start();
    loot.forget();
    lootFrames(100, one); /* it is at rest */
}

using Wanted = test::Recorded<natives::wantedLevel>;
using Health = test::Recorded<natives::entityHealth>;
using Set = test::Recorded<natives::wantedSet>;
using Most = test::Recorded<natives::wantedMax>;

Chase chase;

void startChase() {
    start();
    chase.forget();
    Health::use();
    Health::result = 200;
    Wanted::use();
    Set::use();
    Most::use();
    Most::result = 6;
}

void chaseFrames(int32_t count, List<const int32_t> stars, bool followsHost = false) {
    for (int32_t i = 0; i < count; i++) {
        test::frame();
        chase.update(stars, followsHost ? 0 : -1);
        if (Set::count > 0) {
            Wanted::result = Set::args[2].u;
        }
    }
}

} // namespace

TEST(whatTheyEarnIsSplit) {
    startLoot();
    cash += 600;
    lootFrames(10, one);
    cash += 401;
    lootFrames(30, one);
    CHECK_EQUAL(cash, 1501); /* there may be more to come */
    lootFrames(120, one);
    CHECK_EQUAL(cash, 1001);
    CHECK_EQUAL(loot.given(1), 500U);
    CHECK_EQUAL(loot.given(2), 0U);
    lootFrames(300, one);
    CHECK_EQUAL(cash, 1001);
    cash += 400;
    lootFrames(120, three);
    CHECK_EQUAL(cash, 1101);
    CHECK_EQUAL(loot.given(1), 600U);
    CHECK_EQUAL(loot.given(3), 100U);
}

TEST(moneyThatIsInBothNumbersCountsOnce) {
    startLoot();
    isBankAll = true;
    lootFrames(200, nobody);
    cash += 600;
    lootFrames(200, one);
    CHECK_EQUAL(cash, 800);
    CHECK_EQUAL(loot.given(1), 300U);
    loot.hear(1, 0);
    loot.hear(1, 107);
    lootFrames(300, one);
    CHECK_EQUAL(cash, 907);
    CHECK_EQUAL(loot.given(1), 300U);
    cash += 200; /* from the bank into the pocket */
    bank -= 200;
    lootFrames(200, one);
    CHECK_EQUAL(loot.given(1), 300U);
}

TEST(aloneTheyKeepIt) {
    startLoot();
    cash += 600;
    lootFrames(120, nobody);
    lootFrames(120, one); /* also when somebody comes later */
    CHECK_EQUAL(cash, 1100);
    CHECK_EQUAL(loot.given(1), 0U);
}

TEST(theyKeepItWhenTheGameRefuses) {
    startLoot();
    refuses = true;
    cash += 600;
    lootFrames(120, one);
    CHECK_EQUAL(cash, 1100);
    CHECK_EQUAL(loot.given(1), 0U);
}

TEST(theirPartIsAddedOnceAndNotSplitAgain) {
    startLoot();
    loot.hear(1, 5000); /* from before */
    lootFrames(120, one);
    CHECK_EQUAL(cash, 500);
    for (int32_t i = 0; i < 200; i++) {
        loot.hear(1, 5250);
        lootFrames(1, one);
    }
    CHECK_EQUAL(cash, 750);
    CHECK_EQUAL(loot.given(1), 0U);
    lootFrames(200, one);
    CHECK_EQUAL(cash, 750);
    loot.hear(1, 0); /* they started anew */
    lootFrames(120, one);
    CHECK_EQUAL(cash, 750);
}

TEST(whatIsThereTwiceForAMomentIsNoEarning) {
    startLoot();
    loot.hear(1, 0);
    loot.hear(1, 100);
    lootFrames(1, one);
    CHECK_EQUAL(cash, 600);
    lootFrames(3, one);
    cash += 100; /* the game puts two stacks together */
    lootFrames(3, one);
    cash -= 100;
    lootFrames(300, one);
    cash += 70;
    lootFrames(5, one);
    cash -= 70;
    lootFrames(300, one);
    CHECK_EQUAL(cash, 600);
    CHECK_EQUAL(loot.given(1), 0U);
}

TEST(aPartIsNeverSplitEvenIfTheGameAddsMore) {
    startLoot();
    loot.hear(1, 0);
    loot.hear(1, 100);
    lootFrames(1, one);
    cash += 100;
    lootFrames(300, one);
    CHECK_EQUAL(cash, 700);
    CHECK_EQUAL(loot.given(1), 0U);
    cash += 100; /* and this is earned */
    lootFrames(200, one);
    CHECK_EQUAL(loot.given(1), 50U);
}

TEST(theyGetItLaterWhenTheGameRefuses) {
    startLoot();
    loot.hear(1, 0);
    refuses = true;
    loot.hear(1, 250'000);
    lootFrames(120, one);
    CHECK_EQUAL(cash, 500);
    refuses = false;
    lootFrames(900, one);
    CHECK_EQUAL(cash, 250'500);
}

TEST(theWayToTheBankIsNoEarning) {
    startLoot();
    cash -= 300;
    lootFrames(20, one);
    bank += 300;
    lootFrames(200, one);
    CHECK_EQUAL(loot.given(1), 0U);
    cash -= 100; /* and what was spent long ago does not count */
    lootFrames(200, one);
    cash += 100;
    lootFrames(200, one);
    CHECK_EQUAL(loot.given(1), 50U);
}

TEST(thePoliceAreAfterAll) {
    startChase();
    const int32_t calm[] = {-1, 0, -1, -1};
    const int32_t wanted[] = {-1, 3, -1, -1};
    chaseFrames(10, calm);
    CHECK_EQUAL(Set::count, 0);
    chaseFrames(10, wanted);
    CHECK_EQUAL(Set::args[2].i, 3);
    const int32_t calls = Set::count;
    Set::args[2].i = 0;
    Wanted::result = 0; /* the player here got away */
    chaseFrames(100, wanted);
    CHECK_EQUAL(Set::count, calls);
}

TEST(aGuestGetsAwayWithTheHost) {
    startChase();
    const int32_t wanted[] = {4, -1, -1, -1};
    const int32_t calm[] = {0, -1, -1, -1};
    chaseFrames(5, wanted, true);
    CHECK_EQUAL(Wanted::result, 4U);
    chaseFrames(300, wanted, true);
    CHECK_EQUAL(Wanted::result, 4U);
    chaseFrames(300, calm, true);
    CHECK_EQUAL(Wanted::result, 0U);
}

TEST(theHostHearsWhatAGuestDid) {
    startChase();
    const int32_t calm[] = {0, -1, -1, -1};
    chaseFrames(10, calm, true);
    Set::args[2].i = 2;
    Wanted::result = 2;
    chaseFrames(60, calm, true); /* the host does not know yet */
    CHECK_EQUAL(Wanted::result, 2U);
}

TEST(thePoliceComeForWhatAGuestDid) {
    startChase();
    const int32_t calm[] = {-1, 0, -1, -1};
    chaseFrames(5, calm);
    CHECK_EQUAL(Set::count, 0);
    chase.report(1);
    chaseFrames(5, calm);
    CHECK_EQUAL(Wanted::result, 1U);
    CHECK_EQUAL(Set::count, 1);
    chase.report(2);
    chaseFrames(5, calm);
    CHECK_EQUAL(Wanted::result, 2U);
    chase.report(50);
    chaseFrames(5, calm);
    CHECK_EQUAL(Wanted::result, 3U);
    Set::args[2].i = 0; /* they got away */
    chaseFrames(60, calm);
    CHECK_EQUAL(Wanted::result, 0U);
    chase.report(1);
    chaseFrames(5, calm);
    CHECK_EQUAL(Wanted::result, 1U);
}
