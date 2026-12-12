#pragma once
// CS 1.6 economy: money (capped at 16000), buying weapons / ammo / armor / equipment, and kill + round rewards.
// Engine independent (no SDL): the Game owns one Economy and feeds it commands; the buy menu only reads it.
// Prices come from cs::def().price; the numbers here (ammo clip prices, armor, rewards) follow ReGameDLL_CS / mp_* defaults.
#include "game/weapons.h"

namespace eco {

constexpr int kMaxMoney   = 16000;   // mp_maxmoney
constexpr int kStartMoney = 800;     // mp_startmoney
constexpr float kBuyTime  = 90.f;    // mp_buytime 1.5 min

enum class Team { T, CT };
enum class Item { Vest, VestHelm, Defuser, NVGs };
enum class Result { Ok, NoMoney, WrongTeam, AlreadyOwned, AmmoFull, NoWeapon, BuyTimeOver, NotInBase, Unknown };
const char* message(Result r);

// Which team may buy a weapon: all of them, for both teams (CS 1.6's T/CT-only guns are unlocked). Defuse kit is still CT-only.
bool allowedFor(cs::Id id, Team t);
int  clipPrice(cs::Id id);                 // cost of one clip of reserve ammo for that weapon
int  itemPrice(Item it, bool hasVest);     // helmet-only upgrade is cheaper than vest + helmet
const char* itemName(Item it);

// Rewards (money added to the player).
constexpr int kRewardKill = 300, kRewardKnife = 1500, kRewardShotgun = 900, kRewardSMG = 600, kRewardAWP = 100;
constexpr int kRewardWin = 3250, kRewardWinBomb = 3500, kLossBase = 1400, kLossStep = 500, kLossMax = 3400;
constexpr int kRewardPlant = 800;
int killReward(cs::Id weapon);

class Economy {
public:
    int  money() const { return money_; }
    void setMoney(int m) { money_ = clamp(m); }
    void add(int amount) { money_ = clamp(money_ + amount); }       // clamped to [0, kMaxMoney]; negative = spend
    int  armor() const { return armor_; }
    bool helmet() const { return helmet_; }
    bool defuser() const { return defuser_; }
    bool nvgs() const { return nvgs_; }
    int  lossStreak() const { return lossStreak_; }

    Result buyWeapon(cs::Arsenal& a, Team t, cs::Id id);            // weapons + grenades
    Result buyAmmo(cs::Arsenal& a, cs::Slot slot);                  // one clip for the weapon held in that slot
    Result buyItem(Item it, Team t);

    void onKill(cs::Id weapon) { add(killReward(weapon)); }
    // Round end: winner gets kRewardWin (bomb kRewardWinBomb), loser gets the loss bonus that grows with consecutive losses.
    // Returns the money granted.
    int onRoundEnd(bool won, bool bombWin = false);
    void onBombPlant() { add(kRewardPlant); }
    // CS armor: half the damage gets through, the vest soaks the rest at half cost. Returns health damage.
    int absorb(int dmg) {
        if (armor_ <= 0 || dmg <= 0) return dmg;
        float hp = dmg * .5f, cost = (dmg - hp) * .5f;
        if (cost > armor_) { hp = dmg - armor_ * 2.f; armor_ = 0; helmet_ = false; }
        else { armor_ -= int(cost); if (armor_ <= 0) helmet_ = false; }
        return int(hp);
    }
    void setArmor(int a, bool helm) { armor_ = a < 0 ? 0 : (a > 100 ? 100 : a); helmet_ = helm && a > 0; }
    void onDeath() { armor_ = 0; helmet_ = defuser_ = nvgs_ = false; }   // equipment is lost when you die
    void reset() { *this = Economy(); }

private:
    static int clamp(int m) { return m < 0 ? 0 : (m > kMaxMoney ? kMaxMoney : m); }
    int money_ = kStartMoney, armor_ = 0, lossStreak_ = 0;
    bool helmet_ = false, defuser_ = false, nvgs_ = false;
};

}  // namespace eco
