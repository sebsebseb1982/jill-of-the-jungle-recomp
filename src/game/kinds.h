#pragma once

namespace jill {

// Object kinds, named after the table the original executables carry.
enum Kind : int {
    kPlayer, kApple, kKnife, kKillMe, kBigAnt, kFly, kMacroTrig, kDemon, kBunny, kInchworm, kZapper, kBobSlug,
    kCheckpoint, kPaul, kKey, kPad, kWiseman, kFatso, kFireball, kCloud, kText6, kText8, kFrog, kTiny, kDoor,
    kFallDoor, kBridger, kScore, kToken, kAnt, kPhoenix, kFire, kSwitch, kGem, kTextMessage, kBoulder, kExplosion1,
    kExplosion2, kStalag, kSnake, kSearock, kBoll, kMega, kBat, kKnight, kBeeNest, kBeeSwarm, kCrab, kCroc, kEpic,
    kSpinBlade, kSkull, kButton, kPac, kJillFish, kJillSpider, kJillBird, kJillFrog, kBubble, kJellyfish, kBadFish,
    kElevator, kFireBullet, kFishBullet, kEye, kVineClimb, kFlag, kMapDemo, kRoman, kKindCount
};

struct KindInfo {
    int table; // shape table
    int xl;
    int yl;
    int score;
    int flags;
};

enum KindFlag : int {
    kTouches = 0x0008,     // tests other objects for contact
    kKnifeKills = 0x0080,
    kTriggered = 0x0100,   // receives pad, switch and button events
    kBladeKills = 0x0400,
    kWeapon = 0x4000,
};

// Set by initobjinfo; identical in the three executables.
inline constexpr KindInfo kKinds[kKindCount] = {
    {8, 16, 32, 0, 0x0008},   {9, 12, 12, 12, 0x0000},  {13, 10, 10, 0, 0x4008},  {0, 0, 0, 0, 0x0000},
    {59, 24, 16, 8, 0x0480},  {60, 16, 14, 3, 0x0080},  {0, 0, 0, 0, 0x0008},     {43, 32, 32, 20, 0x0000},
    {58, 8, 8, 2, 0x0480},    {22, 16, 8, 3, 0x0480},   {28, 32, 16, 0, 0x0000},  {52, 24, 24, 5, 0x0400},
    {0, 16, 16, 0, 0x0040},   {57, 24, 32, 0, 0x0000},  {14, 16, 8, 0, 0x0000},   {0, 16, 16, 0, 0x0000},
    {11, 16, 24, 0, 0x0040},  {44, 20, 28, 12, 0x0480}, {26, 16, 16, 0, 0x0000},  {10, 16, 16, 0, 0x0000},
    {0, 6, 7, 0, 0x0040},     {0, 8, 8, 0, 0x0040},     {63, 14, 10, 15, 0x0480}, {16, 4, 10, 0, 0x0008},
    {0, 16, 24, 0, 0x0100},   {14, 16, 16, 0, 0x0100},  {0, 0, 0, 0, 0x0100},     {0, 4, 5, 0, 0x0000},
    {0, 16, 16, 0, 0x0008},   {10, 32, 16, 6, 0x0480},  {11, 16, 16, 4, 0x0480},  {12, 16, 32, 0, 0x0000},
    {60, 16, 16, 0, 0x0008},  {9, 16, 16, 23, 0x0000},  {14, 16, 16, 0, 0x0008},  {0, 16, 16, 0, 0x0000},
    {46, 16, 32, 0, 0x0000},  {14, 16, 32, 0, 0x0000},  {0, 16, 16, 0, 0x0100},   {15, 56, 16, 35, 0x0400},
    {14, 16, 16, 0, 0x0000},  {31, 14, 14, 0, 0x0000},  {33, 20, 24, 0, 0x0100},  {35, 26, 32, 4, 0x0480},
    {36, 32, 32, 0, 0x0100},  {37, 16, 16, 11, 0x0000}, {37, 16, 16, 0, 0x0000},  {38, 16, 16, 2, 0x0480},
    {39, 64, 8, 3, 0x0480},   {40, 32, 16, 35, 0x0000}, {45, 16, 16, 0, 0x4008},  {47, 22, 26, 0, 0x0100},
    {49, 16, 16, 0, 0x0008},  {50, 16, 16, 0, 0x0400},  {51, 24, 16, 0, 0x0008},  {0, 16, 16, 0, 0x0008},
    {11, 16, 16, 0, 0x0008},  {63, 14, 10, 0, 0x0008},  {51, 8, 8, 0, 0x0000},    {51, 16, 24, 0, 0x0000},
    {51, 28, 16, 7, 0x0000},  {0, 16, 16, 0, 0x0100},   {26, 16, 16, 0, 0x4008},  {51, 12, 5, 0, 0x4008},
    {62, 16, 12, 3, 0x0180},  {61, 16, 8, 0, 0x0000},   {5, 36, 16, 0, 0x0008},   {3, 64, 16, 0, 0x0000},
    {44, 16, 32, 12, 0x0480},
};

enum Item : int {
    kItemKey = 1, kItemKnife = 2, kItemGem = 3, kItemFrog = 4, kItemBird = 5, kItemBag = 6, kItemFish = 7,
    kItemBlade = 8, kItemJump = 9, kItemShield = 10, kItemCount = 11
};

} // namespace jill
