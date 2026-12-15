// Arena / Challenge quest equipment-selection flow and custom rAcEquip preset support
// for Castle Schrade Launcher (MHW 15.23 / Steam build 15539686).
#include "arena_equip.h"
#include "hook.h"

#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace arena {

namespace {

// MHW 15.23 / Steam build 15539686 RVAs.
constexpr uintptr_t kPQuest            = 0x500ED30; // sQuest::Instance
constexpr uintptr_t kPMhArea           = 0x51C42B8; // sMhArea::Instance
constexpr uintptr_t kPMhGUI            = 0x51C4640; // sMhGUI::Instance
constexpr uintptr_t kPPlayer           = 0x500ECA0; // sPlayer::Instance
constexpr uintptr_t kPEventDemo        = 0x500DE70; // sEventDemo::Instance
constexpr uintptr_t kPUserData         = 0x5013950; // sUserData::Instance
constexpr uintptr_t kPMhNet            = 0x51C46B8; // sMhNetwork::Instance
constexpr uintptr_t kPFade             = 0x500DED0; // fade manager singleton
constexpr uintptr_t kPPad              = 0x51C4558; // sPad::Instance
constexpr uintptr_t kPWindow           = 0x51C5320; // window manager (+0x148 = HWND)
constexpr uintptr_t kPResidentData     = 0x5011F00; // sResidentData::Instance (+0x58 = mWeaponData)
constexpr uintptr_t kPArmorDataList    = 0x5012128; // am_dat GenericListResource* (+0x70 = count)
constexpr uintptr_t kDtiCrcPrepare     = 0x4F9EA0C; // uGUIQuestPrepare DTI CRC
constexpr uintptr_t kStrMaterialIconUv = 0x2F20240; // "Material_icon_UV"

// Hooked functions
constexpr uintptr_t kFnAreaTransition     = 0x1AC0FC0; // sMhArea::transition
constexpr uintptr_t kFnAreaUpdate         = 0x255E00;  // aArea::update
constexpr uintptr_t kFnArenaConfirm       = 0x1033180; // uGUIArenaCounter::onConfirm
constexpr uintptr_t kFnArenaFinish        = 0x1035360; // uGUIArenaCounter::finishEquipSelect
constexpr uintptr_t kFnArenaClose         = 0x10332D0; // uGUIArenaCounter::onClose
constexpr uintptr_t kFnArenaGetEquip      = 0x1035200; // FUN_141035200 (lookup cAcEquip)
constexpr uintptr_t kFnArenaUpdate        = 0x1036EE0; // uGUIArenaCounter::onUpdate
constexpr uintptr_t kFnSendArenaEquip     = 0x1B64980; // sQuest::sendArenaEquip packet
constexpr uintptr_t kFnSpawnPreviewPlayer = 0x1B467A0; // sPlayer preview player spawn
constexpr uintptr_t kFnArenaApplyDone     = 0x1351364; // FUN_1413510b0 tail (after FUN_141350d30)
constexpr uintptr_t kFnArenaRestoreDone   = 0x135028F; // FUN_14134fee0 tail (after Arena exit restore)
constexpr uintptr_t kFnArenaHoverDone     = 0x1036EC9; // FUN_141036dd0 tail (after hover preview update)
constexpr uintptr_t kFnApplyAcEquipMid    = 0x13676CA; // FUN_141367150 pre-reload (r14=save, rsi=equip, rbp=mainPl, r12b=previewOnly)

// Called native functions
constexpr uintptr_t kFnArenaSelectSlot      = 0x1033000;
constexpr uintptr_t kFnArenaOpenFromPrepare = 0x11373F0;
constexpr uintptr_t kFnFindArenaCounter     = 0x11372F0;
constexpr uintptr_t kFnGuiRequestClose      = 0x1FB7CC0; // uGUIBase::requestClose
constexpr uintptr_t kFnGuiCloseMsgWindow    = 0x1ADB2F0; // sMhGUI::closeMessageWindow
constexpr uintptr_t kFnRegisterQuest        = 0x1B5A8A0;
constexpr uintptr_t kFnAcceptPublishQuest   = 0x1B65870;
constexpr uintptr_t kFnQuestDataGet         = 0x30F150;
constexpr uintptr_t kFnGetMainPlayer        = 0x1B42010;
constexpr uintptr_t kFnGetExistingPlayer    = 0x1B423D0;
constexpr uintptr_t kFnUnitKill             = 0x2228F10;
constexpr uintptr_t kFnFreePreviewSlot      = 0x1B48C20;
constexpr uintptr_t kFnAllocPreviewSlot     = 0x1B454F0;
constexpr uintptr_t kFnIsOnlineSession      = 0x1B02720;
constexpr uintptr_t kFnNetHasError          = 0x1B000A0;
constexpr uintptr_t kFnNetSessionMemberCnt  = 0x1AFF240; // valid members in session
constexpr uintptr_t kFnNetSelfIndex         = 0x1B007F0; // self index in session
constexpr uintptr_t kFnGetSelectedSave      = 0x1B8DBB0;
constexpr uintptr_t kFnApplyAcEquipToSave   = 0x1367150;
constexpr uintptr_t kFnGetSafiSetSkill      = 0x0B1BF70; // FUN_140b1bf70(cEquipWork*) -> Safi awakened set bonus skill ID
constexpr uintptr_t kFnJewelToItemId        = 0x1896CB0; // JewelID -> ItemID (cAcEquip deco)
constexpr uintptr_t kFnGetMeleeWpById       = 0x1374820; // sResidentData::GetMeleeWpDat(wpData, type, id)
constexpr uintptr_t kFnGetMeleeWpByRow      = 0x197E860; // (type, rowIdx) -> cWeaponData*
constexpr uintptr_t kFnGetRangedWpById      = 0x1374A90; // (wpData, type, id) -> cWeaponData*
constexpr uintptr_t kFnGetRangedWpByRow     = 0x197E8A0; // (type, rowIdx) -> cWeaponData*
constexpr uintptr_t kFnGetKinsectById       = 0x197E690; // (kinsectId) -> cKinsectData*
constexpr uintptr_t kFnGetKinsectByRow      = 0x197E6B0; // (rowIdx) -> cKinsectData*
constexpr uintptr_t kFnGetArmorBySlotId     = 0x1671510; // (slot, armorId) -> cArmorData*
constexpr uintptr_t kFnGetArmorByRow        = 0x1671540; // (rowIdx) -> cArmorData*
constexpr uintptr_t kFnGetLayeredSet        = 0x1672160; // (layeredId) -> cLayeredArmorEntry*
constexpr uintptr_t kFnMantleToolToItemId   = 0x1672A50; // (toolId) -> ItemID
constexpr uintptr_t kFnIsMantleUpgraded     = 0x1672C20; // (toolId) -> bool (Mantle+)
constexpr uintptr_t kFnCreateInfoCtor       = 0x199FA20;
constexpr uintptr_t kFnFillCreateInfo       = 0x19A63A0;
constexpr uintptr_t kFnFillCreateInfoExtras = 0x19A81E0; // pigments, rainbow flags, decos -> cPlayerCreateInfo
constexpr uintptr_t kFnReloadPlayerVisuals  = 0x2041700; // uPlayer visual/equipment reload
constexpr uintptr_t kFnItemIdToBarToken     = 0x1354C40; // ItemID -> bar token (0x357/0x358 mantles, etc.)
constexpr uintptr_t kFnBarTokenToItemId     = 0x1354D40; // bar token -> active ItemID (respects 0x2691A0)
constexpr uintptr_t kFnSanitizeItemBar      = 0x134FA30; // remove absent items from 0xEDF38 / 0xEDFD8
constexpr uintptr_t kFnAppendItemBar        = 0x13687F0; // append missing item to 0xEDF38 / 0xEDFD8
constexpr uintptr_t kFnLoadItemSetBar       = 0x135D110; // apply cItemMySet item/ammo bar order (<0x50)
constexpr uintptr_t kFnLoadItemSetRadial    = 0x135D210; // apply cItemMySet quest radial menu (<0x50)
constexpr uintptr_t kFnMtArrayClear         = 0x2495F0;
constexpr uintptr_t kFnMtArrayReserve       = 0x249B70;
constexpr uintptr_t kFnAllocAcEquip         = 0x268CC0;
constexpr uintptr_t kFnAcEquipCtor          = 0x268C30;
constexpr uintptr_t kFnCreateRAcEquip       = 0xF51300;
constexpr uintptr_t kFnResourceAddRef       = 0x2216E40;
constexpr uintptr_t kFnGuiSetPlay           = 0x18BAEA0;
constexpr uintptr_t kFnGuiBtnEnable         = 0xB732A0;
constexpr uintptr_t kFnGuiGridSelect        = 0xB76190;
constexpr uintptr_t kFnGuiRootGetObj        = 0x2340E20;
constexpr uintptr_t kFnGuiSetWeaponIcon     = 0x18C7870;
constexpr uintptr_t kFnGuiFormatText        = 0x18C48A0;
constexpr uintptr_t kFnGetGameMessage       = 0x18BBDB0;

// Expected prologues (all verified RIP-free in text_1523.bin).
constexpr uint8_t kAreaTransitionExpected[] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, // mov [rsp+10h], rbx
    0x48, 0x89, 0x6C, 0x24, 0x18, // mov [rsp+18h], rbp
    0x57,                         // push rdi
    0x48, 0x83, 0xEC, 0x20,       // sub rsp, 20h
};
constexpr uint8_t kAreaUpdateExpected[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, // mov [rsp+8], rbx
    0x48, 0x89, 0x74, 0x24, 0x10, // mov [rsp+10h], rsi
    0x57,                         // push rdi
    0x48, 0x83, 0xEC, 0x30,       // sub rsp, 30h
};
constexpr uint8_t kArenaConfirmExpected[] = {
    0x40, 0x56,                   // push rsi
    0x48, 0x83, 0xEC, 0x30,       // sub rsp, 30h
};
constexpr uint8_t kArenaFinishExpected[] = {
    0x48, 0x89, 0x6C, 0x24, 0x18, // mov [rsp+18h], rbp
    0x57,                         // push rdi
    0x48, 0x81, 0xEC, 0xE0, 0x00, 0x00, 0x00, // sub rsp, 0E0h
};
constexpr uint8_t kArenaCloseExpected[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, // mov [rsp+8], rbx
    0x48, 0x89, 0x74, 0x24, 0x10, // mov [rsp+10h], rsi
};
constexpr uint8_t kArenaGetEquipExpected[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, // mov [rsp+8], rbx
    0x48, 0x89, 0x6C, 0x24, 0x10, // mov [rsp+10h], rbp
};
constexpr uint8_t kArenaUpdateExpected[] = {
    0x48, 0x8B, 0xC4,             // mov rax, rsp
    0x55,                         // push rbp
    0x53,                         // push rbx
    0x57,                         // push rdi
    0x48, 0x8D, 0x68, 0xA1,       // lea rbp, [rax-5Fh]
};
constexpr uint8_t kSendArenaEquipExpected[] = {
    0x40, 0x53,                   // push rbx
    0x48, 0x83, 0xEC, 0x70,       // sub rsp, 70h
    0x48, 0x8D, 0x4C, 0x24, 0x20, // lea rcx, [rsp+20h]
};
constexpr uint8_t kSpawnPreviewExpected[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, // mov [rsp+8], rbx
    0x48, 0x89, 0x6C, 0x24, 0x10, // mov [rsp+10h], rbp
};
constexpr uint8_t kArenaApplyDoneExpected[] = {
    0x48, 0x8B, 0xCB,             // mov rcx, rbx
    0x48, 0x83, 0xC4, 0x50,       // add rsp, 50h
};
constexpr uint8_t kArenaRestoreDoneExpected[] = {
    0x48, 0x8B, 0xCB,                         // mov rcx, rbx
    0x48, 0x81, 0xC4, 0xC0, 0x02, 0x00, 0x00, // add rsp, 2C0h
};
constexpr uint8_t kArenaHoverDoneExpected[] = {
    0x48, 0x8B, 0x5C, 0x24, 0x30, // mov rbx, [rsp+30h]
};
constexpr uint8_t kApplyAcEquipMidExpected[] = {
    0x41, 0xC6, 0x86, 0xA0, 0x91, 0x26, 0x00, 0x01, // mov byte ptr [r14+2691A0h], 1
};

constexpr uint32_t kStageAsteraGatheringHub  = 0x12E; // st302 (Astera Gathering Hub)
constexpr uint32_t kStageSelianaGatheringHub = 0x132; // st306 (Seliana Gathering Hub)
constexpr uint32_t kMaxCustomSets            = 64;

// cUserData (save) layout constants (all verified in MHW 15.23).
constexpr uintptr_t kSaveOffCurEquipSlots   = 0xA8;     // int32[7]: wp, head, chest, arms, waist, legs, charm
constexpr uintptr_t kSaveOffCurMantles      = 0xC4;     // int32[2]: mantle 1 & 2 tool IDs
constexpr uintptr_t kSaveOffItemSets        = 0x738;    // cItemMySet[120], stride 0x768
constexpr uintptr_t kItemSetStride          = 0x768;
constexpr uint32_t  kItemSetCount           = 120;
constexpr uint32_t  kItemSetUiCount         = 80;       // 0x50 slots in in-game Item Loadout UI
constexpr uintptr_t kSaveOffItemSetIndices  = 0x37FF8;  // uint8[120]: display slot -> storage index
constexpr uintptr_t kSaveOffItemSetPopBits  = 0x38070;  // uint32[4]: bit storageIdx set iff populated
constexpr uintptr_t kSaveOffItemPouch       = 0x38080;  // cItemWork[24], stride 0x10 (+8=id, +0xC=cnt)
constexpr uintptr_t kSaveOffAmmoPouch       = 0x38200;  // cItemWork[24], stride 0x10 (+8=id, +0xC=cnt)
constexpr uintptr_t kSaveOffSpecialPouch    = 0x38500;  // cItemWork[5], stride 0x10 (whetstone/net/etc.)
constexpr uintptr_t kSaveOffEquipBox        = 0x41068;  // cEquipWork[0x9C4], stride 0x98
constexpr uintptr_t kEquipWorkStride        = 0x98;
constexpr uint32_t  kEquipBoxCount          = 0x9C4;
constexpr uintptr_t kSaveOffArenaWeapon     = 0x9DCC8;  // mEquipment[0x9C4] (Arena active weapon cEquipWork)
constexpr uintptr_t kSaveOffArenaMantle1Id  = 0x9E114;  // mEquipment[0x9CB].mId (Arena Mantle 1 toolId)
constexpr uintptr_t kSaveOffArenaMantle2Id  = 0x9E1AC;  // mEquipment[0x9CC].mId (Arena Mantle 2 toolId)
constexpr uintptr_t kEquipOffPendant        = 0x64;     // int32_t mPendantId (-1 = none)
constexpr uintptr_t kEquipOffCustomParts    = 0x7A;     // uint8_t[12] custom upgrade parts (0xFF = none)
constexpr uintptr_t kEquipOffLayeredBase    = 0x86;     // int16_t weapon layered unique/base ID (-1 = none)
constexpr uintptr_t kEquipOffLayeredParts   = 0x88;     // int16_t weapon layered parts ID (-1 = none)
constexpr uintptr_t kEquipOffSafiAwaken     = 0x8A;     // uint16_t[6] Safi'jiiva awakened abilities (0 = none)
constexpr uintptr_t kSaveOffLayeredIds      = 0xE7434;  // int32[6]: head..legs, fullset (-1 = none)
constexpr uintptr_t kSaveOffArmorPigments   = 0xE9280;  // u32 enable, u32 rainbow, u32 rgba[6] (0x20 B)
constexpr uintptr_t kSaveOffLayeredPigments = 0xE92A0;  // u32 enable, u32 rainbow, u32 rgba[6] (0x20 B)
constexpr uintptr_t kSaveOffMantleWorks     = 0xE92E8;  // cEquipWork[128], stride 0x98 (indexed by toolId)
constexpr uint32_t  kMantleWorkCount        = 0x80;
constexpr uintptr_t kSaveOffItemBarOrder    = 0xEDF38;  // uint32[40] (0xA0 B)
constexpr uintptr_t kSaveOffAmmoBarOrder    = 0xEDFD8;  // uint32[40] (0xA0 B)
constexpr uintptr_t kSaveOffItemBarPrev     = 0xEE078;  // uint32[0xC80] (0x3200 B)
constexpr uintptr_t kSaveOffItemBarBak      = 0xF1278;  // backup of 0xEDF38 (restored when 0x2691A1!=0)
constexpr uintptr_t kSaveOffAmmoBarBak      = 0xF1318;  // backup of 0xEDFD8
constexpr uintptr_t kSaveOffItemPrevBak     = 0xF13B8;  // backup of 0xEE078
constexpr uintptr_t kSaveOffRadialNames     = 0xF45B8;  // char[4][32] (0x80 B) quest radial wheel names
constexpr uintptr_t kSaveOffRadialSlots     = 0xF4638;  // cIconData[4][8], stride 0x18 (0x300 B)
constexpr uintptr_t kSaveOffRadialWheelPad  = 0xF4938;  // uint32 active gamepad radial wheel (0..3)
constexpr uintptr_t kUserOffRadialWheelPc   = 0x17CA8;  // sUserData::Instance + 0x17CA8 (PC F1-F4 wheel)
constexpr uintptr_t kSaveOffEquipLoadouts   = 0x10CBE8; // cEquipMySetParam[224], stride 0x2B0
constexpr uintptr_t kEquipLoadoutStride     = 0x2B0;
constexpr uint32_t  kEquipLoadoutCount      = 224;
constexpr uintptr_t kSaveOffIsArenaEquip    = 0x2691A0; // uint8: 1 while Arena scratch slots active
constexpr uintptr_t kSaveOffHasBarBackup    = 0x2691A1; // uint8: 1 -> FUN_14134fee0 restores 0xF1278..
constexpr uintptr_t kPlayerOffCreateInfo       = 0x13690;  // uPlayer::mCreateInfo
constexpr uintptr_t kCreateInfoOffLayered      = 0xC4;     // uint32[6] layered armor model IDs
constexpr uintptr_t kCreateInfoOffWpBlock      = 0x1D8;    // weapon extras block start (+0x1D8..+0x26B, 0x94 B)
constexpr size_t    kCreateInfoWpBlockSize     = 0x94;
constexpr uintptr_t kCreateInfoOffPendant      = 0x22C;    // int32_t mPendantId (-1 = none)
constexpr uintptr_t kCreateInfoOffSafiSkill    = 0x230;    // uint32_t Safi awakened set bonus skill ID
constexpr uintptr_t kCreateInfoOffWpLayBase    = 0x244;    // int32_t weapon layered unique/base ID (-1 = none)
constexpr uintptr_t kCreateInfoOffWpLayParts   = 0x248;    // int32_t weapon layered parts ID (-1 = none)
constexpr uintptr_t kCreateInfoOffCustomParts  = 0x24C;    // uint8_t[12] custom upgrade parts (0xFF = none)
constexpr uintptr_t kCreateInfoOffSafiAwaken   = 0x260;    // uint16_t[6] Safi'jiiva awakened abilities (0 = none)

struct PigmentData {
    uint32_t armorEnable = 0;
    uint32_t armorRainbow = 0;
    uint32_t armorRgba[6] = {};
    uint32_t layeredEnable = 0;
    uint32_t layeredRainbow = 0;
    uint32_t layeredRgba[6] = {};
};

struct RadialSlotPayload {
    uint32_t type = 0;
    uint32_t id = 0;
    uint8_t b0 = 0;
    uint8_t b1 = 0;
    uint32_t param = 0;
};

struct CustomSetMeta {
    bool hasLayered = false;
    int32_t layered[6] = {-1, -1, -1, -1, -1, -1};
    bool hasPigments = false;
    PigmentData pigments{};
    bool hasWeaponLayered = false;
    int16_t weaponLayeredBase = -1;
    int16_t weaponLayeredParts = -1;
    bool hasPendant = false;
    int32_t pendantId = -1;
    bool hasCustomParts = false;
    uint8_t customParts[12] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                               0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    bool hasSafiAwaken = false;
    uint16_t safiAwaken[6] = {};
    bool keepItemBar = false;
    bool keepRadial = false;
    int32_t itemBarLoadoutStorageIdx = -1; // -1 = player snapshot, >=0 = mItemSets[idx]
    int32_t radialLoadoutStorageIdx = -1;  // -1 = player snapshot, >=0 = mItemSets[idx]

