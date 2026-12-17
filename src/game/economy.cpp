#include "game/economy.h"

namespace eco {
using cs::Id;

const char *message(Result r) {
    switch (r) {
    case Result::Ok:
        return "Purchased";
    case Result::NoMoney:
        return "You have insufficient funds!";
    case Result::WrongTeam:
        return "Your team cannot buy that item.";
    case Result::AlreadyOwned:
        return "You already have that item.";
    case Result::AmmoFull:
        return "You cannot carry any more ammo.";
    case Result::NoWeapon:
        return "You have no weapon for that ammo.";
    case Result::NotInBase:
        return "You can only buy in your base.";
    case Result::BuyTimeOver:
        return "The buy time has expired.";
    default:
        return "Unknown item.";
    }
}

bool allowedFor(Id, Team) {
    return true;
}

int clipPrice(Id id) {
    switch (id) {
    case Id::Glock18:
        return 20;
    case Id::USP:
        return 25;
    case Id::P228:
        return 50;
    case Id::Deagle:
        return 40;
    case Id::Elite:
        return 60;
    case Id::FiveSeven:
        return 50;
    case Id::M3:
        return 65;
    case Id::XM1014:
        return 65;
    case Id::MAC10:
        return 25;
    case Id::TMP:
        return 20;
    case Id::MP5N:
        return 60;
    case Id::UMP45:
        return 25;
    case Id::P90:
        return 60;
    case Id::Galil:
        return 60;
    case Id::Famas:
        return 60;
    case Id::AK47:
        return 80;
    case Id::M4A1:
        return 60;
    case Id::SG552:
        return 60;
    case Id::AUG:
        return 60;
    case Id::Scout:
        return 80;
    case Id::AWP:
        return 125;
    case Id::G3SG1:
        return 80;
    case Id::SG550:
        return 60;
    case Id::M249:
        return 60;
    default:
        return 0;
    }
}

int itemPrice(Item it, bool hasVest) {
    switch (it) {
    case Item::Vest:
        return 650;
    case Item::VestHelm:
        return hasVest ? 350 : 1000;
    case Item::Defuser:
        return 200;
    case Item::NVGs:
        return 1250;
    }
    return 0;
}

const char *itemName(Item it) {
    switch (it) {
    case Item::Vest:
        return "Kevlar Vest";
    case Item::VestHelm:
        return "Kevlar + Helmet";
    case Item::Defuser:
        return "Defuse Kit";
    case Item::NVGs:
        return "Night Vision";
    }
    return "";
}

int killReward(Id w) {
    switch (w) {
    case Id::Knife:
        return kRewardKnife;
    case Id::M3:
    case Id::XM1014:
        return kRewardShotgun;
    case Id::MAC10:
    case Id::TMP:
    case Id::MP5N:
    case Id::UMP45:
    case Id::P90:
        return kRewardSMG;
    case Id::AWP:
        return kRewardAWP;
    default:
        return kRewardKill;
    }
}

Result Economy::buyWeapon(cs::Arsenal &a, Team t, Id id) {
    if (id == Id::None || id >= Id::Count || id == Id::Knife) {
        return Result::Unknown;
    }
    const cs::WeaponDef &d = cs::def(id);
    if (!allowedFor(id, t)) {
        return Result::WrongTeam;
    }
    if (d.slot == cs::Slot::Grenade) {
        if (a.count(id) >= d.reserveMax && a.owns(id)) {
            return Result::AlreadyOwned;
        }
    } else if (a.owns(id)) {
        return Result::AlreadyOwned;
    }
    if (money_ < d.price) {
        return Result::NoMoney;
    }
    money_ -= d.price;
    a.give(id);
    return Result::Ok;
}

Result Economy::buyAmmo(cs::Arsenal &a, cs::Slot slot) {
    const Id id = a.inSlot(slot);
    if (id == Id::None) {
        return Result::NoWeapon;
    }
    const int price = clipPrice(id);
    if (price <= 0) {
        return Result::NoWeapon;
    }
    if (a.count(id) >= cs::def(id).reserveMax) {
        return Result::AmmoFull;
    }
    if (money_ < price) {
        return Result::NoMoney;
    }
    money_ -= price;
    a.addAmmo(id, cs::def(id).clip);
    return Result::Ok;
}

Result Economy::buyItem(Item it, Team t) {
    if (it == Item::Defuser && t != Team::CT) {
        return Result::WrongTeam;
    }
    bool owned = false;
    switch (it) {
    case Item::Vest:
        owned = armor_ >= 100;
        break;
    case Item::VestHelm:
        owned = armor_ >= 100 && helmet_;
        break;
    case Item::Defuser:
        owned = defuser_;
        break;
    case Item::NVGs:
        owned = nvgs_;
        break;
    }
    if (owned) {
        return Result::AlreadyOwned;
    }
    const int price = itemPrice(it, armor_ >= 100);
    if (money_ < price) {
        return Result::NoMoney;
    }
    money_ -= price;
    switch (it) {
    case Item::Vest:
        armor_ = 100;
        break;
    case Item::VestHelm:
        armor_ = 100;
        helmet_ = true;
        break;
    case Item::Defuser:
        defuser_ = true;
        break;
    case Item::NVGs:
        nvgs_ = true;
        break;
    }
    return Result::Ok;
}

int Economy::onRoundEnd(bool won, bool bombWin) {
    int amount;
    if (won) {
        amount = bombWin ? kRewardWinBomb : kRewardWin;
        lossStreak_ = 0;
    } else {
        amount = kLossBase + kLossStep * lossStreak_;
        if (amount > kLossMax) {
            amount = kLossMax;
        }
        if (lossStreak_ < 5) {
            ++lossStreak_;
        }
    }
    const int before = money_;
    add(amount);
    return money_ - before;
}

} // namespace eco
