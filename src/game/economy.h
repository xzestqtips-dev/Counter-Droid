#pragma once
// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).

#include "game/weapons.h"

namespace eco {

constexpr int kMaxMoney = 16000;
constexpr int kStartMoney = 800;
constexpr float kBuyTime = 90.f;

enum class Team { T, CT };
enum class Item { Vest, VestHelm, Defuser, NVGs };
enum class Result {
    Ok,
    NoMoney,
    WrongTeam,
    AlreadyOwned,
    AmmoFull,
    NoWeapon,
    BuyTimeOver,
    NotInBase,
    Unknown
};
const char *message(Result r);

bool allowedFor(cs::Id id, Team t);
int clipPrice(cs::Id id);
int itemPrice(Item it, bool hasVest);
const char *itemName(Item it);

constexpr int kRewardKill = 300, kRewardKnife = 1500, kRewardShotgun = 900, kRewardSMG = 600,
              kRewardAWP = 100;
constexpr int kRewardWin = 3250, kRewardWinBomb = 3500, kLossBase = 1400, kLossStep = 500,
              kLossMax = 3400;
constexpr int kRewardPlant = 800;
int killReward(cs::Id weapon);

class Economy {
public:
    int money() const {
        return money_;
    }

    void setMoney(int m) {
        money_ = clamp(m);
    }

    void add(int amount) {
        money_ = clamp(money_ + amount);
    }

    int armor() const {
        return armor_;
    }

    bool helmet() const {
        return helmet_;
    }

    bool defuser() const {
        return defuser_;
    }

    bool nvgs() const {
        return nvgs_;
    }

    int lossStreak() const {
        return lossStreak_;
    }

    Result buyWeapon(cs::Arsenal &a, Team t, cs::Id id);
    Result buyAmmo(cs::Arsenal &a, cs::Slot slot);
    Result buyItem(Item it, Team t);

    void onKill(cs::Id weapon) {
        add(killReward(weapon));
    }

    int onRoundEnd(bool won, bool bombWin = false);

    void onBombPlant() {
        add(kRewardPlant);
    }

    int absorb(int dmg) {
        if (armor_ <= 0 || dmg <= 0) {
            return dmg;
        }
        float hp = dmg * .5f, cost = (dmg - hp) * .5f;
        if (cost > armor_) {
            hp = dmg - armor_ * 2.f;
            armor_ = 0;
            helmet_ = false;
        } else {
            armor_ -= int(cost);
            if (armor_ <= 0) {
                helmet_ = false;
            }
        }
        return int(hp);
    }

    void setArmor(int a, bool helm) {
        armor_ = a < 0 ? 0 : (a > 100 ? 100 : a);
        helmet_ = helm && a > 0;
    }

    void onDeath() {
        armor_ = 0;
        helmet_ = defuser_ = nvgs_ = false;
    }

    void reset() {
        *this = Economy();
    }

private:
    static int clamp(int m) {
        return m < 0 ? 0 : (m > kMaxMoney ? kMaxMoney : m);
    }

    int money_ = kStartMoney, armor_ = 0, lossStreak_ = 0;
    bool helmet_ = false, defuser_ = false, nvgs_ = false;
};

} // namespace eco