    bool HasWeaponExtras() const {
        return hasWeaponLayered || hasPendant || hasCustomParts || hasSafiAwaken;
    }
};

struct PreArenaSnapshot {
    bool valid = false;
    uint32_t itemBarRaw[40] = {};
    uint32_t itemBarTokens[40] = {};
    uint32_t ammoBarRaw[40] = {};
    uint32_t itemPrevRaw[0xC80] = {};
    PigmentData pigments{};
    char radialNames[4][32] = {};
    RadialSlotPayload radialSlots[4][8] = {};
    uint32_t radialWheelPad = 0;
    uint32_t radialWheelPc = 0;
};

enum class BootStage {
    Idle = 0,
    WaitHubReady,
    WaitQuestSession,
    InArenaEquipSelect,
    ClosingArenaUi,
    TriggerDepart,
    Done,
};

uintptr_t g_base = 0;
std::string g_dllDir;
uint32_t g_questId = 0;
ArenaConfig g_cfg;
LogFn g_log = nullptr;

bool g_hooksInstalled = false;
bool g_forceNextAreaToHub = false;
BootStage g_bootStage = BootStage::Idle;
uint64_t g_questSessionWaitStart = 0;
uint64_t g_hubReadyLoggedTick = 0;
bool g_arenaConfirmSeen = false;
uint64_t g_arenaConfirmTick = 0;
bool g_arenaFinishSeen = false;
uintptr_t g_arenaFinishObj = 0;
uint64_t g_arenaCloseReqTick = 0;
uint64_t g_arenaCloseTick = 0;
bool g_customApplied = false;

// Active uGUIArenaCounter pagination & preview state
uint32_t g_arenaPage = 0;
uint32_t g_activeUiQuestId = 0;
uintptr_t g_syncedArenaObj = 0;
uint32_t g_syncedArenaPage = 0xFFFFFFFFu;
uint32_t g_syncedArenaTotal = 0;
bool g_prevPagePrevHeld = false;
bool g_prevPageNextHeld = false;
bool g_hasPreviewTransform = false;
alignas(16) uint8_t g_previewTransform[40] = {};

// Per-set metadata (layered armor, pigments, item bar order, radial menu) and Arena snapshots.
std::vector<CustomSetMeta> g_customSetMeta;
PreArenaSnapshot g_preArenaSnap;
int32_t g_pendingConfirmSet = -1;
bool g_arenaOverridesActive = false;
bool g_restorePigmentsOnExit = false;
bool g_restoreRadialOnExit = false;

void Log(const char* fmt, ...) {
    if (!g_log) return;
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    g_log("%s", buf);
}

bool Readable(uintptr_t a, size_t n) {
    if (a < 0x10000) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi)) != sizeof(mbi)) return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    const uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return a + n <= end;
}

uintptr_t RdPtr(uintptr_t a) {
    uintptr_t v = 0;
    if (Readable(a, sizeof(v))) memcpy(&v, reinterpret_cast<const void*>(a), sizeof(v));
    return v;
}

uint32_t Rd32(uintptr_t a) {
    uint32_t v = 0;
    if (Readable(a, sizeof(v))) memcpy(&v, reinterpret_cast<const void*>(a), sizeof(v));
    return v;
}

uint16_t Rd16(uintptr_t a) {
    uint16_t v = 0;
    if (Readable(a, sizeof(v))) memcpy(&v, reinterpret_cast<const void*>(a), sizeof(v));
    return v;
}

uint8_t Rd8(uintptr_t a) {
    uint8_t v = 0;
    if (Readable(a, sizeof(v))) memcpy(&v, reinterpret_cast<const void*>(a), sizeof(v));
    return v;
}

std::string Trim(std::string s) {
    const char* ws = " \t\r\n";
    const size_t a = s.find_first_not_of(ws);
    if (a == std::string::npos) return {};
    const size_t b = s.find_last_not_of(ws);
    return s.substr(a, b - a + 1);
}

