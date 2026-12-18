// Native Arena / Challenge quest equipment-selection flow for Castle Schrade Launcher
// (MHW 15.23 / Steam build 15539686).
// Enters the Gathering Hub, accepts the configured Arena/Challenge quest, opens the game's
// vanilla uGUIArenaCounter selector, and departs natively after confirmation.
// Does NOT inject, mutate, or override any equipment, layered armor, pigments, pouches, or radials.
#include "arena_equip.h"
#include "hook.h"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace arena {

namespace {

// MHW 15.23 / Steam build 15539686 RVAs.
constexpr uintptr_t kPQuest            = 0x500ED30; // sQuest::Instance
constexpr uintptr_t kPMhArea           = 0x51C42B8; // sMhArea::Instance
constexpr uintptr_t kPMhGUI            = 0x51C4640; // sMhGUI::Instance
constexpr uintptr_t kPPlayer           = 0x500ECA0; // sPlayer::Instance
constexpr uintptr_t kPEventDemo        = 0x500DE70; // sEventDemo::Instance
constexpr uintptr_t kPMhNet            = 0x51C46B8; // sMhNetwork::Instance
constexpr uintptr_t kPFade             = 0x500DED0; // fade manager singleton
constexpr uintptr_t kDtiCrcPrepare     = 0x4F9EA0C; // uGUIQuestPrepare DTI CRC

// Hooked functions (pure launch-flow hooks; zero equipment mutation)
constexpr uintptr_t kFnAreaTransition  = 0x1AC0FC0; // sMhArea::transition
constexpr uintptr_t kFnAreaUpdate      = 0x255E00;  // aArea::update
constexpr uintptr_t kFnArenaConfirm    = 0x1033180; // uGUIArenaCounter::onConfirm
constexpr uintptr_t kFnArenaFinish     = 0x1035360; // uGUIArenaCounter::finishEquipSelect
constexpr uintptr_t kFnArenaClose      = 0x10332D0; // uGUIArenaCounter::onClose

// Called native functions
constexpr uintptr_t kFnArenaOpenFromPrepare = 0x11373F0;
constexpr uintptr_t kFnFindArenaCounter     = 0x11372F0;
constexpr uintptr_t kFnGuiRequestClose      = 0x1FB7CC0; // uGUIBase::requestClose
constexpr uintptr_t kFnGuiCloseMsgWindow    = 0x1ADB2F0; // sMhGUI::closeMessageWindow
constexpr uintptr_t kFnRegisterQuest        = 0x1B5A8A0;
constexpr uintptr_t kFnAcceptPublishQuest   = 0x1B65870;
constexpr uintptr_t kFnQuestDataGet         = 0x30F150;
constexpr uintptr_t kFnGetMainPlayer        = 0x1B42010;
constexpr uintptr_t kFnIsOnlineSession      = 0x1B02720;
constexpr uintptr_t kFnNetHasError          = 0x1B000A0;
constexpr uintptr_t kFnNetSessionMemberCnt  = 0x1AFF240; // valid members in session
constexpr uintptr_t kFnNetSelfIndex         = 0x1B007F0; // self index in session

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

constexpr uint32_t kStageAsteraGatheringHub  = 0x12E; // st302 (Astera Gathering Hub)
constexpr uint32_t kStageSelianaGatheringHub = 0x132; // st306 (Seliana Gathering Hub)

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
uint32_t g_questId = 0;
ArenaConfig g_cfg;
LogFn g_log = nullptr;

bool g_hooksInstalled = false;
bool g_hookFlags[5] = {};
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

uint8_t Rd8(uintptr_t a) {
    uint8_t v = 0;
    if (Readable(a, sizeof(v))) memcpy(&v, reinterpret_cast<const void*>(a), sizeof(v));
    return v;
}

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

uintptr_t GetQuestRAcEquip(uintptr_t questMgr, uint32_t questId) {
    const int idx = FindQuestEntryIndex(questMgr, questId);
    if (idx < 0) return 0;
    const uintptr_t list = questMgr + 0xAEA0;
    return RdPtr(list + 0x4018 + static_cast<uintptr_t>(idx) * 8);
}

uint32_t GetRAcEquipCount(uintptr_t rAcEquip) {
    if (!rAcEquip || !Readable(rAcEquip + 0xB8, 4)) return 0;
    return Rd32(rAcEquip + 0xB8);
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

// Hook B: Drive Gathering Hub readiness -> accept quest -> open vanilla uGUIArenaCounter -> depart.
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

        const uintptr_t rAcEquip = GetQuestRAcEquip(questMgr, g_questId);
        const uint32_t setCount = GetRAcEquipCount(rAcEquip);
        if (setCount == 0) {
            Log("arena-boot: quest %u has 0 vanilla arena equip sets; departing directly without equip UI", g_questId);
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
        Log("arena-boot: hub ready (area=0x%X); quest %u accepted (%u vanilla equip sets); waiting for quest session",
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

// Hook C: Start solo-fallback timer during initial auto-boot equip selection.
void OnArenaConfirm(hook::Ctx* c) {
    if (g_bootStage != BootStage::InArenaEquipSelect) return;
    const uintptr_t arenaObj = static_cast<uintptr_t>(c->rcx);
    if (!arenaObj || !Readable(arenaObj + 0x2A24, 4)) return;
    const uint32_t mode = Rd32(arenaObj + 0x28F0);
    const uint8_t alreadyConfirmed = Rd8(arenaObj + 0x28F8);
    if (mode != 1 || alreadyConfirmed != 0) return;
    if (Rd32(arenaObj + 0x28F4) != g_questId) return;

    g_arenaConfirmSeen = true;
    g_arenaConfirmTick = GetTickCount64();
    Log("arena-boot: uGUIArenaCounter::onConfirm (quest=%u slot=%u)",
        Rd32(arenaObj + 0x28F4), Rd32(arenaObj + 0x2A20));
}

// Hook D: Detect uGUIArenaCounter::finishEquipSelect (both offline and online-ready paths).
void OnArenaFinish(hook::Ctx* c) {
    if (g_bootStage != BootStage::InArenaEquipSelect) return;
    const uintptr_t arenaObj = static_cast<uintptr_t>(c->rcx);
    if (!arenaObj || !Readable(arenaObj + 0x2A24, 4)) return;
    if (Rd32(arenaObj + 0x28F4) != g_questId) return;

    g_arenaFinishSeen = true;
    g_arenaFinishObj = arenaObj;
    Log("arena-boot: uGUIArenaCounter::finishEquipSelect (confirmed=%u slot=%u)",
        Rd8(arenaObj + 0x28F8), Rd32(arenaObj + 0x2A20));
}

// Hook E: Detect uGUIArenaCounter closing after confirmation (or cancellation) during initial auto-boot.
void OnArenaClose(hook::Ctx* c) {
    const uintptr_t arenaObj = static_cast<uintptr_t>(c->rcx);
    if (!arenaObj || !Readable(arenaObj + 0x28FC, 4)) return;
    const uint32_t mode = Rd32(arenaObj + 0x28F0);
    const uint8_t confirmed = Rd8(arenaObj + 0x28F8);
    if ((g_bootStage == BootStage::InArenaEquipSelect || g_bootStage == BootStage::ClosingArenaUi) &&
        mode == 1 && Rd32(arenaObj + 0x28F4) == g_questId) {
        if (confirmed != 0 || g_arenaConfirmSeen || g_arenaFinishSeen || g_bootStage == BootStage::ClosingArenaUi) {
            g_arenaCloseTick = GetTickCount64();
            g_bootStage = BootStage::TriggerDepart;
            Log("arena-boot: equipment confirmed & closed (confirmed=%u slot=%u); awaiting cleanup",
                confirmed, Rd32(arenaObj + 0x2A20));
        } else {
            // Player cancelled out of the arena equipment selector; stay in hub without departing.
            g_bootStage = BootStage::Done;
            Log("arena-boot: equipment selection cancelled; remaining in Gathering Hub");
        }
    }
}

struct HookSpec {
    uintptr_t rva;
    const uint8_t* expected;
    size_t len;
    hook::Handler handler;
    const char* name;
};

constexpr HookSpec kHookSpecs[5] = {
    {kFnAreaTransition, kAreaTransitionExpected, sizeof(kAreaTransitionExpected), &OnAreaTransition, "sMhArea::transition"},
    {kFnAreaUpdate,     kAreaUpdateExpected,     sizeof(kAreaUpdateExpected),     &OnAreaUpdate,     "aArea::update"},
    {kFnArenaConfirm,   kArenaConfirmExpected,   sizeof(kArenaConfirmExpected),   &OnArenaConfirm,   "uGUIArenaCounter::onConfirm"},
    {kFnArenaFinish,    kArenaFinishExpected,    sizeof(kArenaFinishExpected),    &OnArenaFinish,    "uGUIArenaCounter::finishEquipSelect"},
    {kFnArenaClose,     kArenaCloseExpected,     sizeof(kArenaCloseExpected),     &OnArenaClose,     "uGUIArenaCounter::onClose"},
};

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
    return IsArenaOrChallengeQuestId(questId);
}

void Init(uintptr_t exeBase, uint32_t questId, const ArenaConfig& cfg, LogFn logFn) {
    g_base = exeBase;
    g_questId = questId;
    g_cfg = cfg;
    g_log = logFn;
}

void NotifyTitleTransitioningToHub() {
    g_forceNextAreaToHub = true;
}

bool PreflightHooks(uintptr_t exeBase) {
    if (!exeBase) return false;
    for (size_t i = 0; i < 5; ++i) {
        if (g_hookFlags[i]) continue;
        const uintptr_t site = exeBase + kHookSpecs[i].rva;
        if (!Readable(site, kHookSpecs[i].len) ||
            memcmp(reinterpret_cast<const void*>(site), kHookSpecs[i].expected, kHookSpecs[i].len) != 0) {
            return false;
        }
    }
    return true;
}

void RollbackHooks() {
    if (!g_base) return;
    for (size_t i = 0; i < 5; ++i) {
        if (!g_hookFlags[i]) continue;
        const uintptr_t site = g_base + kHookSpecs[i].rva;
        if (hook::RestorePatchedJump(site, kHookSpecs[i].len, kHookSpecs[i].expected)) {
            Log("arena: rolled back %s at %p", kHookSpecs[i].name, reinterpret_cast<void*>(site));
        }
        g_hookFlags[i] = false;
    }
    g_hooksInstalled = false;
    g_forceNextAreaToHub = false;
    g_bootStage = BootStage::Idle;
}

bool InstallHooks(uintptr_t exeBase) {
    if (g_hooksInstalled) return true;
    g_base = exeBase;
    if (!PreflightHooks(exeBase)) return false;

    for (size_t i = 0; i < 5; ++i) {
        if (g_hookFlags[i]) continue;
        const uintptr_t site = g_base + kHookSpecs[i].rva;
        if (!hook::InstallCtxHook(site, kHookSpecs[i].len, kHookSpecs[i].handler,
                                  kHookSpecs[i].expected, kHookSpecs[i].len)) {
            Log("arena: InstallCtxHook failed for %s at %p; rolling back arena hooks",
                kHookSpecs[i].name, reinterpret_cast<void*>(site));
            RollbackHooks();
            return false;
        }
        g_hookFlags[i] = true;
        Log("arena: hooked %s at %p", kHookSpecs[i].name, reinterpret_cast<void*>(site));
    }

    g_hooksInstalled = true;
    return true;
}

bool AreHooksInstalled() {
    return g_hooksInstalled;
}

} // namespace arena
