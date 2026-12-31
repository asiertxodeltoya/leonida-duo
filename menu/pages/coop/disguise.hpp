#pragma once

#include "coop/cast.hpp"

/* Lets the player look like somebody else. They wear the other one's body like clothes, and the game still takes them for
 * the protagonist, so the story goes on. */
class Disguise {
  public:
    struct Look {
        uint64_t model = 0; /* one in castGroups, or 0 for the protagonist */
        uint32_t outfit = 0;

        bool operator==(const Look &) const = default;
    };

    /* Call it in every frame. It waits for a good moment, and puts the look on again when the game has changed it. */
    void update(const Look &wanted);

    /* Gives the player their own looks back. Call it in every frame until it returns true. */
    bool stop();

    void forget() { *this = {}; }

    /* Whom the story is about now, whatever they look like: Lucia or Jason. */
    [[nodiscard]] uint64_t protagonist() const;

    static constexpr auto needs =
        ol::listOf<ol::outfitNeeds, ol::addresses::personLook, ol::values::entityId, ol::natives::entityHealth,
                   menu::natives::cutscenePlaying>;

  private:
    struct Body {
        ol::Handle handle;
        uintptr_t object = 0;

        bool operator==(const Body &) const = default;
    };

    /* What a new body may lack. Their parts and ammunition are up to the game. */
    class Weapons {
      public:
        void remember(const ol::Person &person);
        void update(const ol::Person &person);
        void forget() { step_ = Step::None; }

      private:
        enum class Step : uint8_t { None, Give, Equip };
        static constexpr int32_t most = 192;

        bool had_[most] = {}; /* by their place in allWeapons() */
        ol::Weapon held_ = ol::Weapon::None;
        Step step_ = Step::None;
        uint32_t since_ = 0;
    };

    void noticeBody(const ol::Player &player);
    [[nodiscard]] Look fitting(const Look &wanted) const;
    void begin(const Look &look);
    void finish(const ol::Player &player);
    void fail();
    bool isDressedAnew(const ol::Player &player);
    void dropOwnClothes();

    Look worn_;   /* empty for the player's own */
    Look coming_; /* what loads */
    Look failed_; /* what did not load, and is not tried again */
    ol::Outfit loading_;
    ol::Outfit own_;  /* the clothes from before, which stay loaded */
    ol::Outfit seen_; /* what the game says about the clothes while the look is on */
    Body body_;
    Weapons weapons_;
    uint64_t protagonist_ = 0;
    uint32_t loadStart_ = 0; /* these are frames */
    uint32_t busyAt_ = 0;
    uint32_t changedAt_ = 0;
    uint32_t sameAt_ = 0;
    uint32_t stopStart_ = 0;
    bool isStopping_ = false;
};

extern Disguise disguise;