std::string ToLower(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

const char* WeaponTypeName(uint32_t wpType) {
    static const char* kNames[14] = {
        "GS", "SnS", "DB", "LS", "Hammer", "HH", "Lance",
        "GL", "SA", "CB", "IG", "Bow", "HBG", "LBG"
    };
    return wpType < 14 ? kNames[wpType] : "Unknown";
}

// Find quest index inside sQuest::Instance->mQuestDataList (at sQuest + 0xAEA0).
// Returns -1 if not found.
int FindQuestEntryIndex(uintptr_t questMgr, uint32_t questId) {
    if (!questMgr) return -1;
    const uintptr_t list = questMgr + 0xAEA0;
    if (!Readable(list + 0x2008, 8)) return -1;
    const uint64_t count = RdPtr(list + 0x2008);
    if (count == 0 || count > 2048) return -1;
    const auto getData = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnQuestDataGet);
    for (uint64_t i = 0; i < count; ++i) {
        const uintptr_t rQuest = RdPtr(list + 8 + i * 8);
        if (!rQuest) continue;
        const uintptr_t qd = getData(rQuest);
        if (qd && Readable(qd + 0x30, 4) && Rd32(qd + 0x30) == questId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

uintptr_t GetQuestRAcEquip(uintptr_t questMgr, uint32_t questId, int* outIdx = nullptr) {
    const int idx = FindQuestEntryIndex(questMgr, questId);
    if (outIdx) *outIdx = idx;
    if (idx < 0) return 0;
    const uintptr_t list = questMgr + 0xAEA0;
    return RdPtr(list + 0x4018 + static_cast<uintptr_t>(idx) * 8);
}

uint32_t GetRAcEquipCount(uintptr_t rAcEquip) {
    if (!rAcEquip || !Readable(rAcEquip + 0xB8, 4)) return 0;
    return Rd32(rAcEquip + 0xB8);
}

CAcEquip* GetRAcEquipAt(uintptr_t rAcEquip, uint32_t idx) {
    if (!rAcEquip || !Readable(rAcEquip + 0xB8, 0x18)) return nullptr;
    const uint32_t len = Rd32(rAcEquip + 0xB8);
    if (idx >= len) return nullptr;
    const uintptr_t arr = RdPtr(rAcEquip + 0xC8);
    if (!arr || !Readable(arr + static_cast<uintptr_t>(idx) * 8, 8)) return nullptr;
    const uintptr_t elem = RdPtr(arr + static_cast<uintptr_t>(idx) * 8);
    if (!elem || !Readable(elem, sizeof(CAcEquip))) return nullptr;
    return reinterpret_cast<CAcEquip*>(elem);
}

uintptr_t FindGuiUnitByDtiCrc(uintptr_t guiMgr, uint32_t targetCrc) {
    if (!guiMgr || !Readable(guiMgr + 0x268, 0x18)) return 0;
    const uint32_t len = Rd32(guiMgr + 0x268);
    const uintptr_t arr = RdPtr(guiMgr + 0x278);
    if (!arr || len == 0 || len > 4096) return 0;
    for (uint32_t i = 0; i < len; ++i) {
        const uintptr_t unit = RdPtr(arr + static_cast<uintptr_t>(i) * 8);
        if (!unit || !Readable(unit, 8)) continue;
        const uintptr_t vft = RdPtr(unit);
        if (!vft || !Readable(vft + 0x20, 8)) continue;
        const auto getDti = reinterpret_cast<uintptr_t (*)(uintptr_t)>(RdPtr(vft + 0x20));
        if (!getDti) continue;
        const uintptr_t dti = getDti(unit);
        if (dti && Readable(dti + 0x34, 4) && Rd32(dti + 0x34) == targetCrc) {
            return unit;
        }
    }
    return 0;
}

CAcEquip MakeEmptyAcEquip() {
    CAcEquip e{};
    for (int i = 0; i < 5; ++i) e.mBowgunMods[i] = 0xFFFFFFFFu;
    for (int i = 0; i < 5; ++i) e.mArmors[i] = -1;
    e.mCharm = -1;
    e.mMantles[0] = 0xFFFFFFFFu;
    e.mMantles[1] = 0xFFFFFFFFu;
    e.mKinsectId = 0xFFFFFFFFu;
    return e;
}

uint32_t ConvertJewelToItemId(int32_t jewelId) {
    if (jewelId < 0) return 0;
    const auto fn = reinterpret_cast<uint32_t (*)(int32_t)>(g_base + kFnJewelToItemId);
    return fn(jewelId);
}

uint32_t ResolveWeaponRowIndex(uint32_t wpType, uint32_t wpId) {
    if (wpType >= 14 || wpId >= 0x141) return 0;
    const uintptr_t resMgr = RdPtr(g_base + kPResidentData);
    if (!resMgr) return 0;
    const uintptr_t wpData = resMgr + 0x58;
    if (wpType >= 11) {
        const auto byId = reinterpret_cast<uintptr_t (*)(uintptr_t, int32_t, uint32_t)>(g_base + kFnGetRangedWpById);
        const auto byRow = reinterpret_cast<uintptr_t (*)(uint32_t, uint32_t)>(g_base + kFnGetRangedWpByRow);
        const uintptr_t target = byId(wpData, static_cast<int32_t>(wpType), wpId);
        if (!target) return 0;
        for (uint32_t row = 0; row < 0x141; ++row) {
            if (byRow(wpType, row) == target) return row;
        }
    } else {
        const auto byId = reinterpret_cast<uintptr_t (*)(uintptr_t, uint32_t, uint32_t)>(g_base + kFnGetMeleeWpById);
        const auto byRow = reinterpret_cast<uintptr_t (*)(uint32_t, uint32_t)>(g_base + kFnGetMeleeWpByRow);
        const uintptr_t target = byId(wpData, wpType, wpId);
        if (!target) return 0;
        for (uint32_t row = 0; row < 0x141; ++row) {
            if (byRow(wpType, row) == target) return row;
        }
    }
    return 0;
}

int32_t ResolveArmorRowIndex(uint32_t armorSlot, uint32_t armorId) {
    if (armorSlot >= 6 || armorId == 0xFFFFFFFFu) return -1;
    const auto bySlotId = reinterpret_cast<uintptr_t (*)(uint32_t, uint32_t)>(g_base + kFnGetArmorBySlotId);
    const uintptr_t target = bySlotId(armorSlot, armorId);
    if (!target) return -1;
    const uintptr_t amRes = RdPtr(g_base + kPArmorDataList);
    if (!amRes || !Readable(amRes + 0x70, 8)) return -1;
    const uint64_t count = std::min<uint64_t>(RdPtr(amRes + 0x70), 32768);
    const auto byRow = reinterpret_cast<uintptr_t (*)(uint32_t)>(g_base + kFnGetArmorByRow);
    for (uint32_t row = 0; row < static_cast<uint32_t>(count); ++row) {
        if (byRow(row) == target) return static_cast<int32_t>(row);
    }
    return -1;
}

uint32_t ResolveKinsectRowIndex(uint32_t kinsectId) {
    if (kinsectId >= 0xC9) return 0xFFFFFFFFu;
    const auto byId = reinterpret_cast<uintptr_t (*)(int32_t)>(g_base + kFnGetKinsectById);
    const auto byRow = reinterpret_cast<uintptr_t (*)(uint32_t)>(g_base + kFnGetKinsectByRow);
    const uintptr_t target = byId(static_cast<int32_t>(kinsectId));
    if (!target) return 0xFFFFFFFFu;
    for (uint32_t row = 0; row < 0xC9; ++row) {
        if (byRow(row) == target) return row;
    }
    return 0xFFFFFFFFu;
}

void CopyPouchWorksToAcEquip(uintptr_t itemBase, uint32_t itemSlots,
                             uintptr_t ammoBase, uint32_t ammoSlots,
                             CAcEquip& out, bool copyItems, bool copyAmmo) {
    if (copyItems) {
        memset(out.mItemIds, 0, sizeof(out.mItemIds));
        memset(out.mItemCounts, 0, sizeof(out.mItemCounts));
        uint32_t dst = 0;
        for (uint32_t i = 0; i < itemSlots && dst < 24; ++i) {
            const uintptr_t w = itemBase + static_cast<uintptr_t>(i) * 0x10;
            if (!Readable(w + 0x08, 8)) break;
            const uint32_t id = Rd32(w + 0x08);
            const uint32_t cnt = Rd32(w + 0x0C);
            if (id != 0 && cnt != 0) {
                out.mItemIds[dst] = id;
                out.mItemCounts[dst] = cnt;
                ++dst;
            }
        }
    }
    if (copyAmmo) {
        memset(out.mAmmoIds, 0, sizeof(out.mAmmoIds));
        memset(out.mAmmoCounts, 0, sizeof(out.mAmmoCounts));
        uint32_t dst = 0;
        for (uint32_t i = 0; i < ammoSlots && dst < 16; ++i) {
            const uintptr_t w = ammoBase + static_cast<uintptr_t>(i) * 0x10;
            if (!Readable(w + 0x08, 8)) break;
            const uint32_t id = Rd32(w + 0x08);
            const uint32_t cnt = Rd32(w + 0x0C);
            if (id != 0 && cnt != 0) {
                out.mAmmoIds[dst] = id;
                out.mAmmoCounts[dst] = cnt;
                ++dst;
            }
        }
    }
}

void CopyPlayerCurrentPouch(uintptr_t save, CAcEquip& out, bool copyItems, bool copyAmmo) {
    if (!save) return;
    CopyPouchWorksToAcEquip(save + kSaveOffItemPouch, 24, save + kSaveOffAmmoPouch, 24,
                            out, copyItems, copyAmmo);
}

// Resolve 1-based in-game Item Loadout slot (1..80, or 1..120) -> cItemMySet storage index via mItemSetIndices.
int32_t ResolveItemLoadoutStorageIdx(uintptr_t save, uint32_t oneBasedDisplaySlot) {
    if (!save || oneBasedDisplaySlot == 0 || oneBasedDisplaySlot > kItemSetCount) return -1;
    const uint32_t dispIdx = oneBasedDisplaySlot - 1;
    if (!Readable(save + kSaveOffItemSetIndices + dispIdx, 1)) return -1;
    const uint8_t storageIdx = Rd8(save + kSaveOffItemSetIndices + dispIdx);
    if (storageIdx >= kItemSetCount) return -1;
    return static_cast<int32_t>(storageIdx);
}

bool IsItemLoadoutStoragePopulated(uintptr_t save, uint32_t storageIdx, std::string& outName) {
    if (!save || storageIdx >= kItemSetCount) return false;
    if (Readable(save + kSaveOffItemSetPopBits + (storageIdx >> 5) * 4, 4)) {
        const uint32_t bits = Rd32(save + kSaveOffItemSetPopBits + (storageIdx >> 5) * 4);
        if (((bits >> (storageIdx & 31u)) & 1u) == 0) return false;
    }
    const uintptr_t entry = save + kSaveOffItemSets + static_cast<uintptr_t>(storageIdx) * kItemSetStride;
    if (!Readable(entry, kItemSetStride)) return false;
    char nameBuf[33] = {};
    memcpy(nameBuf, reinterpret_cast<const void*>(entry + 0x08), 32);
    outName = Trim(nameBuf);
    return true;
}

bool CopyPlayerItemLoadout(uintptr_t save, uint32_t oneBasedDisplaySlot, CAcEquip& out,
                           bool copyItems, bool copyAmmo, int32_t* outStorageIdx = nullptr) {
    const int32_t storageIdx = ResolveItemLoadoutStorageIdx(save, oneBasedDisplaySlot);
    if (storageIdx < 0) return false;
    std::string dummyName;
    if (!IsItemLoadoutStoragePopulated(save, static_cast<uint32_t>(storageIdx), dummyName)) return false;
    const uintptr_t entry = save + kSaveOffItemSets + static_cast<uintptr_t>(storageIdx) * kItemSetStride;
    if (!Readable(entry, kItemSetStride)) return false;
    CopyPouchWorksToAcEquip(entry + 0x28, 24, entry + 0x1A8, 16, out, copyItems, copyAmmo);
    if (outStorageIdx) *outStorageIdx = storageIdx;
    return true;
}

bool ReadSaveLayeredAndPigments(uintptr_t save, int32_t outLayered[6], PigmentData& outPigments) {
    if (!save || !Readable(save + kSaveOffLayeredIds, 24) ||
        !Readable(save + kSaveOffArmorPigments, 0x40)) {
        return false;
    }
    for (int i = 0; i < 6; ++i) {
        outLayered[i] = static_cast<int32_t>(Rd32(save + kSaveOffLayeredIds + static_cast<uintptr_t>(i) * 4));
    }
    outPigments.armorEnable    = Rd32(save + kSaveOffArmorPigments + 0x00);
    outPigments.armorRainbow   = Rd32(save + kSaveOffArmorPigments + 0x04);
    for (int i = 0; i < 6; ++i) outPigments.armorRgba[i] = Rd32(save + kSaveOffArmorPigments + 0x08 + i * 4);
    outPigments.layeredEnable  = Rd32(save + kSaveOffLayeredPigments + 0x00);
    outPigments.layeredRainbow = Rd32(save + kSaveOffLayeredPigments + 0x04);
    for (int i = 0; i < 6; ++i) outPigments.layeredRgba[i] = Rd32(save + kSaveOffLayeredPigments + 0x08 + i * 4);
    return true;
}

void WriteSaveLayeredIds(uintptr_t save, const int32_t layered[6]) {
    if (!save || !Readable(save + kSaveOffLayeredIds, 24)) return;
    for (int i = 0; i < 6; ++i) {
        *reinterpret_cast<int32_t*>(save + kSaveOffLayeredIds + static_cast<uintptr_t>(i) * 4) = layered[i];
    }
}

void WriteSavePigments(uintptr_t save, const PigmentData& p) {
    if (!save || !Readable(save + kSaveOffArmorPigments, 0x40)) return;
    *reinterpret_cast<uint32_t*>(save + kSaveOffArmorPigments + 0x00) = p.armorEnable;
    *reinterpret_cast<uint32_t*>(save + kSaveOffArmorPigments + 0x04) = p.armorRainbow;
    for (int i = 0; i < 6; ++i) {
        *reinterpret_cast<uint32_t*>(save + kSaveOffArmorPigments + 0x08 + i * 4) = p.armorRgba[i];
    }
    *reinterpret_cast<uint32_t*>(save + kSaveOffLayeredPigments + 0x00) = p.layeredEnable;
    *reinterpret_cast<uint32_t*>(save + kSaveOffLayeredPigments + 0x04) = p.layeredRainbow;
    for (int i = 0; i < 6; ++i) {
        *reinterpret_cast<uint32_t*>(save + kSaveOffLayeredPigments + 0x08 + i * 4) = p.layeredRgba[i];
    }
}

uint32_t ResolveLayeredModelId(int32_t layeredId, uint32_t slot) {
    if (layeredId < 0 || slot >= 6) return 0xFFFFFFFFu;
    const auto getLayered = reinterpret_cast<uintptr_t (*)(int32_t)>(g_base + kFnGetLayeredSet);
    const uintptr_t res = getLayered(layeredId);
    if (!res || !Readable(res + 0x18 + static_cast<uintptr_t>(slot) * 8, 8)) return 0xFFFFFFFFu;
    const uintptr_t armPtr = RdPtr(res + 0x18 + static_cast<uintptr_t>(slot) * 8);
    if (!armPtr || !Readable(armPtr + 0x1E, 2)) return 0xFFFFFFFFu;
    uint16_t modelId = 0;
    memcpy(&modelId, reinterpret_cast<const void*>(armPtr + 0x1E), sizeof(modelId));
    return static_cast<uint32_t>(modelId);
}

void ExtractWeaponExtrasFromWork(uintptr_t wpWork, CustomSetMeta& meta, bool usePendantOverride, int32_t pendantOverride) {
    if (!wpWork || !Readable(wpWork, kEquipWorkStride)) return;
    const int16_t layBase = static_cast<int16_t>(Rd16(wpWork + kEquipOffLayeredBase));
    const int16_t layParts = static_cast<int16_t>(Rd16(wpWork + kEquipOffLayeredParts));
    if (layBase >= 0 || layParts >= 0) {
        meta.hasWeaponLayered = true;
        meta.weaponLayeredBase = layBase;
        meta.weaponLayeredParts = layParts;
    }
    const int32_t pend = usePendantOverride ? pendantOverride
                                            : static_cast<int32_t>(Rd32(wpWork + kEquipOffPendant));
    if (pend >= 0) {
        meta.hasPendant = true;
        meta.pendantId = pend;
    }
    bool anyCustom = false;
    for (int i = 0; i < 12; ++i) {
        const uint8_t b = Rd8(wpWork + kEquipOffCustomParts + static_cast<uintptr_t>(i));
        meta.customParts[i] = b;
        if (b != 0xFFu) anyCustom = true;
    }
    meta.hasCustomParts = anyCustom;

    bool anySafi = false;
    for (int i = 0; i < 6; ++i) {
        const uint16_t v = Rd16(wpWork + kEquipOffSafiAwaken + static_cast<uintptr_t>(i) * 2);
        meta.safiAwaken[i] = v;
        if (v != 0) anySafi = true;
    }
    meta.hasSafiAwaken = anySafi;
}

void WriteWeaponExtrasToWork(uintptr_t wpWork, const CustomSetMeta& meta) {
    if (!wpWork || !Readable(wpWork, kEquipWorkStride)) return;
    if (meta.hasPendant) {
        *reinterpret_cast<int32_t*>(wpWork + kEquipOffPendant) = meta.pendantId;
    }
    if (meta.hasCustomParts) {
        memcpy(reinterpret_cast<void*>(wpWork + kEquipOffCustomParts), meta.customParts, sizeof(meta.customParts));
    }
    if (meta.hasWeaponLayered) {
        *reinterpret_cast<int16_t*>(wpWork + kEquipOffLayeredBase) = meta.weaponLayeredBase;
        *reinterpret_cast<int16_t*>(wpWork + kEquipOffLayeredParts) = meta.weaponLayeredParts;
    }
    if (meta.hasSafiAwaken) {
        memcpy(reinterpret_cast<void*>(wpWork + kEquipOffSafiAwaken), meta.safiAwaken, sizeof(meta.safiAwaken));
    }
}

void SyncCreateInfoWeaponExtrasFromWork(uintptr_t createInfo, uintptr_t wpWork) {
    if (!createInfo || !wpWork || !Readable(wpWork, kEquipWorkStride) ||
        !Readable(createInfo + kCreateInfoOffWpBlock, kCreateInfoWpBlockSize)) {
        return;
    }
    *reinterpret_cast<int32_t*>(createInfo + kCreateInfoOffPendant) =
        static_cast<int32_t>(Rd32(wpWork + kEquipOffPendant));
    *reinterpret_cast<int32_t*>(createInfo + kCreateInfoOffWpLayBase) =
        static_cast<int32_t>(static_cast<int16_t>(Rd16(wpWork + kEquipOffLayeredBase)));
    *reinterpret_cast<int32_t*>(createInfo + kCreateInfoOffWpLayParts) =
        static_cast<int32_t>(static_cast<int16_t>(Rd16(wpWork + kEquipOffLayeredParts)));
    memcpy(reinterpret_cast<void*>(createInfo + kCreateInfoOffCustomParts),
           reinterpret_cast<const void*>(wpWork + kEquipOffCustomParts), 12);
    memcpy(reinterpret_cast<void*>(createInfo + kCreateInfoOffSafiAwaken),
           reinterpret_cast<const void*>(wpWork + kEquipOffSafiAwaken), 12);
    const auto getSafiSkill = reinterpret_cast<uint32_t (*)(uintptr_t)>(g_base + kFnGetSafiSetSkill);
    *reinterpret_cast<uint32_t*>(createInfo + kCreateInfoOffSafiSkill) = getSafiSkill(wpWork);
}

void WriteWeaponExtrasToCreateInfo(uintptr_t createInfo, const CustomSetMeta& meta, uintptr_t wpWorkForSafi) {
    if (!createInfo || !Readable(createInfo + kCreateInfoOffWpBlock, kCreateInfoWpBlockSize)) return;
    if (meta.hasPendant) {
        *reinterpret_cast<int32_t*>(createInfo + kCreateInfoOffPendant) = meta.pendantId;
    }
    if (meta.hasWeaponLayered) {
        *reinterpret_cast<int32_t*>(createInfo + kCreateInfoOffWpLayBase) =
            static_cast<int32_t>(meta.weaponLayeredBase);
        *reinterpret_cast<int32_t*>(createInfo + kCreateInfoOffWpLayParts) =
            static_cast<int32_t>(meta.weaponLayeredParts);
    }
    if (meta.hasCustomParts) {
        memcpy(reinterpret_cast<void*>(createInfo + kCreateInfoOffCustomParts),
               meta.customParts, sizeof(meta.customParts));
    }
    if (meta.hasSafiAwaken) {
        memcpy(reinterpret_cast<void*>(createInfo + kCreateInfoOffSafiAwaken),
               meta.safiAwaken, sizeof(meta.safiAwaken));
        if (wpWorkForSafi && Readable(wpWorkForSafi, kEquipWorkStride)) {
            const auto getSafiSkill = reinterpret_cast<uint32_t (*)(uintptr_t)>(g_base + kFnGetSafiSetSkill);
            *reinterpret_cast<uint32_t*>(createInfo + kCreateInfoOffSafiSkill) = getSafiSkill(wpWorkForSafi);
        }
    }
}

void SyncCreateInfoLayeredAndPigments(uintptr_t createInfo, uintptr_t save, const CustomSetMeta& meta) {
    if (!createInfo || !save || (!meta.hasLayered && !meta.hasPigments && !meta.HasWeaponExtras())) return;
    if (!Readable(createInfo + kCreateInfoOffLayered, 24) ||
        !Readable(createInfo + kCreateInfoOffWpBlock, kCreateInfoWpBlockSize)) {
        return;
    }

    if (meta.hasLayered || meta.hasPigments) {
        // Preserve createInfo's weapon block (+0x1D8..+0x26B) across fillExtras so preview hunters
        // never inherit stale weapon data from save when only recomputing armor/layered pigments.
        uint8_t savedWpBlock[kCreateInfoWpBlockSize] = {};
        memcpy(savedWpBlock, reinterpret_cast<const void*>(createInfo + kCreateInfoOffWpBlock), sizeof(savedWpBlock));

        int32_t savedLayered[6] = {-1, -1, -1, -1, -1, -1};
        PigmentData savedPigments{};
        const bool hadSave = ReadSaveLayeredAndPigments(save, savedLayered, savedPigments);

        if (meta.hasLayered) {
            WriteSaveLayeredIds(save, meta.layered);
            for (uint32_t s = 0; s < 6; ++s) {
                *reinterpret_cast<uint32_t*>(createInfo + kCreateInfoOffLayered + static_cast<uintptr_t>(s) * 4) =
                    ResolveLayeredModelId(meta.layered[s], s);
            }
        }
        if (meta.hasPigments) {
            WriteSavePigments(save, meta.pigments);
        }

        // Recompute armor/layered pigment floats & rainbow bitmasks into createInfo from save.
        const auto fillExtras = reinterpret_cast<void (*)(void*, uintptr_t)>(g_base + kFnFillCreateInfoExtras);
        fillExtras(reinterpret_cast<void*>(createInfo), save);

        if (hadSave) {
            WriteSaveLayeredIds(save, savedLayered);
            WriteSavePigments(save, savedPigments);
        }
        memcpy(reinterpret_cast<void*>(createInfo + kCreateInfoOffWpBlock), savedWpBlock, sizeof(savedWpBlock));
    }

    if (meta.HasWeaponExtras()) {
        const uintptr_t wpWorkForSafi = (Rd8(save + kSaveOffIsArenaEquip) != 0) ? (save + kSaveOffArenaWeapon) : 0;
        WriteWeaponExtrasToCreateInfo(createInfo, meta, wpWorkForSafi);
    }
}

void ReadQuestRadialFromSave(uintptr_t save, char outNames[4][32], RadialSlotPayload outSlots[4][8],
                             uint32_t& outPadWheel, uint32_t& outPcWheel) {
    memset(outNames, 0, 4 * 32);
    memset(outSlots, 0, sizeof(RadialSlotPayload) * 4 * 8);
    outPadWheel = 0;
    outPcWheel = 0;
    if (!save || !Readable(save + kSaveOffRadialNames, 0x80) || !Readable(save + kSaveOffRadialSlots, 0x300)) {
        return;
    }
    memcpy(outNames, reinterpret_cast<const void*>(save + kSaveOffRadialNames), 4 * 32);
    for (uint32_t w = 0; w < 4; ++w) {
        for (uint32_t s = 0; s < 8; ++s) {
            const uintptr_t p = save + kSaveOffRadialSlots + static_cast<uintptr_t>(w * 8 + s) * 0x18;
            outSlots[w][s].type  = Rd32(p + 0x08);
            outSlots[w][s].id    = Rd32(p + 0x0C);
            outSlots[w][s].b0    = Rd8(p + 0x10);
            outSlots[w][s].b1    = Rd8(p + 0x11);
            outSlots[w][s].param = Rd32(p + 0x14);
        }
    }
    if (Readable(save + kSaveOffRadialWheelPad, 4)) outPadWheel = Rd32(save + kSaveOffRadialWheelPad);
    const uintptr_t userMgr = RdPtr(g_base + kPUserData);
    if (userMgr && Readable(userMgr + kUserOffRadialWheelPc, 4)) outPcWheel = Rd32(userMgr + kUserOffRadialWheelPc);
}

void WriteQuestRadialToSave(uintptr_t save, const char inNames[4][32], const RadialSlotPayload inSlots[4][8],
                            uint32_t padWheel, uint32_t pcWheel) {
    if (!save || !Readable(save + kSaveOffRadialNames, 0x80) || !Readable(save + kSaveOffRadialSlots, 0x300)) {
        return;
    }
    for (uint32_t w = 0; w < 4; ++w) {
        char* dst = reinterpret_cast<char*>(save + kSaveOffRadialNames + static_cast<uintptr_t>(w) * 32);
        memcpy(dst, inNames[w], 31);
        dst[31] = '\0';
        for (uint32_t s = 0; s < 8; ++s) {
            // Preserve cIconData::vft at +0x00; write only payload fields (+0x08..+0x17).
            const uintptr_t p = save + kSaveOffRadialSlots + static_cast<uintptr_t>(w * 8 + s) * 0x18;
            *reinterpret_cast<uint32_t*>(p + 0x08) = inSlots[w][s].type;
            *reinterpret_cast<uint32_t*>(p + 0x0C) = inSlots[w][s].id;
            *reinterpret_cast<uint8_t*>(p + 0x10)  = inSlots[w][s].b0;
            *reinterpret_cast<uint8_t*>(p + 0x11)  = inSlots[w][s].b1;
            *reinterpret_cast<uint32_t*>(p + 0x14) = inSlots[w][s].param;
        }
    }
    if (padWheel < 4 && Readable(save + kSaveOffRadialWheelPad, 4)) {
        *reinterpret_cast<uint32_t*>(save + kSaveOffRadialWheelPad) = padWheel;
    }
    const uintptr_t userMgr = RdPtr(g_base + kPUserData);
    if (pcWheel < 4 && userMgr && Readable(userMgr + kUserOffRadialWheelPc, 4)) {
        *reinterpret_cast<uint32_t*>(userMgr + kUserOffRadialWheelPc) = pcWheel;
    }
}

void CapturePreArenaSnapshot(uintptr_t save, const char* reason) {
    if (!save || !Readable(save + kSaveOffItemBarOrder, 0xA0) ||
        !Readable(save + kSaveOffAmmoBarOrder, 0xA0) ||
        !Readable(save + kSaveOffItemBarPrev, 0x3200)) {
        return;
    }
    PreArenaSnapshot snap{};
    memcpy(snap.itemBarRaw, reinterpret_cast<const void*>(save + kSaveOffItemBarOrder), sizeof(snap.itemBarRaw));
    memcpy(snap.ammoBarRaw, reinterpret_cast<const void*>(save + kSaveOffAmmoBarOrder), sizeof(snap.ammoBarRaw));
    memcpy(snap.itemPrevRaw, reinterpret_cast<const void*>(save + kSaveOffItemBarPrev), sizeof(snap.itemPrevRaw));

    // Normalize live player mantle item IDs -> slot tokens (0x357/0x358) using the player's own
    // equipped mantle tool IDs (save + 0xC4/0xC8), independent of whether 0x2691A0 is currently 1.
    const auto mantleToItem = reinterpret_cast<uint32_t (*)(int32_t)>(g_base + kFnMantleToolToItemId);
    const auto itemToToken  = reinterpret_cast<uint32_t (*)(uintptr_t, uint32_t)>(g_base + kFnItemIdToBarToken);
    const int32_t m0Tool = static_cast<int32_t>(Rd32(save + kSaveOffCurMantles + 0));
    const int32_t m1Tool = static_cast<int32_t>(Rd32(save + kSaveOffCurMantles + 4));
    const uint32_t m0Item = (m0Tool >= 0) ? mantleToItem(m0Tool) : 0u;
    const uint32_t m1Item = (m1Tool >= 0) ? mantleToItem(m1Tool) : 0u;
    for (int i = 0; i < 40; ++i) {
        const uint32_t id = snap.itemBarRaw[i];
        if (id == 0) {
            snap.itemBarTokens[i] = 0;
        } else if (m0Item != 0 && id == m0Item) {
            snap.itemBarTokens[i] = 0x357u;
        } else if (m1Item != 0 && id == m1Item) {
            snap.itemBarTokens[i] = 0x358u;
        } else {
            const uint32_t tok = itemToToken(save, id);
            snap.itemBarTokens[i] = (tok != 0) ? tok : id;
        }
    }

    int32_t dummyLayered[6] = {};
    ReadSaveLayeredAndPigments(save, dummyLayered, snap.pigments);
    ReadQuestRadialFromSave(save, snap.radialNames, snap.radialSlots, snap.radialWheelPad, snap.radialWheelPc);
    snap.valid = true;
    g_preArenaSnap = snap;

    uint32_t nonZeroBar = 0;
    for (int i = 0; i < 40; ++i) if (snap.itemBarRaw[i] != 0) ++nonZeroBar;
    uint32_t radialFilled = 0;
    for (int w = 0; w < 4; ++w)
        for (int s = 0; s < 8; ++s)
            if (snap.radialSlots[w][s].type != 0) ++radialFilled;
    Log("arena: captured pre-arena snapshot (%s): bar=%u [%u,%u,%u,%u,%u,%u] layered=[%d,%d,%d,%d,%d,%d] radial=%u/32 padW=%u pcW=%u",
        reason, nonZeroBar,
        snap.itemBarRaw[0], snap.itemBarRaw[1], snap.itemBarRaw[2],
        snap.itemBarRaw[3], snap.itemBarRaw[4], snap.itemBarRaw[5],
        dummyLayered[0], dummyLayered[1], dummyLayered[2],
        dummyLayered[3], dummyLayered[4], dummyLayered[5],
        radialFilled, snap.radialWheelPad, snap.radialWheelPc);
}

void BackupItemBarForArenaExit(uintptr_t save) {
    if (!save || !Readable(save + kSaveOffHasBarBackup, 1)) return;
    if (Rd8(save + kSaveOffHasBarBackup) != 0) return; // Already backed up natively
    if (!Readable(save + kSaveOffItemBarBak, 0xA0) ||
        !Readable(save + kSaveOffAmmoBarBak, 0xA0) ||
        !Readable(save + kSaveOffItemPrevBak, 0x3200)) {
        return;
    }
    if (g_preArenaSnap.valid) {
        memcpy(reinterpret_cast<void*>(save + kSaveOffItemBarBak), g_preArenaSnap.itemBarRaw, sizeof(g_preArenaSnap.itemBarRaw));
        memcpy(reinterpret_cast<void*>(save + kSaveOffAmmoBarBak), g_preArenaSnap.ammoBarRaw, sizeof(g_preArenaSnap.ammoBarRaw));
        memcpy(reinterpret_cast<void*>(save + kSaveOffItemPrevBak), g_preArenaSnap.itemPrevRaw, sizeof(g_preArenaSnap.itemPrevRaw));
    } else if (Readable(save + kSaveOffItemBarOrder, 0xA0) &&
               Readable(save + kSaveOffAmmoBarOrder, 0xA0) &&
               Readable(save + kSaveOffItemBarPrev, 0x3200)) {
        memcpy(reinterpret_cast<void*>(save + kSaveOffItemBarBak), reinterpret_cast<const void*>(save + kSaveOffItemBarOrder), 0xA0);
        memcpy(reinterpret_cast<void*>(save + kSaveOffAmmoBarBak), reinterpret_cast<const void*>(save + kSaveOffAmmoBarOrder), 0xA0);
        memcpy(reinterpret_cast<void*>(save + kSaveOffItemPrevBak), reinterpret_cast<const void*>(save + kSaveOffItemBarPrev), 0x3200);
    }
    *reinterpret_cast<uint8_t*>(save + kSaveOffHasBarBackup) = 1;
}

void RebuildItemBarPrevLinks(uintptr_t save) {
    if (!save || !Readable(save + kSaveOffItemBarOrder, 0xA0) || !Readable(save + kSaveOffItemBarPrev, 0x3200)) return;
    const auto itemToToken = reinterpret_cast<uint32_t (*)(uintptr_t, uint32_t)>(g_base + kFnItemIdToBarToken);
    auto* bar  = reinterpret_cast<uint32_t*>(save + kSaveOffItemBarOrder);
    auto* prev = reinterpret_cast<uint32_t*>(save + kSaveOffItemBarPrev);
    for (uint32_t i = 0; i < 40; ++i) {
        if (bar[i] == 0) continue;
        const uint32_t curTok = itemToToken(save, bar[i]);
        if (curTok >= 0xC80) continue;
        if (i == 0) {
            prev[curTok] = 0xAD7u;
        } else {
            prev[curTok] = itemToToken(save, bar[i - 1]);
        }
    }
}

void AppendMissingPouchItemsToBar(uintptr_t save) {
    if (!save) return;
    const auto appendBar    = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(g_base + kFnAppendItemBar);
    const auto mantleToItem = reinterpret_cast<uint32_t (*)(int32_t)>(g_base + kFnMantleToolToItemId);
    for (uint32_t i = 0; i < 24; ++i) {
        const uintptr_t w = save + kSaveOffItemPouch + static_cast<uintptr_t>(i) * 0x10;
        if (!Readable(w + 0x08, 8)) break;
        const uint32_t id = Rd32(w + 0x08);
        if (id != 0) appendBar(save, id);
    }
    for (uint32_t i = 0; i < 16; ++i) {
        const uintptr_t w = save + kSaveOffAmmoPouch + static_cast<uintptr_t>(i) * 0x10;
        if (!Readable(w + 0x08, 8)) break;
        const uint32_t id = Rd32(w + 0x08);
        if (id != 0) appendBar(save, id);
    }
    for (uint32_t i = 0; i < 5; ++i) {
        const uintptr_t w = save + kSaveOffSpecialPouch + static_cast<uintptr_t>(i) * 0x10;
        if (!Readable(w + 0x08, 8)) break;
        const uint32_t id = Rd32(w + 0x08);
        if (id != 0) appendBar(save, id);
    }
    const int32_t m0 = static_cast<int32_t>(Rd32(save + kSaveOffArenaMantle1Id));
    const int32_t m1 = static_cast<int32_t>(Rd32(save + kSaveOffArenaMantle2Id));
    if (m0 >= 0) {
        const uint32_t id = mantleToItem(m0);
        if (id != 0) appendBar(save, id);
    }
    if (m1 >= 0) {
        const uint32_t id = mantleToItem(m1);
        if (id != 0) appendBar(save, id);
    }
}

void RestoreCustomItemBarOrder(uintptr_t save, const CustomSetMeta& meta) {
    if (!save || !meta.keepItemBar) return;
    if (!Readable(save + kSaveOffItemBarOrder, 0xA0) ||
        !Readable(save + kSaveOffAmmoBarOrder, 0xA0) ||
        !Readable(save + kSaveOffItemBarPrev, 0x3200)) {
        return;
    }
    const auto tokToItem   = reinterpret_cast<uint32_t (*)(uintptr_t, uint32_t)>(g_base + kFnBarTokenToItemId);
    const auto sanitizeBar = reinterpret_cast<void (*)(uintptr_t)>(g_base + kFnSanitizeItemBar);

    if (meta.itemBarLoadoutStorageIdx >= 0 &&
        static_cast<uint32_t>(meta.itemBarLoadoutStorageIdx) < kItemSetCount) {
        const uint32_t sIdx = static_cast<uint32_t>(meta.itemBarLoadoutStorageIdx);
        if (sIdx < kItemSetUiCount) {
            const auto loadBar = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(g_base + kFnLoadItemSetBar);
            loadBar(save, sIdx);
        } else {
            const uintptr_t entry = save + kSaveOffItemSets + static_cast<uintptr_t>(sIdx) * kItemSetStride;
            if (Readable(entry, kItemSetStride)) {
                memcpy(reinterpret_cast<void*>(save + kSaveOffItemBarOrder),
                       reinterpret_cast<const void*>(entry + 0x2A8), 0xA0);
                memcpy(reinterpret_cast<void*>(save + kSaveOffAmmoBarOrder),
                       reinterpret_cast<const void*>(entry + 0x348), 0xA0);
                auto* bar = reinterpret_cast<uint32_t*>(save + kSaveOffItemBarOrder);
                for (int i = 0; i < 40; ++i) {
                    if (bar[i] != 0) bar[i] = tokToItem(save, bar[i]);
                }
                sanitizeBar(save);
                RebuildItemBarPrevLinks(save);
            }
        }
        AppendMissingPouchItemsToBar(save);
    } else if (g_preArenaSnap.valid) {
        auto* bar = reinterpret_cast<uint32_t*>(save + kSaveOffItemBarOrder);
        for (int i = 0; i < 40; ++i) {
            const uint32_t tok = g_preArenaSnap.itemBarTokens[i];
            bar[i] = (tok != 0) ? tokToItem(save, tok) : 0u;
        }
        memcpy(reinterpret_cast<void*>(save + kSaveOffAmmoBarOrder), g_preArenaSnap.ammoBarRaw, 0xA0);
        memcpy(reinterpret_cast<void*>(save + kSaveOffItemBarPrev), g_preArenaSnap.itemPrevRaw, 0x3200);
        sanitizeBar(save);
        RebuildItemBarPrevLinks(save);
        AppendMissingPouchItemsToBar(save);
    }
}

void RestoreCustomRadialMenu(uintptr_t save, const CustomSetMeta& meta) {
    if (!save || !meta.keepRadial) return;
    if (meta.radialLoadoutStorageIdx >= 0 &&
        static_cast<uint32_t>(meta.radialLoadoutStorageIdx) < kItemSetCount) {
        const uint32_t sIdx = static_cast<uint32_t>(meta.radialLoadoutStorageIdx);
        g_restoreRadialOnExit = true;
        if (sIdx < kItemSetUiCount) {
            const auto loadRadial = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(g_base + kFnLoadItemSetRadial);
            loadRadial(save, sIdx);
        } else {
            const uintptr_t entry = save + kSaveOffItemSets + static_cast<uintptr_t>(sIdx) * kItemSetStride;
            if (Readable(entry, kItemSetStride)) {
                char names[4][32] = {};
                RadialSlotPayload slots[4][8] = {};
                memcpy(names, reinterpret_cast<const void*>(entry + 0x3E8), 4 * 32);
                for (uint32_t w = 0; w < 4; ++w) {
                    for (uint32_t s = 0; s < 8; ++s) {
                        const uintptr_t p = entry + 0x468 + static_cast<uintptr_t>(w * 8 + s) * 0x18;
                        slots[w][s].type  = Rd32(p + 0x08);
                        slots[w][s].id    = Rd32(p + 0x0C);
                        slots[w][s].b0    = Rd8(p + 0x10);
                        slots[w][s].b1    = Rd8(p + 0x11);
                        slots[w][s].param = Rd32(p + 0x14);
                    }
                }
                WriteQuestRadialToSave(save, names, slots, g_preArenaSnap.radialWheelPad, g_preArenaSnap.radialWheelPc);
            }
        }
    } else if (g_preArenaSnap.valid) {
        WriteQuestRadialToSave(save, g_preArenaSnap.radialNames, g_preArenaSnap.radialSlots,
                               g_preArenaSnap.radialWheelPad, g_preArenaSnap.radialWheelPc);
    }
}

void ApplyWeaponWorkToAcEquip(uintptr_t save, uintptr_t wpWork, const int32_t* decoOverride,
                              const uint32_t* modOverride, CAcEquip& out) {
    const uint32_t wpType = Rd32(wpWork + 0x20);
    const uint32_t wpId = Rd32(wpWork + 0x24);
    out.mWpType = (wpType < 14) ? wpType : 0;
    out.mWpId = ResolveWeaponRowIndex(out.mWpType, wpId);

    for (int d = 0; d < 3; ++d) {
        const int32_t jid = decoOverride ? decoOverride[d]
                                         : static_cast<int32_t>(Rd32(wpWork + 0x30 + d * 4));
        out.mWeaponDecos[d] = ConvertJewelToItemId(jid);
    }

    if (out.mWpType == 12 || out.mWpType == 13) {
        for (int m = 0; m < 5; ++m) {
            out.mBowgunMods[m] = modOverride ? modOverride[m] : Rd32(wpWork + 0x3C + m * 4);
        }
    } else {
        for (int m = 0; m < 5; ++m) out.mBowgunMods[m] = 0xFFFFFFFFu;
    }

    if (out.mWpType == 10) {
        const uint32_t kinBoxIdx = modOverride ? modOverride[0] : Rd32(wpWork + 0x3C);
        if (kinBoxIdx < kEquipBoxCount) {
            const uintptr_t kinWork = save + kSaveOffEquipBox + static_cast<uintptr_t>(kinBoxIdx) * kEquipWorkStride;
            if (Readable(kinWork, kEquipWorkStride) && static_cast<int32_t>(Rd32(kinWork + 0x18)) == 4) {
                out.mKinsectId = ResolveKinsectRowIndex(Rd32(kinWork + 0x24));
                out.mKinsectLvl = Rd32(kinWork + 0x3C);
            }
        }
    }

    for (int s = 0; s < 3; ++s) {
        out.mSpecialUpgrades[s] = Rd32(wpWork + 0x50 + s * 4);
    }
    out.mAugExtraSlots = Rd8(wpWork + 0x68);
    out.mAttackAug     = Rd8(wpWork + 0x69);
    out.mAffinityAug   = Rd8(wpWork + 0x6A);
    out.mDefenseAug    = Rd8(wpWork + 0x6B);
    out.mDecoSlotAug   = Rd8(wpWork + 0x6C);
    out.mHealthAug     = Rd8(wpWork + 0x6D);
    out.mElementAug    = Rd8(wpWork + 0x6E);
}

void ApplyArmorOrCharmWorkToAcEquip(uintptr_t armWork, uint32_t expectedSlot,
                                    const int32_t* decoOverride, CAcEquip& out) {
    // In cUserData::mEquipment (verified in FUN_1413649f0):
    //   mEquipType (+0x18) == 0 -> Armor (mKind +0x20 is 0..4: head..legs)
    //   mEquipType (+0x18) == 2 -> Charm (slot 5; mKind is NOT reliably 5)
    const int32_t equipType = static_cast<int32_t>(Rd32(armWork + 0x18));
    uint32_t slot = expectedSlot;
    if (expectedSlot < 5) {
        if (equipType != 0) return;
        const uint32_t kind = Rd32(armWork + 0x20);
        if (kind >= 5) return;
        slot = kind;
    } else if (expectedSlot == 5) {
        if (equipType != 2 && equipType != 0) return;
        slot = 5;
    } else {
        return;
    }

    const int32_t rowIdx = ResolveArmorRowIndex(slot, Rd32(armWork + 0x24));
    if (rowIdx < 0) return;
    if (slot < 5) {
        out.mArmors[slot] = rowIdx;
        out.mArmorLevels[slot] = Rd32(armWork + 0x28);
    } else {
        out.mCharm = rowIdx;
    }
    const int32_t j0 = decoOverride ? decoOverride[0] : static_cast<int32_t>(Rd32(armWork + 0x30));
    const int32_t j1 = decoOverride ? decoOverride[1] : static_cast<int32_t>(Rd32(armWork + 0x34));
    const int32_t j2 = decoOverride ? decoOverride[2] : static_cast<int32_t>(Rd32(armWork + 0x38));
    out.mArmorDecoSlot1[slot] = ConvertJewelToItemId(j0);
    out.mArmorDecoSlot2[slot] = ConvertJewelToItemId(j1);
    out.mArmorDecoSlot3[slot] = ConvertJewelToItemId(j2);
}

void ApplyMantleToAcEquip(uintptr_t save, int mantleSlot, int32_t toolId,
                          const int32_t* decoOverride, CAcEquip& out) {
    if (mantleSlot < 0 || mantleSlot > 1 || toolId < 0 || static_cast<uint32_t>(toolId) >= kMantleWorkCount) return;
    out.mMantles[mantleSlot] = static_cast<uint32_t>(toolId);
    const auto isUpgraded = reinterpret_cast<bool (*)(uint32_t)>(g_base + kFnIsMantleUpgraded);
    const uint8_t upg = isUpgraded(static_cast<uint32_t>(toolId)) ? 1u : 0u;
    if (mantleSlot == 0) out.mMantle1Upgraded = upg;
    else out.mMantle2Upgraded = upg;

    const uintptr_t mWork = save + kSaveOffMantleWorks + static_cast<uintptr_t>(toolId) * kEquipWorkStride;
    if (decoOverride) {
        out.mMantleDecoSlot1[mantleSlot] = ConvertJewelToItemId(decoOverride[0]);
        out.mMantleDecoSlot2[mantleSlot] = ConvertJewelToItemId(decoOverride[1]);
        out.mMantleDecoSlot3[mantleSlot] = ConvertJewelToItemId(decoOverride[2]);
    } else if (Readable(mWork, kEquipWorkStride)) {
        out.mMantleDecoSlot1[mantleSlot] = ConvertJewelToItemId(static_cast<int32_t>(Rd32(mWork + 0x30)));
        out.mMantleDecoSlot2[mantleSlot] = ConvertJewelToItemId(static_cast<int32_t>(Rd32(mWork + 0x34)));
        out.mMantleDecoSlot3[mantleSlot] = ConvertJewelToItemId(static_cast<int32_t>(Rd32(mWork + 0x38)));
    }
}

bool ExtractPlayerCurrentEquip(uintptr_t save, CAcEquip& out, CustomSetMeta* outMeta = nullptr) {
    if (!save || !Readable(save + kSaveOffCurEquipSlots, 0x24)) return false;
    out = MakeEmptyAcEquip();

    const uint32_t wpBoxIdx = Rd32(save + kSaveOffCurEquipSlots);
    if (wpBoxIdx >= kEquipBoxCount) return false;
    const uintptr_t wpWork = save + kSaveOffEquipBox + static_cast<uintptr_t>(wpBoxIdx) * kEquipWorkStride;
    if (!Readable(wpWork, kEquipWorkStride) || static_cast<int32_t>(Rd32(wpWork + 0x18)) != 1) return false;
    ApplyWeaponWorkToAcEquip(save, wpWork, nullptr, nullptr, out);

    for (uint32_t i = 0; i < 6; ++i) {
        const uint32_t boxIdx = Rd32(save + kSaveOffCurEquipSlots + (i + 1) * 4);
        if (boxIdx >= kEquipBoxCount) continue;
        const uintptr_t armWork = save + kSaveOffEquipBox + static_cast<uintptr_t>(boxIdx) * kEquipWorkStride;
        if (!Readable(armWork, kEquipWorkStride)) continue;
        ApplyArmorOrCharmWorkToAcEquip(armWork, i, nullptr, out);
    }

    for (int m = 0; m < 2; ++m) {
        const int32_t toolId = static_cast<int32_t>(Rd32(save + kSaveOffCurMantles + m * 4));
        ApplyMantleToAcEquip(save, m, toolId, nullptr, out);
    }

    CopyPlayerCurrentPouch(save, out, true, true);
    if (outMeta) {
        ExtractWeaponExtrasFromWork(wpWork, *outMeta, false, -1);
        if (ReadSaveLayeredAndPigments(save, outMeta->layered, outMeta->pigments)) {
            outMeta->hasLayered = true;
            outMeta->hasPigments = true;
        }
        outMeta->keepItemBar = true;
        outMeta->keepRadial = true;
    }
    return true;
}

bool ExtractPlayerLoadoutEquip(uintptr_t save, uint32_t oneBasedSlot, CAcEquip& out,
                               std::string* outName = nullptr, CustomSetMeta* outMeta = nullptr) {
    if (!save || oneBasedSlot == 0 || oneBasedSlot > kEquipLoadoutCount) return false;
    const uintptr_t entry = save + kSaveOffEquipLoadouts + static_cast<uintptr_t>(oneBasedSlot - 1) * kEquipLoadoutStride;
    if (!Readable(entry, kEquipLoadoutStride)) return false;

    const uint32_t wpBoxIdx = Rd32(entry + 0x10C);
    if (wpBoxIdx >= kEquipBoxCount) return false;
    const uintptr_t wpWork = save + kSaveOffEquipBox + static_cast<uintptr_t>(wpBoxIdx) * kEquipWorkStride;
    if (!Readable(wpWork, kEquipWorkStride) || static_cast<int32_t>(Rd32(wpWork + 0x18)) != 1) return false;

    out = MakeEmptyAcEquip();
    if (outName) {
        char nameBuf[256] = {};
        memcpy(nameBuf, reinterpret_cast<const void*>(entry + 0x0C), 255);
        *outName = Trim(nameBuf);
    }

    int32_t wpDecos[3] = {
        static_cast<int32_t>(Rd32(entry + 0x130)),
        static_cast<int32_t>(Rd32(entry + 0x134)),
        static_cast<int32_t>(Rd32(entry + 0x138)),
    };
    uint32_t wpMods[5] = {
        Rd32(entry + 0x19C), Rd32(entry + 0x1A0), Rd32(entry + 0x1A4),
        Rd32(entry + 0x1A8), Rd32(entry + 0x1AC),
    };
    ApplyWeaponWorkToAcEquip(save, wpWork, wpDecos, wpMods, out);

    for (uint32_t slot = 1; slot <= 6; ++slot) {
        const uint32_t boxIdx = Rd32(entry + 0x10C + slot * 4);
        if (boxIdx >= kEquipBoxCount) continue;
        const uintptr_t armWork = save + kSaveOffEquipBox + static_cast<uintptr_t>(boxIdx) * kEquipWorkStride;
        if (!Readable(armWork, kEquipWorkStride)) continue;
        int32_t decos[3] = {
            static_cast<int32_t>(Rd32(entry + 0x130 + slot * 12 + 0)),
            static_cast<int32_t>(Rd32(entry + 0x130 + slot * 12 + 4)),
            static_cast<int32_t>(Rd32(entry + 0x130 + slot * 12 + 8)),
        };
        ApplyArmorOrCharmWorkToAcEquip(armWork, slot - 1, decos, out);
    }

    for (int m = 0; m < 2; ++m) {
        const int32_t toolId = static_cast<int32_t>(Rd32(entry + 0x128 + m * 4));
        const uint32_t slot = static_cast<uint32_t>(7 + m);
        int32_t decos[3] = {
            static_cast<int32_t>(Rd32(entry + 0x130 + slot * 12 + 0)),
            static_cast<int32_t>(Rd32(entry + 0x130 + slot * 12 + 4)),
            static_cast<int32_t>(Rd32(entry + 0x130 + slot * 12 + 8)),
        };
        ApplyMantleToAcEquip(save, m, toolId, decos, out);
    }

    // Default pouch to player's current pouch; can be overridden via base_item_loadout / items / ammo.
    CopyPlayerCurrentPouch(save, out, true, true);
    if (outMeta) {
        // Weapon layered / custom parts / Safi awakenings live on wpWork; loadout pendant is at entry + 0x2A8.
        const int32_t loadoutPendant = static_cast<int32_t>(Rd32(entry + 0x2A8));
        ExtractWeaponExtrasFromWork(wpWork, *outMeta, true, loadoutPendant);
        // cEquipMySetParam offsets (verified in FUN_141352a80 & FUN_141e032b0):
        //   +0x250..0x26F: armor pigments, +0x270..0x287: layered[6], +0x288..0x2A7: layered pigments
        outMeta->hasLayered = true;
        outMeta->hasPigments = true;
        for (int i = 0; i < 6; ++i) {
            outMeta->layered[i] = static_cast<int32_t>(Rd32(entry + 0x270 + static_cast<uintptr_t>(i) * 4));
        }
        outMeta->pigments.armorEnable    = Rd32(entry + 0x250);
        outMeta->pigments.armorRainbow   = Rd32(entry + 0x254);
        for (int i = 0; i < 6; ++i) outMeta->pigments.armorRgba[i] = Rd32(entry + 0x258 + i * 4);
        outMeta->pigments.layeredEnable  = Rd32(entry + 0x288);
        outMeta->pigments.layeredRainbow = Rd32(entry + 0x28C);
        for (int i = 0; i < 6; ++i) outMeta->pigments.layeredRgba[i] = Rd32(entry + 0x290 + i * 4);
        outMeta->keepItemBar = true;
        outMeta->keepRadial = true;
    }
    return true;
}

uintptr_t GetActiveSave() {
    const uintptr_t userMgr = RdPtr(g_base + kPUserData);
    if (!userMgr) return 0;
    const auto getSave = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnGetSelectedSave);
    return getSave(userMgr);
}

void WriteAcEquipSection(FILE* f, uint32_t setIdx, const CAcEquip& e, const char* comment,
                         const CustomSetMeta* meta = nullptr) {
    fprintf(f, "[set_%u]\n", setIdx);
    if (comment && comment[0] != '\0') {
        fprintf(f, "; %s\n", comment);
    }
    fprintf(f, "; Weapon: %s\n", WeaponTypeName(e.mWpType));
    fprintf(f, "wp_type=%u\n", e.mWpType);
    fprintf(f, "wp_id=%u\n", e.mWpId);
    fprintf(f, "bowgun_mods=%d,%d,%d,%d,%d\n",
            static_cast<int32_t>(e.mBowgunMods[0]), static_cast<int32_t>(e.mBowgunMods[1]),
            static_cast<int32_t>(e.mBowgunMods[2]), static_cast<int32_t>(e.mBowgunMods[3]),
            static_cast<int32_t>(e.mBowgunMods[4]));
    fprintf(f, "head=%d\nchest=%d\narms=%d\nwaist=%d\nlegs=%d\ncharm=%d\n",
            e.mArmors[0], e.mArmors[1], e.mArmors[2], e.mArmors[3], e.mArmors[4], e.mCharm);
    fprintf(f, "armor_levels=%u,%u,%u,%u,%u\n",
            e.mArmorLevels[0], e.mArmorLevels[1], e.mArmorLevels[2],
            e.mArmorLevels[3], e.mArmorLevels[4]);
    fprintf(f, "mantle1=%d\nmantle2=%d\nmantle1_upgraded=%u\nmantle2_upgraded=%u\n",
            static_cast<int32_t>(e.mMantles[0]), static_cast<int32_t>(e.mMantles[1]),
            static_cast<unsigned>(e.mMantle1Upgraded), static_cast<unsigned>(e.mMantle2Upgraded));
    fprintf(f, "weapon_decos=%u,%u,%u\n", e.mWeaponDecos[0], e.mWeaponDecos[1], e.mWeaponDecos[2]);
    static const char* kArmorDecoKeys[6] = {
        "head_decos", "chest_decos", "arms_decos", "waist_decos", "legs_decos", "charm_decos"
    };
    for (int a = 0; a < 6; ++a) {
        fprintf(f, "%s=%u,%u,%u\n", kArmorDecoKeys[a],
                e.mArmorDecoSlot1[a], e.mArmorDecoSlot2[a], e.mArmorDecoSlot3[a]);
    }
    fprintf(f, "mantle1_decos=%u,%u,%u\n",
            e.mMantleDecoSlot1[0], e.mMantleDecoSlot2[0], e.mMantleDecoSlot3[0]);
    fprintf(f, "mantle2_decos=%u,%u,%u\n",
            e.mMantleDecoSlot1[1], e.mMantleDecoSlot2[1], e.mMantleDecoSlot3[1]);
    fprintf(f, "kinsect_id=%d\nkinsect_level=%u\n",
            static_cast<int32_t>(e.mKinsectId), e.mKinsectLvl);
    fprintf(f, "special_upgrades=%u,%u,%u\n",
            e.mSpecialUpgrades[0], e.mSpecialUpgrades[1], e.mSpecialUpgrades[2]);
    fprintf(f, "aug_extra_slots=%u\naug_attack=%u\naug_affinity=%u\naug_defense=%u\n"
               "aug_slot=%u\naug_health=%u\naug_element=%u\n",
            e.mAugExtraSlots, e.mAttackAug, e.mAffinityAug, e.mDefenseAug,
            e.mDecoSlotAug, e.mHealthAug, e.mElementAug);
    if (meta && meta->hasWeaponLayered) {
        fprintf(f, "weapon_layered=%d,%d\n",
                static_cast<int>(meta->weaponLayeredBase), static_cast<int>(meta->weaponLayeredParts));
    }
    if (meta && meta->hasPendant) {
        fprintf(f, "pendant=%d\n", meta->pendantId);
    }
    if (meta && meta->hasCustomParts) {
        int lastUsed = -1;
        for (int c = 11; c >= 0; --c) {
            if (meta->customParts[c] != 0xFFu) { lastUsed = c; break; }
        }
        if (lastUsed >= 0) {
            fprintf(f, "custom_upgrades=");
            for (int c = 0; c <= lastUsed; ++c) {
                if (c > 0) fputc(',', f);
                fprintf(f, "%u", static_cast<unsigned>(meta->customParts[c]));
            }
            fputc('\n', f);
        }
    }
    if (meta && meta->hasSafiAwaken) {
        fprintf(f, "safi_awakenings=%u,%u,%u,%u,%u,%u\n",
                static_cast<unsigned>(meta->safiAwaken[0]), static_cast<unsigned>(meta->safiAwaken[1]),
                static_cast<unsigned>(meta->safiAwaken[2]), static_cast<unsigned>(meta->safiAwaken[3]),
                static_cast<unsigned>(meta->safiAwaken[4]), static_cast<unsigned>(meta->safiAwaken[5]));
    }
    if (meta && meta->hasLayered) {
        fprintf(f, "layered=%d,%d,%d,%d,%d,%d\n",
                meta->layered[0], meta->layered[1], meta->layered[2],
                meta->layered[3], meta->layered[4], meta->layered[5]);
    }
    if (meta && meta->hasPigments) {
        if (meta->pigments.armorEnable != 0 || meta->pigments.armorRainbow != 0) {
            fprintf(f, "armor_pigments=0x%X,0x%X,0x%08X,0x%08X,0x%08X,0x%08X,0x%08X,0x%08X\n",
                    meta->pigments.armorEnable, meta->pigments.armorRainbow,
                    meta->pigments.armorRgba[0], meta->pigments.armorRgba[1], meta->pigments.armorRgba[2],
                    meta->pigments.armorRgba[3], meta->pigments.armorRgba[4], meta->pigments.armorRgba[5]);
        }
        if (meta->pigments.layeredEnable != 0 || meta->pigments.layeredRainbow != 0) {
            fprintf(f, "layered_pigments=0x%X,0x%X,0x%08X,0x%08X,0x%08X,0x%08X,0x%08X,0x%08X\n",
                    meta->pigments.layeredEnable, meta->pigments.layeredRainbow,
                    meta->pigments.layeredRgba[0], meta->pigments.layeredRgba[1], meta->pigments.layeredRgba[2],
                    meta->pigments.layeredRgba[3], meta->pigments.layeredRgba[4], meta->pigments.layeredRgba[5]);
        }
    }
    if (meta && meta->keepItemBar) {
        fprintf(f, "keep_item_bar=1\n");
    }
    if (meta && meta->keepRadial) {
        fprintf(f, "keep_radial=1\n");
    }
    fprintf(f, "items=");
    bool first = true;
    for (int k = 0; k < 24; ++k) {
        if (e.mItemIds[k] == 0 || e.mItemCounts[k] == 0) continue;
        if (!first) fputc(',', f);
        fprintf(f, "%u:%u", e.mItemIds[k], e.mItemCounts[k]);
        first = false;
    }
    fputc('\n', f);
    fprintf(f, "ammo=");
    first = true;
    for (int k = 0; k < 16; ++k) {
        if (e.mAmmoIds[k] == 0 || e.mAmmoCounts[k] == 0) continue;
        if (!first) fputc(',', f);
        fprintf(f, "%u:%u", e.mAmmoIds[k], e.mAmmoCounts[k]);
        first = false;
    }
    fprintf(f, "\n\n");
}

void DumpVanillaSetsToFile(uint32_t questId, uintptr_t rAcEquip) {
    const uint32_t count = GetRAcEquipCount(rAcEquip);
    if (count == 0) {
        Log("arena: dump_sets skipped (quest %u has 0 rAcEquip entries)", questId);
        return;
    }
    const std::string outPath = g_dllDir + "\\arena_equip_dump.ini";
    FILE* f = nullptr;
    if (fopen_s(&f, outPath.c_str(), "wb") != 0 || !f) {
        Log("arena: failed to open %s for dump", outPath.c_str());
        return;
    }
    fprintf(f, "; Dumped vanilla rAcEquip presets for quest_id=%u (%u sets)\n", questId, count);
    fprintf(f, "; Copy this file (e.g. to arena_equip_custom.ini), set arena_equip_file=arena_equip_custom.ini\n");
    fprintf(f, "; in auto_quest_start.ini, and edit set_count (1..%u) or any [set_N] fields.\n\n", kMaxCustomSets);
    fprintf(f, "[arena_equip]\nset_count=%u\n\n", count);

    for (uint32_t i = 0; i < count; ++i) {
        const CAcEquip* e = GetRAcEquipAt(rAcEquip, i);
        if (!e) continue;
        WriteAcEquipSection(f, i, *e, nullptr);
    }
    fclose(f);
    Log("arena: dumped %u vanilla sets for quest %u to %s", count, questId, outPath.c_str());
}

void DumpPlayerEquipToFile() {
    const uintptr_t save = GetActiveSave();
    if (!save) {
        Log("arena: player equip dump skipped (no active save)");
        return;
    }

    struct ExportedSet {
        CAcEquip eq;
        CustomSetMeta meta;
        std::string comment;
    };
    std::vector<ExportedSet> sets;

    CAcEquip cur{};
    CustomSetMeta curMeta{};
    if (ExtractPlayerCurrentEquip(save, cur, &curMeta)) {
        sets.push_back(ExportedSet{cur, curMeta, "Player Currently Equipped (live shortcut: base_player=current)"});
    }

    uint32_t totalNonEmptyLoadouts = 0;
    for (uint32_t slot = 1; slot <= kEquipLoadoutCount; ++slot) {
        CAcEquip ld{};
        CustomSetMeta ldMeta{};
        std::string name;
        if (!ExtractPlayerLoadoutEquip(save, slot, ld, &name, &ldMeta)) continue;
        ++totalNonEmptyLoadouts;
        if (sets.size() < kMaxCustomSets) {
            std::string cmt = "Equipment Loadout #" + std::to_string(slot);
            if (!name.empty()) cmt += " (" + name + ")";
            cmt += " — live shortcut: base_loadout=" + std::to_string(slot);
            sets.push_back(ExportedSet{ld, ldMeta, cmt});
        }
    }

    if (sets.empty()) {
        Log("arena: player equip dump skipped (0 sets extracted)");
        return;
    }

    const std::string outPath = g_dllDir + "\\arena_player_equip_dump.ini";
    FILE* f = nullptr;
    if (fopen_s(&f, outPath.c_str(), "wb") != 0 || !f) {
        Log("arena: failed to open %s for player dump", outPath.c_str());
        return;
    }

    // Write UTF-8 BOM so Windows Notepad / editors display CJK loadout names properly.
    const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
    fwrite(bom, 1, 3, f);

    fprintf(f, "; Dumped from your active save: current gear + %u saved Equipment Loadouts (capped to %u sets)\n",
            totalNonEmptyLoadouts, kMaxCustomSets);
    fprintf(f, "; Includes charm, armor & weapon layered, pigments, pendant, custom/Safi upgrades, item bar order & radial menu flags.\n");
    fprintf(f, "; You can EITHER:\n");
    fprintf(f, ";   1) Set arena_equip_file=arena_player_equip_dump.ini directly to pick from your own builds, OR\n");
    fprintf(f, ";   2) Copy any [set_N] block into arena_equip_custom.ini, OR\n");
    fprintf(f, ";   3) Use dynamic shortcuts in [set_N]: base_player=current / base_loadout=<1..224> / base_item_loadout=<1..80>\n\n");
    fprintf(f, "[arena_equip]\nset_count=%u\n\n", static_cast<unsigned>(sets.size()));

    for (size_t i = 0; i < sets.size(); ++i) {
        WriteAcEquipSection(f, static_cast<uint32_t>(i), sets[i].eq, sets[i].comment.c_str(), &sets[i].meta);
    }

    // Append a reference table of populated Item Loadouts in exact in-game display order (mItemSetIndices).
    fprintf(f, "; === Reference: Populated Item Loadouts (in-game order; use base_item_loadout / item_bar_loadout / radial_loadout=<N>) ===\n");
    uint32_t itemLoadoutFound = 0;
    for (uint32_t dispSlot = 1; dispSlot <= kItemSetUiCount; ++dispSlot) {
        const int32_t storageIdx = ResolveItemLoadoutStorageIdx(save, dispSlot);
        if (storageIdx < 0) continue;
        std::string name;
        if (!IsItemLoadoutStoragePopulated(save, static_cast<uint32_t>(storageIdx), name)) continue;
        fprintf(f, ";   base_item_loadout=%u  (%s)\n", dispSlot, name.empty() ? "Unnamed" : name.c_str());
        ++itemLoadoutFound;
    }
    if (itemLoadoutFound == 0) {
        fprintf(f, ";   (none)\n");
    }

    fclose(f);
    Log("arena: dumped player gear (%u sets: current + %u/%u loadouts, %u item loadouts) to %s",
        static_cast<unsigned>(sets.size()),
        sets.size() > 1 ? static_cast<unsigned>(sets.size() - 1) : 0u,
        totalNonEmptyLoadouts, itemLoadoutFound, outPath.c_str());
}

void ParseUintCsv(const std::string& val, uint32_t* out, size_t maxCount) {
    for (size_t i = 0; i < maxCount; ++i) out[i] = 0;
    size_t pos = 0, idx = 0;
    while (pos <= val.size() && idx < maxCount) {
        size_t comma = val.find(',', pos);
        if (comma == std::string::npos) comma = val.size();
        const std::string tok = Trim(val.substr(pos, comma - pos));
        if (!tok.empty()) out[idx] = static_cast<uint32_t>(strtoll(tok.c_str(), nullptr, 0));
        ++idx;
        if (comma == val.size()) break;
        pos = comma + 1;
    }
}

void ParseItemPairs(const std::string& val, uint32_t* ids, uint32_t* counts, size_t maxCount) {
    for (size_t i = 0; i < maxCount; ++i) {
        ids[i] = 0;
        counts[i] = 0;
    }
    size_t pos = 0, idx = 0;
    while (pos < val.size() && idx < maxCount) {
        size_t comma = val.find(',', pos);
        if (comma == std::string::npos) comma = val.size();
        const std::string tok = Trim(val.substr(pos, comma - pos));
        if (!tok.empty()) {
            const size_t colon = tok.find(':');
            if (colon != std::string::npos) {
                const uint32_t id = static_cast<uint32_t>(strtoul(Trim(tok.substr(0, colon)).c_str(), nullptr, 0));
                const uint32_t cnt = static_cast<uint32_t>(strtoul(Trim(tok.substr(colon + 1)).c_str(), nullptr, 0));
                if (id != 0 && cnt != 0) {
                    ids[idx] = id;
                    counts[idx] = cnt;
                    ++idx;
                }
            }
        }
        if (comma == val.size()) break;
        pos = comma + 1;
    }
}

// (MakeEmptyAcEquip moved above ResolveWeaponRowIndex)

struct IniKV {
    std::string key;
    std::string val;
};

struct IniSection {
    std::string name;
    std::vector<IniKV> kvs;
};

bool ParseIniFile(const std::string& path, std::vector<IniSection>& outSections) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t pos = 0;
    if (data.size() >= 3 && static_cast<uint8_t>(data[0]) == 0xEF &&
        static_cast<uint8_t>(data[1]) == 0xBB && static_cast<uint8_t>(data[2]) == 0xBF) {
        pos = 3;
    }
    IniSection* cur = nullptr;
    while (pos < data.size()) {
        size_t e = data.find('\n', pos);
        if (e == std::string::npos) e = data.size();
        std::string line = Trim(data.substr(pos, e - pos));
        pos = e + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            outSections.push_back(IniSection{ToLower(Trim(line.substr(1, line.size() - 2))), {}});
            cur = &outSections.back();
            continue;
        }
        if (!cur) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        cur->kvs.push_back(IniKV{ToLower(Trim(line.substr(0, eq))), Trim(line.substr(eq + 1))});
    }
    return true;
}

