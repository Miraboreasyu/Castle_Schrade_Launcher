#pragma once
#include <cstdint>
#include <string>

namespace hook { struct Ctx; }

namespace arena {

enum class SelectMode {
    Auto = 0,   // Arena/Challenge quests (or custom file) open uGUIArenaCounter; normal quests use 1-phase jump
    Always = 1, // Always open uGUIArenaCounter when arena sets exist or custom sets are provided
    Never = 2,  // Legacy direct 1-phase jump even for Arena quests
};

struct ArenaConfig {
    SelectMode mode = SelectMode::Auto;
    std::string equip_file; // Optional path to custom arena sets INI (relative to DLL dir or absolute)
    bool dump_sets = false; // If true, dump the quest's vanilla rAcEquip sets to arena_equip_dump.ini
};

// Exact in-memory layout of MHW 15.23 cAcEquip (size = 0x228 bytes).
#pragma pack(push, 1)
struct CAcEquip {
    uint64_t vft;                   // +0x000
    uint32_t mId;                   // +0x008
    uint32_t mWpType;               // +0x00C (0..13)
    uint32_t mWpId;                 // +0x010 (row index in weapon table)
    uint32_t mBowgunMods[5];        // +0x014
    int32_t  mArmors[5];            // +0x028 (Head, Chest, Arms, Waist, Legs; -1 = none)
    int32_t  mCharm;                // +0x03C (-1 = none)
    uint32_t mMantles[2];           // +0x040 (0xFFFFFFFF = none)
    uint32_t mArmorLevels[5];       // +0x048
    uint8_t  mMantle1Upgraded;      // +0x05C
    uint8_t  mMantle2Upgraded;      // +0x05D
    uint8_t  pad_05e[2];            // +0x05E
    uint32_t mWeaponDecos[3];       // +0x060 (decoration item IDs, 0 = empty)
    uint32_t mArmorDecoSlot1[6];    // +0x06C (Head..Legs, Charm)
    uint32_t mArmorDecoSlot2[6];    // +0x084
    uint32_t mArmorDecoSlot3[6];    // +0x09C
    uint32_t mMantleDecoSlot1[2];   // +0x0B4
    uint32_t mMantleDecoSlot2[2];   // +0x0BC
    uint32_t mMantleDecoSlot3[2];   // +0x0C4
    uint32_t mKinsectId;            // +0x0CC (0xFFFFFFFF = none)
    uint32_t mKinsectLvl;           // +0x0D0
    uint32_t mSpecialUpgrades[3];   // +0x0D4 (cEquipWork::mSpecial[0..2])
    uint8_t  mAugExtraSlots;        // +0x0E0
    uint8_t  mAttackAug;            // +0x0E1
    uint8_t  mAffinityAug;          // +0x0E2
    uint8_t  mDefenseAug;           // +0x0E3
    uint8_t  mDecoSlotAug;          // +0x0E4
    uint8_t  mHealthAug;            // +0x0E5
    uint8_t  mElementAug;           // +0x0E6
    uint8_t  mAugPad;               // +0x0E7
    uint32_t mItemIds[24];          // +0x0E8
    uint32_t mItemCounts[24];       // +0x148
    uint32_t mAmmoIds[16];          // +0x1A8
    uint32_t mAmmoCounts[16];       // +0x1E8
};
#pragma pack(pop)
static_assert(sizeof(CAcEquip) == 0x228, "CAcEquip size must match MHW 15.23 (0x228)");

using LogFn = void (*)(const char* fmt, ...);

// Returns true if questId is an Arena (3000..4999) or Challenge (63000..63999) quest.
bool IsArenaOrChallengeQuestId(uint32_t questId);

// Returns true if Castle Schrade Launcher should use the Gathering Hub -> uGUIArenaCounter flow
// instead of the 1-phase direct quest jump.
bool ShouldUseArenaFlow(uint32_t questId, const ArenaConfig& cfg);

// Initialize arena module state (call once after config is loaded and exe base is known).
void Init(uintptr_t exeBase, const std::string& dllDir, uint32_t questId,
          const ArenaConfig& cfg, LogFn logFn);

// Notify arena module that aTitle reached state 0x11 and is transitioning to the hub.
void NotifyTitleTransitioningToHub();

// Install all arena-flow & custom-preset hooks. Returns true when all hooks are installed.
bool InstallHooks(uintptr_t exeBase);

} // namespace arena
