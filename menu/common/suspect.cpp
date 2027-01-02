#include "common/suspect.hpp"

using namespace ol;

namespace {

/* What the game's scripts hand over about a crime. What is 0 is left to the game. */
struct CrimeRecord {
    uint32_t unknown1[6];
    float place[4];
    uint32_t crime;
    uint32_t suspect[4]; /* a handle */
    uint32_t unknown2[20];
    int32_t unknown3; /* -1 for the usual */
    uint8_t unknown4[7];
    bool isSeen; /* by somebody who tells the police */
    uint8_t unknown5[2];
    bool hasVehicle; /* the police look for what the suspect drives, too */
    uint8_t unknown6[2];
    bool isCertain; /* nobody has to recognize the suspect first */
    uint8_t unknown7[18];
};
static_assert(offsetof(CrimeRecord, crime) == 0x28);
static_assert(offsetof(CrimeRecord, unknown3) == 0x8c);
static_assert(offsetof(CrimeRecord, isSeen) == 0x97);
static_assert(offsetof(CrimeRecord, hasVehicle) == 0x9a);
static_assert(offsetof(CrimeRecord, isCertain) == 0x9d);
static_assert(sizeof(CrimeRecord) == 176, "the record must match the game");

} // namespace

/* A kidnapping needs no victim, vehicle or stolen thing. */
void reportCrime(const Person &person) {
    const Vec3 place = person.position();
    CrimeRecord record = {};
    record.crime = textKeyOf("crime_kidnapping");
    record.unknown3 = -1;
    record.isSeen = true;
    record.hasVehicle = true;
    record.isCertain = true;
    __builtin_memcpy(record.place, &place, sizeof record.place);
    __builtin_memcpy(record.suspect, &person.handle(), sizeof record.suspect);
    menu::natives::crimeReport.call(&record);
}

/* The level alone is 0 during some chases. */
bool isWanted(const Person &person) {
    return natives::wantedLevel.call<int32_t>(person) > 0 || menu::natives::policeActive.call<bool>(person, 0, 1);
}

void clearSuspect(const Person &person) {
    constexpr uint32_t usualPolice = 0x11ca4541;
    natives::wantedEndChase.call(person, usualPolice, 0, 0);
    natives::wantedForgetCrimes.call(person);
    natives::wantedEndSearch.call(person);
    natives::wantedClear.call(person, 0);
}