const IniSection* FindSection(const std::vector<IniSection>& secs, const std::string& name) {
    for (const auto& s : secs) {
        if (s.name == name) return &s;
    }
    return nullptr;
}

std::string ResolveCustomEquipPath() {
    if (g_cfg.equip_file.empty()) return {};
    const std::string& p = g_cfg.equip_file;
    if (p.size() >= 2 && (p[1] == ':' || (p[0] == '\\' && p[1] == '\\'))) return p;
    return g_dllDir + "\\" + p;
}

uintptr_t GetPlayerCurrentWeaponWork(uintptr_t save) {
    if (!save || !Readable(save + kSaveOffCurEquipSlots, 4)) return 0;
    const uint32_t wpBoxIdx = Rd32(save + kSaveOffCurEquipSlots);
    if (wpBoxIdx >= kEquipBoxCount) return 0;
    const uintptr_t wpWork = save + kSaveOffEquipBox + static_cast<uintptr_t>(wpBoxIdx) * kEquipWorkStride;
    if (!Readable(wpWork, kEquipWorkStride) || static_cast<int32_t>(Rd32(wpWork + 0x18)) != 1) return 0;
    return wpWork;
}

void ApplyOverridesToEquip(CAcEquip& e, CustomSetMeta& meta, const IniSection& sec, uintptr_t save) {
    // If wp_type is explicitly changed to another weapon class, clear inherited weapon-class-specific
    // extras (layered weapon, custom parts, Safi awakenings) before processing explicit overrides.
    for (const auto& kv : sec.kvs) {
        if (kv.key == "wp_type") {
            const uint32_t newType = static_cast<uint32_t>(strtoul(kv.val.c_str(), nullptr, 0));
            if (newType <= 13 && newType != e.mWpType) {
                e.mWpType = newType;
                meta.hasWeaponLayered = false;
                meta.weaponLayeredBase = -1;
                meta.weaponLayeredParts = -1;
                meta.hasCustomParts = false;
                memset(meta.customParts, 0xFF, sizeof(meta.customParts));
                meta.hasSafiAwaken = false;
                memset(meta.safiAwaken, 0, sizeof(meta.safiAwaken));
            }
        }
    }

    for (const auto& kv : sec.kvs) {
        const std::string& k = kv.key;
        const std::string& v = kv.val;
        if (k == "base_quest" || k == "base_set" || k == "base_player" ||
            k == "base_loadout" || k == "base_item_loadout") continue;
        if (k == "wp_type") e.mWpType = static_cast<uint32_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "wp_id") e.mWpId = static_cast<uint32_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "bowgun_mods") ParseUintCsv(v, e.mBowgunMods, 5);
        else if (k == "head") e.mArmors[0] = static_cast<int32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "chest") e.mArmors[1] = static_cast<int32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "arms") e.mArmors[2] = static_cast<int32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "waist") e.mArmors[3] = static_cast<int32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "legs") e.mArmors[4] = static_cast<int32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "charm") e.mCharm = static_cast<int32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "armor_levels") ParseUintCsv(v, e.mArmorLevels, 5);
        else if (k == "mantle1") e.mMantles[0] = static_cast<uint32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "mantle2") e.mMantles[1] = static_cast<uint32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "mantle1_upgraded") e.mMantle1Upgraded = static_cast<uint8_t>(atoi(v.c_str()) != 0 ? 1 : 0);
        else if (k == "mantle2_upgraded") e.mMantle2Upgraded = static_cast<uint8_t>(atoi(v.c_str()) != 0 ? 1 : 0);
        else if (k == "weapon_decos") ParseUintCsv(v, e.mWeaponDecos, 3);
        else if (k == "head_decos" || k == "chest_decos" || k == "arms_decos" ||
                 k == "waist_decos" || k == "legs_decos" || k == "charm_decos") {
            int slot = 0;
            if (k == "chest_decos") slot = 1;
            else if (k == "arms_decos") slot = 2;
            else if (k == "waist_decos") slot = 3;
            else if (k == "legs_decos") slot = 4;
            else if (k == "charm_decos") slot = 5;
            uint32_t d[3] = {};
            ParseUintCsv(v, d, 3);
            e.mArmorDecoSlot1[slot] = d[0];
            e.mArmorDecoSlot2[slot] = d[1];
            e.mArmorDecoSlot3[slot] = d[2];
        } else if (k == "mantle1_decos" || k == "mantle2_decos") {
            const int m = (k == "mantle2_decos") ? 1 : 0;
            uint32_t d[3] = {};
            ParseUintCsv(v, d, 3);
            e.mMantleDecoSlot1[m] = d[0];
            e.mMantleDecoSlot2[m] = d[1];
            e.mMantleDecoSlot3[m] = d[2];
        } else if (k == "kinsect_id") e.mKinsectId = static_cast<uint32_t>(strtol(v.c_str(), nullptr, 0));
        else if (k == "kinsect_level") e.mKinsectLvl = static_cast<uint32_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "special_upgrades") ParseUintCsv(v, e.mSpecialUpgrades, 3);
        else if (k == "aug_extra_slots") e.mAugExtraSlots = static_cast<uint8_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "aug_attack") e.mAttackAug = static_cast<uint8_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "aug_affinity") e.mAffinityAug = static_cast<uint8_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "aug_defense") e.mDefenseAug = static_cast<uint8_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "aug_slot") e.mDecoSlotAug = static_cast<uint8_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "aug_health") e.mHealthAug = static_cast<uint8_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "aug_element") e.mElementAug = static_cast<uint8_t>(strtoul(v.c_str(), nullptr, 0));
        else if (k == "weapon_layered") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                const uintptr_t wpWork = GetPlayerCurrentWeaponWork(save);
                if (wpWork && Rd32(wpWork + 0x20) == e.mWpType) {
                    const int16_t layBase = static_cast<int16_t>(Rd16(wpWork + kEquipOffLayeredBase));
                    const int16_t layParts = static_cast<int16_t>(Rd16(wpWork + kEquipOffLayeredParts));
                    meta.weaponLayeredBase = layBase;
                    meta.weaponLayeredParts = layParts;
                    meta.hasWeaponLayered = (layBase >= 0 || layParts >= 0);
                }
            } else if (lv == "none" || lv == "off" || lv == "default") {
                meta.weaponLayeredBase = -1;
                meta.weaponLayeredParts = -1;
                meta.hasWeaponLayered = false;
            } else {
                int32_t vals[2] = {-1, -1};
                size_t pos = 0, idx = 0;
                while (pos <= v.size() && idx < 2) {
                    size_t comma = v.find(',', pos);
                    if (comma == std::string::npos) comma = v.size();
                    const std::string tok = Trim(v.substr(pos, comma - pos));
                    if (!tok.empty()) vals[idx] = static_cast<int32_t>(strtol(tok.c_str(), nullptr, 0));
                    ++idx;
                    if (comma == v.size()) break;
                    pos = comma + 1;
                }
                meta.weaponLayeredBase = static_cast<int16_t>(vals[0]);
                meta.weaponLayeredParts = static_cast<int16_t>(vals[1]);
                meta.hasWeaponLayered = (meta.weaponLayeredBase >= 0 || meta.weaponLayeredParts >= 0);
            }
        } else if (k == "pendant") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                const uintptr_t wpWork = GetPlayerCurrentWeaponWork(save);
                if (wpWork) {
                    const int32_t pend = static_cast<int32_t>(Rd32(wpWork + kEquipOffPendant));
                    meta.pendantId = pend;
                    meta.hasPendant = (pend >= 0);
                }
            } else if (lv == "none" || lv == "off" || lv == "default") {
                meta.pendantId = -1;
                meta.hasPendant = false;
            } else {
                meta.pendantId = static_cast<int32_t>(strtol(v.c_str(), nullptr, 0));
                meta.hasPendant = (meta.pendantId >= 0);
            }
        } else if (k == "custom_upgrades") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                const uintptr_t wpWork = GetPlayerCurrentWeaponWork(save);
                if (wpWork && Rd32(wpWork + 0x20) == e.mWpType) {
                    bool any = false;
                    for (int c = 0; c < 12; ++c) {
                        const uint8_t b = Rd8(wpWork + kEquipOffCustomParts + static_cast<uintptr_t>(c));
                        meta.customParts[c] = b;
                        if (b != 0xFFu) any = true;
                    }
                    meta.hasCustomParts = any;
                }
            } else if (lv == "none" || lv == "off" || lv == "default") {
                memset(meta.customParts, 0xFF, sizeof(meta.customParts));
                meta.hasCustomParts = false;
            } else {
                memset(meta.customParts, 0xFF, sizeof(meta.customParts));
                bool any = false;
                size_t pos = 0, idx = 0;
                while (pos <= v.size() && idx < 12) {
                    size_t comma = v.find(',', pos);
                    if (comma == std::string::npos) comma = v.size();
                    const std::string tok = Trim(v.substr(pos, comma - pos));
                    if (!tok.empty()) {
                        const long n = strtol(tok.c_str(), nullptr, 0);
                        const uint8_t b = (n < 0 || n >= 255) ? 0xFFu : static_cast<uint8_t>(n);
                        meta.customParts[idx] = b;
                        if (b != 0xFFu) any = true;
                    }
                    ++idx;
                    if (comma == v.size()) break;
                    pos = comma + 1;
                }
                meta.hasCustomParts = any;
            }
        } else if (k == "safi_awakenings") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                const uintptr_t wpWork = GetPlayerCurrentWeaponWork(save);
                if (wpWork && Rd32(wpWork + 0x20) == e.mWpType) {
                    bool any = false;
                    for (int s = 0; s < 6; ++s) {
                        const uint16_t a = Rd16(wpWork + kEquipOffSafiAwaken + static_cast<uintptr_t>(s) * 2);
                        meta.safiAwaken[s] = a;
                        if (a != 0) any = true;
                    }
                    meta.hasSafiAwaken = any;
                }
            } else if (lv == "none" || lv == "off" || lv == "default") {
                memset(meta.safiAwaken, 0, sizeof(meta.safiAwaken));
                meta.hasSafiAwaken = false;
            } else {
                uint32_t vals[6] = {};
                ParseUintCsv(v, vals, 6);
                bool any = false;
                for (int s = 0; s < 6; ++s) {
                    meta.safiAwaken[s] = static_cast<uint16_t>(vals[s]);
                    if (meta.safiAwaken[s] != 0) any = true;
                }
                meta.hasSafiAwaken = any;
            }
        } else if (k == "layered") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                int32_t lay[6] = {-1, -1, -1, -1, -1, -1};
                PigmentData pig{};
                if (ReadSaveLayeredAndPigments(save, lay, pig)) {
                    for (int s = 0; s < 6; ++s) meta.layered[s] = lay[s];
                    meta.hasLayered = true;
                    if (!meta.hasPigments) {
                        meta.pigments = pig;
                        meta.hasPigments = true;
                    }
                }
            } else if (lv == "none" || lv == "off" || lv == "default") {
                for (int s = 0; s < 6; ++s) meta.layered[s] = -1;
                meta.hasLayered = false;
            } else {
                uint32_t raw[6] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
                size_t pos = 0, idx = 0;
                while (pos <= v.size() && idx < 6) {
                    size_t comma = v.find(',', pos);
                    if (comma == std::string::npos) comma = v.size();
                    const std::string tok = Trim(v.substr(pos, comma - pos));
                    if (!tok.empty()) raw[idx] = static_cast<uint32_t>(strtoll(tok.c_str(), nullptr, 0));
                    ++idx;
                    if (comma == v.size()) break;
                    pos = comma + 1;
                }
                for (int s = 0; s < 6; ++s) meta.layered[s] = static_cast<int32_t>(raw[s]);
                meta.hasLayered = true;
            }
        } else if (k == "armor_pigments") {
            uint32_t vals[8] = {};
            ParseUintCsv(v, vals, 8);
            meta.pigments.armorEnable  = vals[0];
            meta.pigments.armorRainbow = vals[1];
            for (int s = 0; s < 6; ++s) meta.pigments.armorRgba[s] = vals[2 + s];
            meta.hasPigments = true;
        } else if (k == "layered_pigments") {
            uint32_t vals[8] = {};
            ParseUintCsv(v, vals, 8);
            meta.pigments.layeredEnable  = vals[0];
            meta.pigments.layeredRainbow = vals[1];
            for (int s = 0; s < 6; ++s) meta.pigments.layeredRgba[s] = vals[2 + s];
            meta.hasPigments = true;
        } else if (k == "item_bar_loadout") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                meta.keepItemBar = true;
                meta.itemBarLoadoutStorageIdx = -1;
            } else if (lv == "none" || lv == "default" || lv == "arena" || lv == "0") {
                meta.keepItemBar = false;
                meta.itemBarLoadoutStorageIdx = -1;
            } else {
                const uint32_t disp = static_cast<uint32_t>(strtoul(v.c_str(), nullptr, 0));
                const int32_t sIdx = ResolveItemLoadoutStorageIdx(save, disp);
                if (sIdx >= 0) {
                    meta.keepItemBar = true;
                    meta.itemBarLoadoutStorageIdx = sIdx;
                }
            }
        } else if (k == "radial_loadout") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                meta.keepRadial = true;
                meta.radialLoadoutStorageIdx = -1;
            } else if (lv == "none" || lv == "default" || lv == "0") {
                meta.keepRadial = false;
                meta.radialLoadoutStorageIdx = -1;
            } else {
                const uint32_t disp = static_cast<uint32_t>(strtoul(v.c_str(), nullptr, 0));
                const int32_t sIdx = ResolveItemLoadoutStorageIdx(save, disp);
                if (sIdx >= 0) {
                    meta.keepRadial = true;
                    meta.radialLoadoutStorageIdx = sIdx;
                }
            }
        } else if (k == "keep_item_bar") {
            meta.keepItemBar = (atoi(v.c_str()) != 0);
        } else if (k == "keep_radial") {
            meta.keepRadial = (atoi(v.c_str()) != 0);
        } else if (k == "items") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                CopyPlayerCurrentPouch(save, e, true, false);
                meta.keepItemBar = true;
                meta.keepRadial = true;
            } else {
                ParseItemPairs(v, e.mItemIds, e.mItemCounts, 24);
            }
        } else if (k == "ammo") {
            const std::string lv = ToLower(v);
            if (lv == "player" || lv == "current") {
                CopyPlayerCurrentPouch(save, e, false, true);
                meta.keepItemBar = true;
                meta.keepRadial = true;
            } else {
                ParseItemPairs(v, e.mAmmoIds, e.mAmmoCounts, 16);
            }
        }
    }
    if (e.mWpType > 13) e.mWpType = 0;
}

bool ApplyCustomArenaEquips(uintptr_t questMgr, uint32_t questId) {
    if (g_customApplied) return true;
    const std::string path = ResolveCustomEquipPath();
    if (path.empty()) return false;

    std::vector<IniSection> secs;
    if (!ParseIniFile(path, secs)) {
        Log("arena: custom equip file not found/readable: %s", path.c_str());
        return false;
    }

    int qIdx = -1;
    uintptr_t rAcEquip = GetQuestRAcEquip(questMgr, questId, &qIdx);
    if (qIdx < 0) {
        Log("arena: quest %u not registered in mQuestDataList; cannot apply custom sets", questId);
        return false;
    }

    // Snapshot vanilla sets of the target quest before modifying rAcEquip->mEntries.
    std::vector<CAcEquip> vanillaSets;
    const uint32_t vanillaCount = GetRAcEquipCount(rAcEquip);
    for (uint32_t i = 0; i < vanillaCount; ++i) {
        if (const CAcEquip* e = GetRAcEquipAt(rAcEquip, i)) vanillaSets.push_back(*e);
    }

    uint32_t setCount = 0;
    if (const IniSection* hdr = FindSection(secs, "arena_equip")) {
        for (const auto& kv : hdr->kvs) {
            if (kv.key == "set_count") setCount = static_cast<uint32_t>(strtoul(kv.val.c_str(), nullptr, 0));
        }
    }
    if (setCount == 0) {
        // Infer count from contiguous [set_0], [set_1], ...
        while (setCount < kMaxCustomSets &&
               FindSection(secs, "set_" + std::to_string(setCount)) != nullptr) {
            ++setCount;
        }
    }
    if (setCount == 0) {
        Log("arena: custom equip file %s defines 0 sets; keeping vanilla", path.c_str());
        return false;
    }
    if (setCount > kMaxCustomSets) {
        Log("arena: clamping set_count %u -> %u", setCount, kMaxCustomSets);
        setCount = kMaxCustomSets;
    }

    const auto registerQuest = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(g_base + kFnRegisterQuest);
    const uintptr_t save = GetActiveSave();
    std::vector<CAcEquip> resolved;
    std::vector<CustomSetMeta> resolvedMeta;
    resolved.reserve(setCount);
    resolvedMeta.reserve(setCount);

    for (uint32_t i = 0; i < setCount; ++i) {
        const IniSection* sec = FindSection(secs, "set_" + std::to_string(i));
        CAcEquip cur = MakeEmptyAcEquip();
        CustomSetMeta meta{};
        if (sec) {
            uint32_t baseQuest = 0;
            int32_t baseSet = -1;
            bool basePlayerCurrent = false;
            uint32_t baseLoadout = 0;
            uint32_t baseItemLoadout = 0;
            for (const auto& kv : sec->kvs) {
                if (kv.key == "base_quest") baseQuest = static_cast<uint32_t>(strtoul(kv.val.c_str(), nullptr, 0));
                else if (kv.key == "base_set") baseSet = static_cast<int32_t>(strtol(kv.val.c_str(), nullptr, 0));
                else if (kv.key == "base_player") {
                    const std::string lv = ToLower(kv.val);
                    if (lv == "current" || lv == "1" || lv == "true" || lv == "yes") basePlayerCurrent = true;
                } else if (kv.key == "base_loadout") {
                    baseLoadout = static_cast<uint32_t>(strtoul(kv.val.c_str(), nullptr, 0));
                } else if (kv.key == "base_item_loadout") {
                    baseItemLoadout = static_cast<uint32_t>(strtoul(kv.val.c_str(), nullptr, 0));
                }
            }
            if (basePlayerCurrent) {
                if (ExtractPlayerCurrentEquip(save, cur, &meta)) {
                    Log("arena: set_%u injected player current gear (wp=%s id=%u wpLay=%d,%d pend=%d charm=%d layered=[%d,%d,%d,%d,%d,%d])",
                        i, WeaponTypeName(cur.mWpType), cur.mWpId,
                        static_cast<int>(meta.weaponLayeredBase), static_cast<int>(meta.weaponLayeredParts),
                        meta.pendantId, cur.mCharm,
                        meta.layered[0], meta.layered[1], meta.layered[2],
                        meta.layered[3], meta.layered[4], meta.layered[5]);
                } else {
                    Log("arena: set_%u base_player=current failed; using empty base", i);
                }
            } else if (baseLoadout > 0) {
                std::string ldName;
                if (ExtractPlayerLoadoutEquip(save, baseLoadout, cur, &ldName, &meta)) {
                    Log("arena: set_%u injected player Equipment Loadout #%u (%s, wp=%s id=%u wpLay=%d,%d pend=%d charm=%d layered=[%d,%d,%d,%d,%d,%d])",
                        i, baseLoadout, ldName.c_str(), WeaponTypeName(cur.mWpType), cur.mWpId,
                        static_cast<int>(meta.weaponLayeredBase), static_cast<int>(meta.weaponLayeredParts),
                        meta.pendantId, cur.mCharm,
                        meta.layered[0], meta.layered[1], meta.layered[2],
                        meta.layered[3], meta.layered[4], meta.layered[5]);
                } else {
                    Log("arena: set_%u base_loadout=%u empty/invalid; using empty base", i, baseLoadout);
                }
            } else if (baseSet >= 0) {
                if (baseQuest == 0 || baseQuest == questId) {
                    if (static_cast<size_t>(baseSet) < vanillaSets.size()) {
                        cur = vanillaSets[static_cast<size_t>(baseSet)];
                    }
                } else {
                    registerQuest(questMgr, baseQuest);
                    const uintptr_t srcAc = GetQuestRAcEquip(questMgr, baseQuest);
                    if (const CAcEquip* src = GetRAcEquipAt(srcAc, static_cast<uint32_t>(baseSet))) {
                        cur = *src;
                    } else {
                        Log("arena: set_%u base_quest=%u base_set=%d not found; using empty base",
                            i, baseQuest, baseSet);
                    }
                }
            }
            if (baseItemLoadout > 0) {
                int32_t storageIdx = -1;
                if (CopyPlayerItemLoadout(save, baseItemLoadout, cur, true, true, &storageIdx)) {
                    meta.keepItemBar = true;
                    meta.itemBarLoadoutStorageIdx = storageIdx;
                    meta.keepRadial = true;
                    meta.radialLoadoutStorageIdx = storageIdx;
                    Log("arena: set_%u bound Item Loadout #%u (storage=%d, item bar + radial menu enabled)",
                        i, baseItemLoadout, storageIdx);
                } else {
                    Log("arena: set_%u base_item_loadout=%u empty/invalid", i, baseItemLoadout);
                }
            }
            ApplyOverridesToEquip(cur, meta, *sec, save);
        } else if (i < vanillaSets.size()) {
            cur = vanillaSets[i];
        }
        cur.mId = i;
        resolved.push_back(cur);
        resolvedMeta.push_back(meta);
    }

    // If this quest had no rAcEquip resource (e.g. non-Arena quest with arena_equip_select=always),
    // allocate a fresh rAcEquip using the engine's own factory and attach it to mAcEquipList[qIdx].
    if (!rAcEquip) {
        const auto createRAc = reinterpret_cast<uintptr_t (*)()>(g_base + kFnCreateRAcEquip);
        const auto addRef = reinterpret_cast<void (*)(uintptr_t)>(g_base + kFnResourceAddRef);
        rAcEquip = createRAc();
        if (!rAcEquip) {
            Log("arena: failed to allocate fresh rAcEquip for quest %u", questId);
            return false;
        }
        // Enable mAutoDelete so MtArray::clear / ~rAcEquip frees our cAcEquip entries natively.
        *reinterpret_cast<uint8_t*>(rAcEquip + 0xC0) = 1;
        const uintptr_t slotAddr = questMgr + 0xAEA0 + 0x4018 + static_cast<uintptr_t>(qIdx) * 8;
        *reinterpret_cast<uintptr_t*>(slotAddr) = rAcEquip;
        addRef(rAcEquip);
        Log("arena: attached fresh rAcEquip=%p to non-arena quest %u", reinterpret_cast<void*>(rAcEquip), questId);
    }

    // Replace rAcEquip->mEntries using MHW's own MtArray & cAcEquip allocators.
    const uintptr_t mtArr = rAcEquip + 0xB0;
    const auto mtClear = reinterpret_cast<void (*)(uintptr_t, uint8_t)>(g_base + kFnMtArrayClear);
    const auto mtReserve = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(g_base + kFnMtArrayReserve);
    const auto allocEquip = reinterpret_cast<void* (*)(size_t, size_t)>(g_base + kFnAllocAcEquip);
    const auto ctorEquip = reinterpret_cast<void* (*)(void*)>(g_base + kFnAcEquipCtor);

    mtClear(mtArr, 1);
    const uint32_t curCap = Rd32(rAcEquip + 0xBC);
    if (curCap < setCount) {
        mtReserve(mtArr, setCount + 8);
    }
    auto** arrPtr = reinterpret_cast<CAcEquip**>(RdPtr(rAcEquip + 0xC8));
    if (!arrPtr) {
        Log("arena: MtArray::Reserve failed on rAcEquip=%p", reinterpret_cast<void*>(rAcEquip));
        return false;
    }

    uint32_t written = 0;
    for (uint32_t i = 0; i < setCount; ++i) {
        void* mem = allocEquip(sizeof(CAcEquip), 0x10);
        if (!mem) break;
        ctorEquip(mem);
        // Copy all payload fields (+0x08..+0x227) while keeping the authentic cAcEquip::vft at +0x00.
        memcpy(reinterpret_cast<uint8_t*>(mem) + 8,
               reinterpret_cast<const uint8_t*>(&resolved[i]) + 8,
               sizeof(CAcEquip) - 8);
        arrPtr[written++] = reinterpret_cast<CAcEquip*>(mem);
    }
    *reinterpret_cast<uint32_t*>(rAcEquip + 0xB8) = written;
    g_customSetMeta.assign(resolvedMeta.begin(), resolvedMeta.begin() + written);
    g_customApplied = true;
    Log("arena: applied %u custom sets from %s to quest %u (was %u vanilla)",
        written, path.c_str(), questId, vanillaCount);
    return written > 0;
}

void RefreshPreviewPlayersForPage(uintptr_t arenaObj, uintptr_t rAcEquip, uint32_t pageBase, uint32_t visibleCount) {
    if (!g_hasPreviewTransform) return;
    const uintptr_t playerMgr = RdPtr(g_base + kPPlayer);
    const uintptr_t userMgr = RdPtr(g_base + kPUserData);
    if (!playerMgr || !userMgr) return;
    const auto getSave = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnGetSelectedSave);
    const uintptr_t save = getSave(userMgr);
    if (!save) return;

    const auto getExisting = reinterpret_cast<uintptr_t (*)(uintptr_t, int64_t)>(g_base + kFnGetExistingPlayer);
    const auto unitKill = reinterpret_cast<void (*)(uintptr_t)>(g_base + kFnUnitKill);
    const auto freeSlot = reinterpret_cast<void (*)(uintptr_t, int64_t)>(g_base + kFnFreePreviewSlot);
    const auto allocSlot = reinterpret_cast<uint64_t (*)(uintptr_t, int64_t, uint64_t, int32_t)>(g_base + kFnAllocPreviewSlot);
    const auto spawnPreview = reinterpret_cast<void (*)(uintptr_t, int64_t, void*, void*)>(g_base + kFnSpawnPreviewPlayer);
    const auto applyAcEquip = reinterpret_cast<void (*)(uintptr_t, CAcEquip*, uint8_t)>(g_base + kFnApplyAcEquipToSave);
    const auto ciCtor = reinterpret_cast<void (*)(void*)>(g_base + kFnCreateInfoCtor);
    const auto fillCi = reinterpret_cast<void (*)(void*, uintptr_t)>(g_base + kFnFillCreateInfo);

    for (int64_t sid = 1; sid <= 5; ++sid) {
        const uintptr_t pl = getExisting(playerMgr, sid);
        if (pl) unitKill(pl);
        freeSlot(playerMgr, sid);
    }

    for (uint32_t slot = 0; slot < visibleCount && slot < 5; ++slot) {
        CAcEquip* eq = GetRAcEquipAt(rAcEquip, pageBase + slot);
        if (!eq) continue;
        // Temporarily populate save's arena slots (previewOnly=1 so main player isn't touched).
        applyAcEquip(save, eq, 1);
        alignas(16) uint8_t createInfo[0x280] = {};
        ciCtor(createInfo);
        fillCi(createInfo, save);
        // Clear layered armor overrides (offsets +0xC4..+0xDB) just like uGUIArenaCounter::onOpen.
        for (int a = 0; a < 6; ++a) {
            *reinterpret_cast<uint32_t*>(createInfo + 0xC4 + a * 4) = 0xFFFFFFFFu;
        }
        const int64_t sid = static_cast<int64_t>(slot) + 1;
        allocSlot(playerMgr, sid, 0x80, static_cast<int32_t>(slot) + 0x12C);
        spawnPreview(playerMgr, sid, createInfo, g_previewTransform);
    }
    (void)arenaObj;
}

void SyncArenaUiForCurrentPage(uintptr_t arenaObj, uint32_t questId, bool pageChanged) {
    const uintptr_t questMgr = RdPtr(g_base + kPQuest);
    const uintptr_t rAcEquip = GetQuestRAcEquip(questMgr, questId);
    const uint32_t total = GetRAcEquipCount(rAcEquip);
    if (total == 0) return;

    const uint32_t totalPages = (total + 4) / 5;
    if (g_arenaPage >= totalPages) g_arenaPage = 0;
    const uint32_t pageBase = g_arenaPage * 5;
    const uint32_t visibleCount = std::min<uint32_t>(5, total - pageBase);

    const uintptr_t grid = RdPtr(arenaObj + 0x29C0);
    if (!grid || !Readable(grid + 0x1E8, 8)) return;
    const uintptr_t btnArr = RdPtr(grid + 0x1E8);
    if (!btnArr || !Readable(btnArr, 5 * 8)) return;

    const auto setPlay = reinterpret_cast<void (*)(uintptr_t, uint8_t)>(g_base + kFnGuiSetPlay);
    const auto btnEnable = reinterpret_cast<void (*)(uintptr_t, uint8_t, uint8_t)>(g_base + kFnGuiBtnEnable);
    const auto rootGetObj = reinterpret_cast<uintptr_t (*)(uintptr_t, const char*)>(g_base + kFnGuiRootGetObj);
    const auto setWpIcon = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(g_base + kFnGuiSetWeaponIcon);
    const char* matIconUv = reinterpret_cast<const char*>(g_base + kStrMaterialIconUv);

    for (uint32_t slot = 0; slot < 5; ++slot) {
        const uintptr_t btn = RdPtr(btnArr + static_cast<uintptr_t>(slot) * 8);
        if (!btn) continue;
        if (slot < visibleCount) {
            btnEnable(btn, 1, 0);
            setPlay(btn, 1);
            if (const CAcEquip* eq = GetRAcEquipAt(rAcEquip, pageBase + slot)) {
                const uintptr_t b1b8 = RdPtr(btn + 0x1B8);
                const uintptr_t iconObj = b1b8 ? RdPtr(b1b8 + 0x28) : 0;
                const uintptr_t root = iconObj ? RdPtr(iconObj + 0xF0) : 0;
                const uintptr_t uv = root ? rootGetObj(root, matIconUv) : 0;
                if (uv) setWpIcon(uv, eq->mWpType);
            }
        } else {
            btnEnable(btn, 0, 0);
            setPlay(btn, 0);
        }
    }

    // Show a page indicator in the native header text when there are > 5 sets.
    if (totalPages > 1) {
        const uintptr_t titleObj = RdPtr(arenaObj + 0x2950);
        if (titleObj) {
            const auto getMsg = reinterpret_cast<const char* (*)(uint32_t, uint32_t)>(g_base + kFnGetGameMessage);
            const auto fmtText = reinterpret_cast<void (*)(uintptr_t, const char*)>(g_base + kFnGuiFormatText);
            const char* baseTitle = getMsg(0, 0x23);
            char buf[160];
            snprintf(buf, sizeof(buf), "%s  [%u/%u] (<-/-> | LT/RT)",
                     baseTitle ? baseTitle : "Equipment", g_arenaPage + 1, totalPages);
            fmtText(titleObj, buf);
        }
    }

    uint32_t curSlot = Rd32(arenaObj + 0x2A20);
    const bool needClamp = (curSlot >= visibleCount);
    if (needClamp) curSlot = visibleCount - 1;

    if (pageChanged || needClamp) {
        if (pageChanged) {
            RefreshPreviewPlayersForPage(arenaObj, rAcEquip, pageBase, visibleCount);
        }
        *reinterpret_cast<uint32_t*>(grid + 0x230) = curSlot;
        const auto gridSelect = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(g_base + kFnGuiGridSelect);
        gridSelect(grid, curSlot);
        const auto selectSlot = reinterpret_cast<void (*)(uintptr_t, uint64_t, uint32_t)>(g_base + kFnArenaSelectSlot);
        selectSlot(arenaObj, 0, curSlot);
    }

    g_syncedArenaObj = arenaObj;
    g_syncedArenaPage = g_arenaPage;
    g_syncedArenaTotal = total;
}

bool IsGameWindowForeground() {
    const uintptr_t winMgr = RdPtr(g_base + kPWindow);
    if (!winMgr || !Readable(winMgr + 0x148, 8)) return true;
    const HWND gameHwnd = reinterpret_cast<HWND>(RdPtr(winMgr + 0x148));
    if (!gameHwnd) return true;
    return GetForegroundWindow() == gameHwnd;
}

void PollPageSwitchInput(uintptr_t arenaObj, uint32_t questId) {
    if (Rd8(arenaObj + 0x28F8) != 0) return; // Already confirmed
    // Require uGUIArenaCounter itself to hold top-level GUI input focus (matches FUN_141fb5c50)
    // so Left/Right in Yes/No dialogs or modal popups never flip pages behind the dialog.
    const bool hasFocus = (Rd8(arenaObj + 0x22C1) != 0 || Rd8(arenaObj + 0x22C2) != 0) &&
                          ((Rd32(arenaObj + 0x229C) & (1u << 10)) == 0);
    const uintptr_t grid = RdPtr(arenaObj + 0x29C0);
    if (!hasFocus || !grid || Rd8(grid + 0x173) != 0) {
        g_prevPagePrevHeld = false;
        g_prevPageNextHeld = false;
        return; // Modal popup active or grid disabled (sub-list focus)
    }

    const uintptr_t questMgr = RdPtr(g_base + kPQuest);
    const uintptr_t rAcEquip = GetQuestRAcEquip(questMgr, questId);
    const uint32_t total = GetRAcEquipCount(rAcEquip);
    if (total <= 5) return;

    bool prevHeld = false;
    bool nextHeld = false;

    if (IsGameWindowForeground()) {
        // Left / Right arrow keys (no conflict with 1-col vertical equip list, rng_tas, or mhw_hfi).
        prevHeld = (GetAsyncKeyState(VK_LEFT) & 0x8000) != 0;
        nextHeld = (GetAsyncKeyState(VK_RIGHT) & 0x8000) != 0;
    }

    // Native MHW sPad Pad 0 bits at sPad + 0x198 (verified in FUN_1422a0880):
    //   0x0400 = LT, 0x0800 = RT, 0x8000 = D-Pad Left, 0x2000 = D-Pad Right.
    const uintptr_t pad = RdPtr(g_base + kPPad);
    if (pad && Readable(pad + 0x198, 4)) {
        const uint32_t btns = Rd32(pad + 0x198);
        if ((btns & (0x0400u | 0x8000u)) != 0) prevHeld = true;
        if ((btns & (0x0800u | 0x2000u)) != 0) nextHeld = true;
    }

    const bool prevEdge = prevHeld && !g_prevPagePrevHeld;
    const bool nextEdge = nextHeld && !g_prevPageNextHeld;
    g_prevPagePrevHeld = prevHeld;
    g_prevPageNextHeld = nextHeld;

    if (!prevEdge && !nextEdge) return;

    const uint32_t totalPages = (total + 4) / 5;
    if (prevEdge) {
        g_arenaPage = (g_arenaPage == 0) ? (totalPages - 1) : (g_arenaPage - 1);
    } else if (nextEdge) {
        g_arenaPage = (g_arenaPage + 1) % totalPages;
    }
    Log("arena: switched equipment page -> %u/%u (base=%u total=%u)",
        g_arenaPage + 1, totalPages, g_arenaPage * 5, total);
    SyncArenaUiForCurrentPage(arenaObj, questId, true);
}

// Hook A: Redirect initial title->area transition into Gathering Hub (0x12E or existing 0x132).
void OnAreaTransition(hook::Ctx* c) {
    if (!g_forceNextAreaToHub) return;
    g_forceNextAreaToHub = false;
    const uint32_t origStage = static_cast<uint32_t>(c->rdx);
    if (origStage != kStageAsteraGatheringHub && origStage != kStageSelianaGatheringHub) {
        c->rdx = kStageAsteraGatheringHub;
        Log("arena-boot: redirected initial area 0x%X -> Astera Gathering Hub (0x%X)",
            origStage, kStageAsteraGatheringHub);
    } else {
        Log("arena-boot: keeping saved Gathering Hub 0x%X", origStage);
    }
    g_bootStage = BootStage::WaitHubReady;
}

// Hook B: Drive Gathering Hub readiness -> accept quest -> open uGUIArenaCounter -> depart.
void OnAreaUpdate(hook::Ctx*) {
    if (g_bootStage == BootStage::Idle || g_bootStage == BootStage::Done) return;

    const uintptr_t areaMgr = RdPtr(g_base + kPMhArea);
    const uintptr_t questMgr = RdPtr(g_base + kPQuest);
    const uintptr_t guiMgr = RdPtr(g_base + kPMhGUI);
    const uintptr_t playerMgr = RdPtr(g_base + kPPlayer);
    const uintptr_t demoMgr = RdPtr(g_base + kPEventDemo);
    const uintptr_t fadeMgr = RdPtr(g_base + kPFade);
    const uintptr_t netMgr = RdPtr(g_base + kPMhNet);

    if (g_bootStage == BootStage::TriggerDepart) {
        if (guiMgr) {
            const auto findArena = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnFindArenaCounter);
            const uintptr_t arenaUi = findArena(guiMgr);
            const uint64_t sinceClose = GetTickCount64() - g_arenaCloseTick;
            if (arenaUi && sinceClose < 1500) {
                const bool stillActive = (Rd32(arenaUi + 0x2298) & 0x80000011u) != 0;
                const bool camAlive = RdPtr(arenaUi + 0x3378) != 0;
                if (stillActive || camAlive) {
                    return;
                }
            }
        }
        if (questMgr && Readable(questMgr + 0x29DB8, 1)) {
            *reinterpret_cast<uint8_t*>(questMgr + 0x29DB8) = 1;
            Log("arena-boot: uGUIArenaCounter confirmed & closed; triggered native quest departure (quest_id=%u)",
                g_questId);
            g_bootStage = BootStage::Done;
        }
        return;
    }

    if (g_bootStage == BootStage::ClosingArenaUi) {
        if (GetTickCount64() - g_arenaCloseReqTick >= 1500) {
            Log("arena-boot: ClosingArenaUi timeout (1500ms); proceeding to TriggerDepart");
            g_arenaCloseTick = GetTickCount64();
            g_bootStage = BootStage::TriggerDepart;
        }
        return;
    }

    if (g_bootStage == BootStage::InArenaEquipSelect) {
        // In vanilla MHW, uGUIArenaCounter::finishEquipSelect (0x141035360) notifies
        // uGUIQuestPrepare (state 7 -> 8) rather than closing uGUIArenaCounter itself.
        // Since we opened uGUIArenaCounter directly without uGUIQuestPrepare, we close
        // uGUIArenaCounter natively via uGUIBase::requestClose(ui, 1) once confirm completes.
        const auto findArena = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnFindArenaCounter);
        const uintptr_t arenaUi = g_arenaFinishObj ? g_arenaFinishObj : (guiMgr ? findArena(guiMgr) : 0);
        bool shouldClose = g_arenaFinishSeen;
        if (!shouldClose && arenaUi && Rd8(arenaUi + 0x28F8) != 0) {
            if (!g_arenaConfirmSeen) {
                g_arenaConfirmSeen = true;
                g_arenaConfirmTick = GetTickCount64();
            }
            const uint64_t waitMs = GetTickCount64() - g_arenaConfirmTick;
            if (waitMs >= 1000) {
                int32_t members = 1;
                int32_t selfIdx = -1;
                if (netMgr) {
                    const auto isOnline = reinterpret_cast<uint8_t (*)(uintptr_t, int32_t)>(g_base + kFnIsOnlineSession);
                    if (isOnline(netMgr, 0) != 0) {
                        const auto getMembers = reinterpret_cast<int32_t (*)(uintptr_t, uint32_t, int32_t)>(
                            g_base + kFnNetSessionMemberCnt);
                        const auto getSelf = reinterpret_cast<int32_t (*)(uintptr_t, uint32_t)>(
                            g_base + kFnNetSelfIndex);
                        members = getMembers(netMgr, 0, -1);
                        selfIdx = getSelf(netMgr, 0);
                    }
                }
                if (members <= 1) {
                    Log("arena-boot: solo confirm fallback after %llums (self=%d members=%d slots=%02X/%02X/%02X/%02X); closing uGUIArenaCounter",
                        static_cast<unsigned long long>(waitMs), selfIdx, members,
                        questMgr ? Rd8(questMgr + 0x29EA4) : 0xFF,
                        questMgr ? Rd8(questMgr + 0x29EA5) : 0xFF,
                        questMgr ? Rd8(questMgr + 0x29EA6) : 0xFF,
                        questMgr ? Rd8(questMgr + 0x29EA7) : 0xFF);
                    shouldClose = true;
                }
            }
        }
        if (shouldClose && arenaUi) {
            if (guiMgr) {
                const auto closeMsg = reinterpret_cast<void (*)(uintptr_t, uint8_t)>(g_base + kFnGuiCloseMsgWindow);
                closeMsg(guiMgr, 0);
            }
            const auto reqClose = reinterpret_cast<void (*)(uintptr_t, uint8_t)>(g_base + kFnGuiRequestClose);
            reqClose(arenaUi, 1);
            g_arenaCloseReqTick = GetTickCount64();
            g_bootStage = BootStage::ClosingArenaUi;
            Log("arena-boot: requested native uGUIArenaCounter close (ui=%p finishSeen=%d)",
                reinterpret_cast<void*>(arenaUi), g_arenaFinishSeen ? 1 : 0);
        }
        return;
    }

    if (!areaMgr || !questMgr || !guiMgr || !playerMgr || !demoMgr || !fadeMgr) return;

    if (g_bootStage == BootStage::WaitHubReady) {
        const uint32_t curArea = Rd32(areaMgr + 0xD328); // mAreaID
        const uint8_t isVillage = Rd8(areaMgr + 0xD2EA); // 1 = village/hub, 0 = quest field
        const uint8_t inDemo = Rd8(demoMgr + 0x4D3);
        const uint8_t fadeBlack = Rd8(fadeMgr + 0x50);
        const uint8_t guiBusy0 = Rd8(guiMgr + 0x146C0);
        const uint8_t guiBusy4 = Rd8(guiMgr + 0x146C4);
        const uint8_t guiLoading = Rd8(guiMgr + 0x146DB);
        const auto getMainPlayer = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnGetMainPlayer);
        const uintptr_t mainPl = getMainPlayer(playerMgr);
        const auto findArena = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnFindArenaCounter);
        const uintptr_t arenaUi = findArena(guiMgr);
        const uintptr_t prepUi = FindGuiUnitByDtiCrc(guiMgr, Rd32(g_base + kDtiCrcPrepare));

        const bool hubOk = (curArea == kStageAsteraGatheringHub || curArea == kStageSelianaGatheringHub);
        const bool arenaUnitOk = arenaUi && ((Rd8(arenaUi + 0xC) & 0xE) != 0);
        const bool prepOk = prepUi != 0;
        const bool uiIdle = (fadeBlack == 0 && guiBusy0 == 0 && guiBusy4 == 0 && guiLoading == 0);

        if (!hubOk || isVillage == 0 || inDemo != 0 || !uiIdle || !mainPl || !arenaUnitOk || !prepOk) {
            const uint64_t now = GetTickCount64();
            if (g_hubReadyLoggedTick == 0 || now - g_hubReadyLoggedTick >= 3000) {
                g_hubReadyLoggedTick = now;
                Log("arena-boot: waiting for hub ready (area=0x%X isVil=%u demo=%u fadeBlk=%u gui=%u/%u/%u pl=%p arena=%p prep=%p)",
                    curArea, isVillage, inDemo, fadeBlack, guiBusy0, guiBusy4, guiLoading,
                    reinterpret_cast<void*>(mainPl), reinterpret_cast<void*>(arenaUi),
                    reinterpret_cast<void*>(prepUi));
            }
            return;
        }

        const auto registerQuest = reinterpret_cast<void (*)(uintptr_t, uint32_t)>(g_base + kFnRegisterQuest);
        registerQuest(questMgr, g_questId);

        if (const uintptr_t save = GetActiveSave()) {
            CapturePreArenaSnapshot(save, "hub-ready");
        }

        uintptr_t rAcEquip = GetQuestRAcEquip(questMgr, g_questId);
        if (g_cfg.dump_sets) {
            if (rAcEquip) {
                DumpVanillaSetsToFile(g_questId, rAcEquip);
            }
            DumpPlayerEquipToFile();
        }
        if (!g_cfg.equip_file.empty()) {
            ApplyCustomArenaEquips(questMgr, g_questId);
            rAcEquip = GetQuestRAcEquip(questMgr, g_questId);
        }

        const uint32_t setCount = GetRAcEquipCount(rAcEquip);
        if (setCount == 0) {
            Log("arena-boot: quest %u has 0 arena equip sets; departing directly without equip UI", g_questId);
            const auto acceptPublish = reinterpret_cast<void (*)(uintptr_t, uint32_t, uint8_t*)>(
                g_base + kFnAcceptPublishQuest);
            acceptPublish(questMgr, g_questId, nullptr);
            *reinterpret_cast<uint8_t*>(questMgr + 0x29DB8) = 1;
            g_bootStage = BootStage::Done;
            return;
        }

        // Reset per-member arena equip selection slots (0xFF = unselected) before opening UI.
        if (Readable(questMgr + 0x29EA4, 8)) {
            memset(reinterpret_cast<void*>(questMgr + 0x29EA4), 0xFF, 8);
        }

        const auto acceptPublish = reinterpret_cast<void (*)(uintptr_t, uint32_t, uint8_t*)>(
            g_base + kFnAcceptPublishQuest);
        acceptPublish(questMgr, g_questId, nullptr);
        g_questSessionWaitStart = GetTickCount64();
        g_bootStage = BootStage::WaitQuestSession;
        Log("arena-boot: hub ready (area=0x%X); quest %u accepted (%u equip sets); waiting for quest session",
            curArea, g_questId, setCount);
        return;
    }

    if (g_bootStage == BootStage::WaitQuestSession) {
        const auto isOnline = reinterpret_cast<uint8_t (*)(uintptr_t, int32_t)>(g_base + kFnIsOnlineSession);
        const auto hasError = reinterpret_cast<uint8_t (*)(uintptr_t, uint32_t)>(g_base + kFnNetHasError);
        const bool hubOnline = netMgr && (isOnline(netMgr, 1) != 0);
        const bool questOnline = netMgr && (isOnline(netMgr, 0) != 0);
        const bool questErr = netMgr && (hasError(netMgr, 0) != 0);
        const uint64_t elapsed = GetTickCount64() - g_questSessionWaitStart;

        if (hubOnline && !questOnline && !questErr && elapsed < 5000) {
            return;
        }

        const uintptr_t prepUi = FindGuiUnitByDtiCrc(guiMgr, Rd32(g_base + kDtiCrcPrepare));
        if (!prepUi) return;

        g_arenaPage = 0;
        g_activeUiQuestId = g_questId;
        g_syncedArenaObj = 0;
        g_syncedArenaPage = 0xFFFFFFFFu;
        g_arenaConfirmSeen = false;
        g_arenaConfirmTick = 0;
        g_arenaFinishSeen = false;
        g_arenaFinishObj = 0;
        *reinterpret_cast<uint32_t*>(prepUi + 0x2B94) = g_questId;

        uintptr_t prepArg = prepUi;
        uintptr_t zeroArg = 0;
        const auto openArena = reinterpret_cast<void (*)(uintptr_t, uintptr_t*, uintptr_t*, uintptr_t)>(
            g_base + kFnArenaOpenFromPrepare);
        openArena(guiMgr, &prepArg, &zeroArg, 0);
        g_bootStage = BootStage::InArenaEquipSelect;
        Log("arena-boot: opened native uGUIArenaCounter (quest_id=%u hubOnline=%d questOnline=%d waited=%llums)",
            g_questId, hubOnline ? 1 : 0, questOnline ? 1 : 0, static_cast<unsigned long long>(elapsed));
    }
}

// Hook H: Record confirmed set, refresh/back up player item bar BEFORE FUN_1413510b0 wipes it,
// and start solo-fallback timer during auto-boot.
void OnArenaConfirm(hook::Ctx* c) {
    const uintptr_t arenaObj = static_cast<uintptr_t>(c->rcx);
    if (!arenaObj || !Readable(arenaObj + 0x2A24, 4)) return;
    const uint32_t mode = Rd32(arenaObj + 0x28F0);
    const uint8_t alreadyConfirmed = Rd8(arenaObj + 0x28F8);
    if (mode != 1 || alreadyConfirmed != 0) return;

    const uint32_t slot = Rd32(arenaObj + 0x2A20);
    const uint32_t globalSet = g_arenaPage * 5 + slot;
    g_pendingConfirmSet = static_cast<int32_t>(globalSet);

    if (const uintptr_t save = GetActiveSave()) {
        if (Rd8(save + kSaveOffHasBarBackup) == 0) {
            CapturePreArenaSnapshot(save, "pre-confirm");
            BackupItemBarForArenaExit(save);
        }
    }

    if (g_bootStage == BootStage::InArenaEquipSelect) {
        g_arenaConfirmSeen = true;
        g_arenaConfirmTick = GetTickCount64();
        Log("arena-boot: uGUIArenaCounter::onConfirm (quest=%u page=%u slot=%u globalSet=%u)",
            Rd32(arenaObj + 0x28F4), g_arenaPage, slot, globalSet);
    }
}

// Hook J: Runs at tail of FUN_1413510b0 (AFTER Arena equip/pouch setup & FUN_141350d30 wipe, BEFORE LeaveCriticalSection).
// Restores custom set's layered armor + pigments, item/ammo bar order, and quest radial menu.
void OnArenaApplyDone(hook::Ctx* c) {
    if (g_pendingConfirmSet < 0) return;
    const uint32_t setIdx = static_cast<uint32_t>(g_pendingConfirmSet);
    g_pendingConfirmSet = -1;

    const uintptr_t save = static_cast<uintptr_t>(c->r13);
    if (!save || setIdx >= g_customSetMeta.size()) return;

    const CustomSetMeta& meta = g_customSetMeta[setIdx];
    g_arenaOverridesActive = true;

    if (meta.HasWeaponExtras()) {
        WriteWeaponExtrasToWork(save + kSaveOffArenaWeapon, meta);
    }
    if (meta.hasLayered) {
        // Note: FUN_1413510b0 already backed up the player's original 0xE7434 -> 0x38550,
        // so leaving the Arena via FUN_14134fee0 will still cleanly restore the original layered armor.
        WriteSaveLayeredIds(save, meta.layered);
    }
    if (meta.hasPigments) {
        g_restorePigmentsOnExit = true;
        WriteSavePigments(save, meta.pigments);
    }
    if (meta.hasLayered || meta.hasPigments || meta.HasWeaponExtras()) {
        const uintptr_t playerMgr = RdPtr(g_base + kPPlayer);
        const auto getMainPlayer = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnGetMainPlayer);
        const uintptr_t mainPl = playerMgr ? getMainPlayer(playerMgr) : 0;
        if (mainPl && Readable(mainPl + kPlayerOffCreateInfo + kCreateInfoOffLayered, 24)) {
            if (meta.hasLayered) {
                for (uint32_t s = 0; s < 6; ++s) {
                    *reinterpret_cast<uint32_t*>(mainPl + kPlayerOffCreateInfo + kCreateInfoOffLayered +
                                                 static_cast<uintptr_t>(s) * 4) =
                        ResolveLayeredModelId(meta.layered[s], s);
                }
            }
            const auto fillExtras = reinterpret_cast<void (*)(void*, uintptr_t)>(g_base + kFnFillCreateInfoExtras);
            fillExtras(reinterpret_cast<void*>(mainPl + kPlayerOffCreateInfo), save);
            const auto reloadVis = reinterpret_cast<void (*)(uintptr_t, uint32_t, uint8_t)>(g_base + kFnReloadPlayerVisuals);
            reloadVis(mainPl, 1, 0);
        }
    }

    RestoreCustomItemBarOrder(save, meta);
    RestoreCustomRadialMenu(save, meta);

    uint32_t b0 = Rd32(save + kSaveOffItemBarOrder + 0);
    uint32_t b1 = Rd32(save + kSaveOffItemBarOrder + 4);
    uint32_t b2 = Rd32(save + kSaveOffItemBarOrder + 8);
    uint32_t b3 = Rd32(save + kSaveOffItemBarOrder + 12);
    uint32_t b4 = Rd32(save + kSaveOffItemBarOrder + 16);
    uint32_t b5 = Rd32(save + kSaveOffItemBarOrder + 20);
    Log("arena: post-confirm set_%u applied (wpLay=%d,%d pend=%d layered=%d[%d,%d,%d,%d,%d,%d] pig=%d bar=%d(ld=%d)[%u,%u,%u,%u,%u,%u] radial=%d(ld=%d))",
        setIdx,
        static_cast<int>(meta.weaponLayeredBase), static_cast<int>(meta.weaponLayeredParts), meta.pendantId,
        meta.hasLayered ? 1 : 0,
        meta.layered[0], meta.layered[1], meta.layered[2],
        meta.layered[3], meta.layered[4], meta.layered[5],
        meta.hasPigments ? 1 : 0,
        meta.keepItemBar ? 1 : 0, meta.itemBarLoadoutStorageIdx,
        b0, b1, b2, b3, b4, b5,
        meta.keepRadial ? 1 : 0, meta.radialLoadoutStorageIdx);
}

// Hook K: Runs at tail of FUN_14134fee0 (AFTER native Arena exit restore of layered/pouches/itembar).
// Restores pre-Arena pigments and Quest Radial Menu if they were overridden by a custom set.
void OnArenaRestoreDone(hook::Ctx* c) {
    if (!g_arenaOverridesActive) return;
    const uintptr_t save = static_cast<uintptr_t>(c->r13);
    if (!save || Rd8(save + kSaveOffIsArenaEquip) != 0) return;

    if (g_preArenaSnap.valid) {
        if (g_restorePigmentsOnExit) {
            WriteSavePigments(save, g_preArenaSnap.pigments);
            const uintptr_t playerMgr = RdPtr(g_base + kPPlayer);
            const auto getMainPlayer = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnGetMainPlayer);
            const uintptr_t mainPl = playerMgr ? getMainPlayer(playerMgr) : 0;
            if (mainPl && Readable(mainPl + kPlayerOffCreateInfo, 0x230)) {
                const auto fillExtras = reinterpret_cast<void (*)(void*, uintptr_t)>(g_base + kFnFillCreateInfoExtras);
                fillExtras(reinterpret_cast<void*>(mainPl + kPlayerOffCreateInfo), save);
                const auto reloadVis = reinterpret_cast<void (*)(uintptr_t, uint32_t, uint8_t)>(g_base + kFnReloadPlayerVisuals);
                reloadVis(mainPl, 1, 1);
            }
        }
        if (g_restoreRadialOnExit) {
            WriteQuestRadialToSave(save, g_preArenaSnap.radialNames, g_preArenaSnap.radialSlots,
                                   g_preArenaSnap.radialWheelPad, g_preArenaSnap.radialWheelPc);
        }
    }
    Log("arena: Arena exit restore completed (pigments=%d radial=%d)",
        g_restorePigmentsOnExit ? 1 : 0, g_restoreRadialOnExit ? 1 : 0);
    g_arenaOverridesActive = false;
    g_restorePigmentsOnExit = false;
    g_restoreRadialOnExit = false;
}

// Hook M: Runs inside FUN_141367150 at 0x13676CA (AFTER mEquipment[0x9C4] Arena scratch weapon is built,
// BEFORE save->0x2691A0=1 and BEFORE FUN_142041700 visual reload & FUN_1410357b0 UI details update).
// Populates weapon layered armor, pendant, custom upgrade parts, and Safi awakenings onto save + 0x9DCC8.
void OnArenaAcEquipApplied(hook::Ctx* c) {
    if (!g_customApplied || g_customSetMeta.empty()) return;
    const uintptr_t save = static_cast<uintptr_t>(c->r14);
    const auto* equip = reinterpret_cast<const CAcEquip*>(static_cast<uintptr_t>(c->rsi));
    if (!save || !equip || !Readable(reinterpret_cast<uintptr_t>(equip), sizeof(CAcEquip))) return;

    const uint32_t setIdx = equip->mId;
    if (setIdx >= g_customSetMeta.size()) return;
    const uintptr_t questMgr = RdPtr(g_base + kPQuest);
    const uintptr_t rAcEquip = GetQuestRAcEquip(questMgr, g_questId);
    if (GetRAcEquipAt(rAcEquip, setIdx) != equip) return;

    const CustomSetMeta& meta = g_customSetMeta[setIdx];
    const uintptr_t wpWork = save + kSaveOffArenaWeapon;
    if (meta.HasWeaponExtras()) {
        WriteWeaponExtrasToWork(wpWork, meta);
    }

    const uint8_t previewOnly = static_cast<uint8_t>(c->r12 & 0xFFu);
    const uintptr_t mainPl = static_cast<uintptr_t>(c->rbp);
    if (previewOnly == 0 && mainPl) {
        SyncCreateInfoWeaponExtrasFromWork(mainPl + kPlayerOffCreateInfo, wpWork);
    }
}

// Hook L: Runs at tail of FUN_141036dd0 (AFTER hover preview updates mainPlayer with cleared layered).
// Re-applies the hovered custom set's layered armor & pigments to mainPlayer without mutating save.
void OnArenaHoverDone(hook::Ctx* c) {
    const uintptr_t arenaObj = static_cast<uintptr_t>(c->rdi);
    if (!arenaObj || !Readable(arenaObj + 0x2A24, 4)) return;
    if (Rd32(arenaObj + 0x28F0) != 1) return;
    if (Rd32(arenaObj + 0x28F4) != g_questId) return;

    const uint32_t globalIdx = g_arenaPage * 5 + Rd32(arenaObj + 0x2A20);
    if (globalIdx >= g_customSetMeta.size()) return;
    const CustomSetMeta& meta = g_customSetMeta[globalIdx];
    if (!meta.hasLayered && !meta.hasPigments && !meta.HasWeaponExtras()) return;

    const uintptr_t save = GetActiveSave();
    const uintptr_t playerMgr = RdPtr(g_base + kPPlayer);
    const auto getMainPlayer = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnGetMainPlayer);
    const uintptr_t mainPl = playerMgr ? getMainPlayer(playerMgr) : 0;
    if (!save || !mainPl) return;

    SyncCreateInfoLayeredAndPigments(mainPl + kPlayerOffCreateInfo, save, meta);
    const auto reloadVis = reinterpret_cast<void (*)(uintptr_t, uint32_t, uint8_t)>(g_base + kFnReloadPlayerVisuals);
    reloadVis(mainPl, 1, 0);
}

// Hook I: Detect uGUIArenaCounter::finishEquipSelect (both offline and online-ready paths).
void OnArenaFinish(hook::Ctx* c) {
    const uintptr_t arenaObj = static_cast<uintptr_t>(c->rcx);
    if (!arenaObj) return;
    if (g_bootStage == BootStage::InArenaEquipSelect) {
        g_arenaFinishSeen = true;
        g_arenaFinishObj = arenaObj;
        Log("arena-boot: uGUIArenaCounter::finishEquipSelect (confirmed=%u page=%u slot=%u globalSet=%u)",
            Rd8(arenaObj + 0x28F8), g_arenaPage, Rd32(arenaObj + 0x2A20),
            g_arenaPage * 5 + Rd32(arenaObj + 0x2A20));
    }
}

// Hook C: Detect uGUIArenaCounter closing after confirmation and schedule native quest departure.
void OnArenaClose(hook::Ctx* c) {
    const uintptr_t arenaObj = static_cast<uintptr_t>(c->rcx);
    if (!arenaObj) return;
    const uint32_t mode = Rd32(arenaObj + 0x28F0);
    const uint8_t confirmed = Rd8(arenaObj + 0x28F8);
    if ((g_bootStage == BootStage::InArenaEquipSelect || g_bootStage == BootStage::ClosingArenaUi) && mode == 1) {
        g_arenaCloseTick = GetTickCount64();
        g_bootStage = BootStage::TriggerDepart;
        Log("arena-boot: equipment confirmed & closed (confirmed=%u page=%u slot=%u globalSet=%u); awaiting cleanup",
            confirmed, g_arenaPage, Rd32(arenaObj + 0x2A20), g_arenaPage * 5 + Rd32(arenaObj + 0x2A20));
    }
    g_arenaPage = 0;
    g_syncedArenaObj = 0;
    g_syncedArenaPage = 0xFFFFFFFFu;
}

// Hook D: Translate 0..4 UI slot index -> (g_arenaPage * 5 + slot) for all uGUIArenaCounter lookups.
void OnArenaGetEquip(hook::Ctx* c) {
    if (g_arenaPage == 0) return;
    const uint32_t qid = static_cast<uint32_t>(c->rdx);
    const uint32_t idx = static_cast<uint32_t>(c->r8);
    if (qid == g_activeUiQuestId && idx < 5) {
        c->r8 = static_cast<uint64_t>(g_arenaPage * 5 + idx);
    }
}

// Hook E: Enforce button visibility (<5 sets) and handle pagination (>5 sets) while uGUIArenaCounter is open.
void OnArenaUpdate(hook::Ctx* c) {
    const uintptr_t arenaObj = static_cast<uintptr_t>(c->rcx);
    if (!arenaObj || !Readable(arenaObj + 0x28F8, 4)) return;
    const uint32_t qid = Rd32(arenaObj + 0x28F4);
    if (qid == 0) return;
    g_activeUiQuestId = qid;

    const uintptr_t questMgr = RdPtr(g_base + kPQuest);
    const uintptr_t rAcEquip = GetQuestRAcEquip(questMgr, qid);
    const uint32_t total = GetRAcEquipCount(rAcEquip);
    if (total == 0) return;

    if (g_syncedArenaObj != arenaObj || g_syncedArenaPage != g_arenaPage || g_syncedArenaTotal != total) {
        SyncArenaUiForCurrentPage(arenaObj, qid, false);
    } else {
        const uint32_t pageBase = g_arenaPage * 5;
        const uint32_t visibleCount = (total > pageBase) ? std::min<uint32_t>(5, total - pageBase) : 1;
        if (visibleCount < 5 && Rd32(arenaObj + 0x2A20) >= visibleCount) {
            SyncArenaUiForCurrentPage(arenaObj, qid, false);
        }
    }
    if (total > 5) {
        PollPageSwitchInput(arenaObj, qid);
    }
}

// Hook F: Translate online cPacketQuestArenaEquip index to true global preset index (0..N-1).
void OnSendArenaEquip(hook::Ctx* c) {
    if (g_arenaPage == 0) return;
    const uint32_t slot = static_cast<uint32_t>(c->rdx & 0xFFu);
    if (slot < 5) {
        const uint32_t actual = g_arenaPage * 5 + slot;
        if (actual < 0xFFu) {
            c->rdx = static_cast<uint64_t>(actual);
        }
    }
}

// Hook G: Capture uGUIArenaCounter's exact 40-byte preview player spawn transform
// and apply custom set's layered armor + pigments to each 3D preview hunter.
void OnSpawnPreviewPlayer(hook::Ctx* c) {
    const int64_t slotId = static_cast<int64_t>(c->rdx);
    if (slotId < 1 || slotId > 5) return;

    const uintptr_t guiMgr = RdPtr(g_base + kPMhGUI);
    const auto findArena = reinterpret_cast<uintptr_t (*)(uintptr_t)>(g_base + kFnFindArenaCounter);
    const uintptr_t arenaUi = guiMgr ? findArena(guiMgr) : 0;
    const bool arenaOpen = arenaUi && ((Rd32(arenaUi + 0x2298) & 0x80000011u) != 0);
    if (!arenaOpen && g_bootStage != BootStage::InArenaEquipSelect) return;

    const uintptr_t xform = static_cast<uintptr_t>(c->r9);
    if (xform && Readable(xform, sizeof(g_previewTransform))) {
        memcpy(g_previewTransform, reinterpret_cast<const void*>(xform), sizeof(g_previewTransform));
        g_hasPreviewTransform = true;
    }

    const uintptr_t createInfo = static_cast<uintptr_t>(c->r8);
    const uint32_t uiQid = (arenaUi && Readable(arenaUi + 0x28F4, 4)) ? Rd32(arenaUi + 0x28F4) : g_activeUiQuestId;
    if (createInfo && uiQid == g_questId && !g_customSetMeta.empty()) {
        const uint32_t globalIdx = g_arenaPage * 5 + static_cast<uint32_t>(slotId - 1);
        if (globalIdx < g_customSetMeta.size()) {
            const CustomSetMeta& meta = g_customSetMeta[globalIdx];
            if (meta.hasLayered || meta.hasPigments || meta.HasWeaponExtras()) {
                if (const uintptr_t save = GetActiveSave()) {
                    SyncCreateInfoLayeredAndPigments(createInfo, save, meta);
                }
            }
        }
    }
}

bool TryHook(uintptr_t rva, const uint8_t* expected, size_t len, hook::Handler h, const char* name) {
    const uintptr_t site = g_base + rva;
    if (!Readable(site, len) || memcmp(reinterpret_cast<const void*>(site), expected, len) != 0) {
        return false;
    }
    if (!hook::InstallCtxHook(site, len, h, expected, len)) {
        Log("arena: InstallCtxHook failed for %s at %p", name, reinterpret_cast<void*>(site));
        return false;
    }
    Log("arena: hooked %s at %p", name, reinterpret_cast<void*>(site));
    return true;
}

} // namespace

bool IsArenaOrChallengeQuestId(uint32_t questId) {
    // Matches MHW 15.23 GetQuestCategory (0x1419751b0):
    //   category 5 = Arena Quest (3000..4999)
    //   category 6 = Challenge Quest (63000..63999)
    return (questId >= 3000 && questId < 5000) || (questId >= 63000 && questId < 64000);
}

bool ShouldUseArenaFlow(uint32_t questId, const ArenaConfig& cfg) {
    if (cfg.mode == SelectMode::Never) return false;
    if (cfg.mode == SelectMode::Always) return true;
    return IsArenaOrChallengeQuestId(questId) || !cfg.equip_file.empty();
}

void Init(uintptr_t exeBase, const std::string& dllDir, uint32_t questId,
          const ArenaConfig& cfg, LogFn logFn) {
    g_base = exeBase;
    g_dllDir = dllDir;
    g_questId = questId;
    g_cfg = cfg;
    g_log = logFn;
}

void NotifyTitleTransitioningToHub() {
    g_forceNextAreaToHub = true;
}

bool InstallHooks(uintptr_t exeBase) {
    if (g_hooksInstalled) return true;
    g_base = exeBase;

    static bool hA = false, hB = false, hC = false, hD = false, hE = false, hF = false,
                hG = false, hH = false, hI = false, hJ = false, hK = false, hL = false, hM = false;
    if (!hA) hA = TryHook(kFnAreaTransition, kAreaTransitionExpected, sizeof(kAreaTransitionExpected), &OnAreaTransition, "sMhArea::transition");
    if (!hB) hB = TryHook(kFnAreaUpdate, kAreaUpdateExpected, sizeof(kAreaUpdateExpected), &OnAreaUpdate, "aArea::update");
    if (!hC) hC = TryHook(kFnArenaClose, kArenaCloseExpected, sizeof(kArenaCloseExpected), &OnArenaClose, "uGUIArenaCounter::onClose");
    if (!hD) hD = TryHook(kFnArenaGetEquip, kArenaGetEquipExpected, sizeof(kArenaGetEquipExpected), &OnArenaGetEquip, "uGUIArenaCounter::getEquip");
    if (!hE) hE = TryHook(kFnArenaUpdate, kArenaUpdateExpected, sizeof(kArenaUpdateExpected), &OnArenaUpdate, "uGUIArenaCounter::onUpdate");
    if (!hF) hF = TryHook(kFnSendArenaEquip, kSendArenaEquipExpected, sizeof(kSendArenaEquipExpected), &OnSendArenaEquip, "sQuest::sendArenaEquip");
    if (!hG) hG = TryHook(kFnSpawnPreviewPlayer, kSpawnPreviewExpected, sizeof(kSpawnPreviewExpected), &OnSpawnPreviewPlayer, "sPlayer::spawnPreview");
    if (!hH) hH = TryHook(kFnArenaConfirm, kArenaConfirmExpected, sizeof(kArenaConfirmExpected), &OnArenaConfirm, "uGUIArenaCounter::onConfirm");
    if (!hI) hI = TryHook(kFnArenaFinish, kArenaFinishExpected, sizeof(kArenaFinishExpected), &OnArenaFinish, "uGUIArenaCounter::finishEquipSelect");
    if (!hJ) hJ = TryHook(kFnArenaApplyDone, kArenaApplyDoneExpected, sizeof(kArenaApplyDoneExpected), &OnArenaApplyDone, "cUserData::applyArenaEquip(tail)");
    if (!hK) hK = TryHook(kFnArenaRestoreDone, kArenaRestoreDoneExpected, sizeof(kArenaRestoreDoneExpected), &OnArenaRestoreDone, "cUserData::restoreArenaEquip(tail)");
    if (!hL) hL = TryHook(kFnArenaHoverDone, kArenaHoverDoneExpected, sizeof(kArenaHoverDoneExpected), &OnArenaHoverDone, "uGUIArenaCounter::hoverPreview(tail)");
    if (!hM) hM = TryHook(kFnApplyAcEquipMid, kApplyAcEquipMidExpected, sizeof(kApplyAcEquipMidExpected), &OnArenaAcEquipApplied, "cUserData::applyAcEquip(weapon-extras)");

    g_hooksInstalled = hA && hB && hC && hD && hE && hF && hG && hH && hI && hJ && hK && hL && hM;
    return g_hooksInstalled;
}

} // namespace arena
