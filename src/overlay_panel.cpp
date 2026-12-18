// Optional mhw_overlay.dll integration for Castle Schrade Launcher.
// Exposes all 9 public auto_quest_start.ini options inside the unified overlay drawer
// and auto-writes changes atomically back to disk (takes effect on next game restart; no hot-reload).
#include "overlay_panel.h"
#include "arena_equip.h"
#include "quest_catalog.h"

#include <windows.h>
#include "mhw_overlay_api.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace overlay {

namespace {

constexpr int kQuestIdMin = 101;
constexpr int kQuestIdMax = 67809;

struct PresetQuest {
    int id;
    const char* buttonLabel;
};

constexpr PresetQuest kPresetQuests[] = {
    {66845, "黑龙"},
    {66843, "暗夜恒星"},
    {66850, "雪花沉睡"},
    {3001,  "斗技02"},
    {3071,  "大师斗技02"},
    {63073, "大师挑战01"},
};

std::mutex g_mu;
std::string g_iniPath;
RuntimeSummary g_runtime{};
LogFn g_log = nullptr;

// Overlay registration & async loader state
const MhwOverlayApi* g_api = nullptr;
MhwOverlayTabHandle g_tab = MHW_OVERLAY_INVALID_HANDLE;
std::atomic<bool> g_registered{false};
std::atomic<bool> g_shutdown{false};
HANDLE g_stopEvent = nullptr;
HANDLE g_regThread = nullptr;

// UI editor state (accessed on RenderingThread under g_mu)
bool g_editorLoaded = false;
IniSettings g_edit{};
int32_t g_questIdBuf = 66845;
int32_t g_questCategoryFilter = 0; // 0 = All, 1..8 = category 0..7
char g_questSearchBuf[64] = {};
uint32_t g_saveCount = 0;
bool g_lastSaveOk = true;
std::string g_statusMsg = "已与磁盘 INI 同步";

void Log(const char* fmt, ...) {
    if (!g_log) return;
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    g_log("%s", buf);
}

std::string Trim(std::string s) {
    const char* ws = " \t\r\n";
    const size_t a = s.find_first_not_of(ws);
    if (a == std::string::npos) return {};
    const size_t b = s.find_last_not_of(ws);
    return s.substr(a, b - a + 1);
}

bool ParseStrictInt(const std::string& raw, int& out) {
    const std::string s = Trim(raw);
    if (s.empty()) return false;
    errno = 0;
    char* end = nullptr;
    const long long val = std::strtoll(s.c_str(), &end, 10);
    if (errno == ERANGE || end != s.c_str() + s.size()) return false;
    if (val < INT_MIN || val > INT_MAX) return false;
    out = static_cast<int>(val);
    return true;
}

int ParseArenaModeIdx(const std::string& raw, bool* valid = nullptr) {
    std::string s = Trim(raw);
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (s.empty() || s == "auto") { if (valid) *valid = true; return 0; }
    if (s == "always" || s == "1" || s == "true" || s == "on") { if (valid) *valid = true; return 1; }
    if (s == "never" || s == "0" || s == "false" || s == "off") { if (valid) *valid = true; return 2; }
    if (valid) *valid = false;
    return 0;
}

const char* ArenaModeToStr(int idx) {
    switch (idx) {
    case 1: return "always";
    case 2: return "never";
    default: return "auto";
    }
}

bool ReadWholeFile(const std::string& path, std::string& out) {
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "rb") != 0 || !f) return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.clear();
    if (n > 0) {
        out.resize(static_cast<size_t>(n));
        const size_t got = fread(&out[0], 1, static_cast<size_t>(n), f);
        out.resize(got);
    }
    fclose(f);
    return true;
}

std::string BuildDefaultIniText(const IniSettings& s, const char* nl) {
    std::string out;
    out.reserve(1400);
    auto line = [&](const std::string& text) {
        out += text;
        out += nl;
    };
    line("[auto_quest_start]");
    line("; 总开关：1 = 启用；0 = 完全停用，不安装 hook，也不修改游戏内存。");
    line("; 修改后需要重启游戏。");
    line(std::string("enabled=") + (s.enabled ? "1" : "0"));
    line("");
    line("; 仅加速标题：1 = 跳过已识别的固定等待，完整保留加载，手动选择存档。");
    line("; 0 = 使用自动启动与资源裁剪，去向由 title_only_hub 决定。");
    line(std::string("title_screen_only=") + (s.title_screen_only ? "1" : "0"));
    line("");
    line("; 自动进入集会：1 = 自动选择 save_slot、正常建房并进入原生据点/集会区域。");
    line("; title_screen_only=1 优先于此项。两个模式均为 0 时自动进入指定任务。");
    line(std::string("title_only_hub=") + (s.title_only_hub ? "1" : "0"));
    line("");
    line("; 再次回到标题后，手动选择存档是否仍进入 quest_id 指定的任务（仅直进普通任务模式有效）。");
    line(std::string("rehook_on_return=") + (s.rehook_on_return ? "1" : "0"));
    line("");
    line("; 存档槽位：0 / 1 / 2，对应游戏内的三个存档位。");
    line("save_slot=" + std::to_string(std::clamp(s.save_slot, 0, 2)));
    line("");
    line("; 游戏启动后自动接受的任务 ID（101-67809，仅在自动任务模式生效；66845=黑龙，3001=斗技大会02）。");
    line("quest_id=" + std::to_string(std::clamp(s.quest_id, kQuestIdMin, kQuestIdMax)));
    line("");
    line("; [实验性] DX11 启动加速：1 = 启用；0 = 停用。");
    line(std::string("dx11_fast=") + (s.dx11_fast ? "1" : "0"));
    line("");
    line("; [实验性] DX12 加载加速：1 = 启用；0 = 停用。");
    line(std::string("dx12_fast=") + (s.dx12_fast ? "1" : "0"));
    line("");
    line("; 斗技大会 / 挑战任务装备选择模式（auto / always / never；仅调用原生选装界面，不注入装备）。");
    line(std::string("arena_equip_select=") + ArenaModeToStr(s.arena_equip_select));
    return out;
}

bool AtomicWriteFile(const std::string& path, const std::string& data, std::string* errOut) {
    const std::string tmpPath = path + ".tmp";
    FILE* f = nullptr;
    if (fopen_s(&f, tmpPath.c_str(), "wb") != 0 || !f) {
        if (errOut) *errOut = "无法创建临时文件 (" + tmpPath + ")";
        return false;
    }
    const size_t written = data.empty() ? 0 : fwrite(data.data(), 1, data.size(), f);
    const int flushRc = fflush(f);
    const int closeRc = fclose(f);
    if (written != data.size() || flushRc != 0 || closeRc != 0) {
        DeleteFileA(tmpPath.c_str());
        if (errOut) *errOut = "写入临时 INI 文件失败";
        return false;
    }
    if (!MoveFileExA(tmpPath.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD err = GetLastError();
        DeleteFileA(tmpPath.c_str());
        if (errOut) *errOut = "替换 INI 文件失败 (Win32 err=" + std::to_string(err) + ")";
        return false;
    }
    return true;
}

void PersistLocked() {
    g_edit.save_slot = std::clamp(g_edit.save_slot, 0, 2);
    g_edit.quest_id = std::clamp(g_edit.quest_id, kQuestIdMin, kQuestIdMax);
    g_edit.arena_equip_select = std::clamp(g_edit.arena_equip_select, 0, 2);
    g_questIdBuf = g_edit.quest_id;

    std::string err;
    if (SaveIniPreservingComments(g_iniPath, g_edit, &err)) {
        ++g_saveCount;
        g_lastSaveOk = true;
        g_statusMsg = "已自动写回 auto_quest_start.ini (第 " + std::to_string(g_saveCount) + " 次) — 重启游戏生效";
    } else {
        g_lastSaveOk = false;
        g_statusMsg = "自动写回失败: " + err;
        Log("overlay: %s", g_statusMsg.c_str());
    }
}

void ReloadFromDiskLocked() {
    std::string note;
    IniSettings loaded{};
    const bool ok = LoadIniForEditor(g_iniPath, loaded, &note);
    g_edit = loaded;
    g_questIdBuf = g_edit.quest_id;
    g_editorLoaded = true;
    g_lastSaveOk = ok;
    if (!note.empty()) {
        g_statusMsg = note;
    } else {
        g_statusMsg = "已从磁盘读取 auto_quest_start.ini";
    }
}

bool ContainsCaseInsensitiveAscii(const char* haystack, const std::string& needleLower) {
    if (needleLower.empty()) return true;
    if (!haystack || !haystack[0]) return false;
    std::string h(haystack);
    for (char& ch : h) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return h.find(needleLower) != std::string::npos;
}

bool MatchesQuestFilter(const QuestCatalogEntry& e, int32_t catFilter, const std::string& queryTrimmed,
                        const std::string& queryLower) {
    if (catFilter > 0 && static_cast<int32_t>(e.category) != (catFilter - 1)) return false;
    if (queryTrimmed.empty()) return true;
    if (std::strstr(e.zhName, queryTrimmed.c_str()) != nullptr) return true;
    if (ContainsCaseInsensitiveAscii(e.enName, queryLower)) return true;
    const std::string idStr = std::to_string(e.id);
    if (idStr.find(queryTrimmed) != std::string::npos) return true;
    return false;
}

void MHW_OVERLAY_CALL OnDrawLauncherTab(const MhwOverlayTabCtx* ctx, void*) {
    if (!ctx || !ctx->api || !ctx->api->ui) return;
    const MhwOverlayUiApi* ui = ctx->api->ui;

    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_editorLoaded) {
        ReloadFromDiskLocked();
    }

    // ---- Header & Active Runtime Status ----
    ui->Text("虚黑城启动器 / Castle Schrade Launcher");
    ui->SameLine(0.0f, 10.0f);
    if (!g_runtime.enabled) {
        ui->StatusPill("本次启动: 已停用",
                       MHW_OVL_COL32(75, 75, 85, 220),
                       MHW_OVL_COL32(130, 130, 145, 255),
                       MHW_OVL_COL32(230, 230, 235, 255));
    } else if (g_runtime.title_screen_only) {
        ui->StatusPill(g_runtime.fallback_triggered ? "本次启动: 安全降级(仅标题)" : "本次启动: 仅加速标题",
                       g_runtime.fallback_triggered ? MHW_OVL_COL32(140, 88, 22, 220) : MHW_OVL_COL32(50, 92, 130, 220),
                       g_runtime.fallback_triggered ? MHW_OVL_COL32(230, 165, 60, 255) : MHW_OVL_COL32(110, 175, 230, 255),
                       MHW_OVL_COL32(250, 245, 235, 255));
    } else if (g_runtime.title_only_hub) {
        ui->StatusPill("本次启动: 自动进集会",
                       MHW_OVL_COL32(34, 105, 68, 220),
                       MHW_OVL_COL32(92, 200, 140, 255),
                       MHW_OVL_COL32(240, 255, 245, 255));
    } else if (g_runtime.use_arena_flow) {
        char pill[64];
        std::snprintf(pill, sizeof(pill), "本次启动: 斗技选装 (%d)", g_runtime.quest_id);
        ui->StatusPill(pill,
                       MHW_OVL_COL32(115, 72, 28, 220),
                       MHW_OVL_COL32(230, 165, 75, 255),
                       MHW_OVL_COL32(255, 245, 225, 255));
    } else {
        char pill[64];
        std::snprintf(pill, sizeof(pill), "本次启动: 直进任务 (%d)", g_runtime.quest_id);
        ui->StatusPill(pill,
                       MHW_OVL_COL32(115, 45, 45, 220),
                       MHW_OVL_COL32(225, 110, 110, 255),
                       MHW_OVL_COL32(255, 238, 238, 255));
    }

    if (g_runtime.fallback_triggered && !g_runtime.fallback_reason.empty()) {
        ui->TextColored(MHW_OVL_COL32(245, 190, 85, 255),
                        ("本次启动降级原因: " + g_runtime.fallback_reason).c_str());
    }
    ui->TextDisabled("所有修改均自动写回 auto_quest_start.ini，重启游戏后生效（不热更新当前对局）。");

    // ---- Master Switch & Mode ----
    ui->SeparatorText("启动模式 / Startup Mode");

    if (ui->Checkbox("启用启动器 (enabled)", &g_edit.enabled)) {
        PersistLocked();
    }
    if (!g_edit.enabled) {
        ui->TextColored(MHW_OVL_COL32(245, 190, 85, 255),
                        "提示: enabled=0，下次启动将停用插件；下方配置仍可预先修改并自动保存。");
    }

    int32_t modeIdx = 0;
    if (g_edit.title_screen_only) modeIdx = 2;
    else if (g_edit.title_only_hub) modeIdx = 0;
    else modeIdx = 1;

    static const char* const kModeItems[3] = {
        "自动进入集会 (title_only_hub=1, 默认)",
        "自动进入指定任务 / 斗技 (title_only_hub=0)",
        "仅加速标题 / 手动选档 (title_screen_only=1)",
    };
    ui->SetNextItemWidth(-1.0f);
    if (ui->Combo("启动模式##csl_mode", &modeIdx, kModeItems, 3)) {
        if (modeIdx == 0) {
            g_edit.title_screen_only = false;
            g_edit.title_only_hub = true;
        } else if (modeIdx == 1) {
            g_edit.title_screen_only = false;
            g_edit.title_only_hub = false;
        } else {
            g_edit.title_screen_only = true;
            g_edit.title_only_hub = false;
        }
        PersistLocked();
    }

    const bool isManualTitle = g_edit.title_screen_only;
    const bool isAutoQuest = !g_edit.title_screen_only && !g_edit.title_only_hub;

    static const char* const kSlotItems[3] = {
        "槽位 0 (第 1 个存档)",
        "槽位 1 (第 2 个存档)",
        "槽位 2 (第 3 个存档)",
    };
    int32_t slotIdx = std::clamp(g_edit.save_slot, 0, 2);
    ui->SetNextItemWidth(-1.0f);
    if (ui->Combo("存档槽位 (save_slot)##csl_slot", &slotIdx, kSlotItems, 3)) {
        g_edit.save_slot = slotIdx;
        PersistLocked();
    }
    if (isManualTitle) {
        ui->TextDisabled("仅加速标题模式下不自动选档（仍可预先修改保存）。");
    }

    // ---- Quest & Arena Section ----
    ui->SeparatorText("任务与斗技设置 / Quest & Arena");
    if (!isAutoQuest) {
        ui->TextColored(MHW_OVL_COL32(245, 190, 85, 255),
                        "当前模式不是“自动进入任务”；修改任务仍会写入 INI。");
        ui->SameLine(0.0f, 8.0f);
        if (ui->SmallButton("切为自动进入任务##csl_to_quest")) {
            g_edit.title_screen_only = false;
            g_edit.title_only_hub = false;
            PersistLocked();
        }
    }

    arena::ArenaConfig previewArenaCfg{};
    previewArenaCfg.mode = static_cast<arena::SelectMode>(std::clamp(g_edit.arena_equip_select, 0, 2));
    const bool willUseArena = arena::ShouldUseArenaFlow(static_cast<uint32_t>(g_edit.quest_id), previewArenaCfg);
    const QuestCatalogEntry* curEntry = FindQuestCatalogEntry(g_edit.quest_id);
    {
        char curLine[256];
        const char* flow = willUseArena ? "原生选装" : "一步直进";
        if (curEntry && curEntry->category < 8) {
            std::snprintf(curLine, sizeof(curLine), "当前任务: [%s] %s (%d) — %s",
                          kQuestCategoryShortNames[curEntry->category], curEntry->zhName, curEntry->id, flow);
        } else {
            std::snprintf(curLine, sizeof(curLine), "当前任务: 自定义/未收录任务 (%d) — %s",
                          g_edit.quest_id, flow);
        }
        ui->TextColored(MHW_OVL_COL32(245, 220, 140, 255), curLine);
    }

    ui->TextDisabled("热门快捷:");
    for (size_t i = 0; i < sizeof(kPresetQuests) / sizeof(kPresetQuests[0]); ++i) {
        if (i > 0) ui->SameLineOrWrap(96.0f, false);
        if (ui->SmallButton(kPresetQuests[i].buttonLabel)) {
            g_edit.quest_id = kPresetQuests[i].id;
            g_questIdBuf = kPresetQuests[i].id;
            PersistLocked();
        }
    }

    ui->SetNextItemWidth(-1.0f);
    ui->Combo("任务分类##csl_qcat", &g_questCategoryFilter,
              kQuestCategoryFilterLabels, static_cast<int32_t>(kQuestCategoryFilterCount));

    ui->SetNextItemWidth(220.0f);
    ui->InputText("##csl_qsearch", g_questSearchBuf, sizeof(g_questSearchBuf),
                  "搜索任务名 / 英文名 / ID...", kMhwOvlInputTextNone);
    ui->SameLine(0.0f, 6.0f);
    if (ui->SmallButton("清空##csl_qclear")) {
        g_questSearchBuf[0] = '\0';
    }

    const std::string queryTrimmed = Trim(g_questSearchBuf);
    std::string queryLower = queryTrimmed;
    for (char& ch : queryLower) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

    std::vector<size_t> matchedIndices;
    matchedIndices.reserve(kQuestCatalogCount);
    for (size_t i = 0; i < kQuestCatalogCount; ++i) {
        if (MatchesQuestFilter(kQuestCatalog[i], g_questCategoryFilter, queryTrimmed, queryLower)) {
            matchedIndices.push_back(i);
        }
    }
    {
        char cntBuf[64];
        std::snprintf(cntBuf, sizeof(cntBuf), "任务列表 (%zu / %zu，点选即自动保存):",
                      matchedIndices.size(), kQuestCatalogCount);
        ui->TextDisabled(cntBuf);
    }

    if (ui->BeginChild("csl_quest_list", MhwOvlVec2{0.0f, 185.0f},
                       kMhwOvlChildFlagBorders, kMhwOvlWinFlagNone)) {
        if (matchedIndices.empty()) {
            ui->TextDisabled("无匹配任务，请清空搜索或切换分类。");
        } else {
            for (size_t idx : matchedIndices) {
                const QuestCatalogEntry& e = kQuestCatalog[idx];
                const bool selected = (e.id == g_edit.quest_id);
                char rowLabel[256];
                if (g_questCategoryFilter == 0 && e.category < 8) {
                    std::snprintf(rowLabel, sizeof(rowLabel), "[%s] %s (%d)##q_%d",
                                  kQuestCategoryShortNames[e.category], e.zhName, e.id, e.id);
                } else {
                    std::snprintf(rowLabel, sizeof(rowLabel), "%s (%d)##q_%d",
                                  e.zhName, e.id, e.id);
                }
                if (ui->Selectable(rowLabel, selected, kMhwOvlSelectableNone, MhwOvlVec2{0.0f, 0.0f})) {
                    if (g_edit.quest_id != e.id) {
                        g_edit.quest_id = e.id;
                        g_questIdBuf = e.id;
                        PersistLocked();
                    }
                }
            }
        }
        ui->EndChild();
    }

    ui->SetNextItemWidth(180.0f);
    const bool qidChanged = ui->InputInt("手动任务 ID (quest_id)##csl_qid", &g_questIdBuf, 1, 100);
    const bool qidCommitted = (qidChanged && !ui->IsItemActive()) || ui->IsItemDeactivatedAfterEdit();
    if (qidCommitted) {
        const int clamped = std::clamp(static_cast<int>(g_questIdBuf), kQuestIdMin, kQuestIdMax);
        g_questIdBuf = clamped;
        if (clamped != g_edit.quest_id) {
            g_edit.quest_id = clamped;
            PersistLocked();
        }
    }

    static const char* const kArenaModeItems[3] = {
        "auto — 斗技(3000-4999)/挑战(63000-63999)自动开原生选装",
        "always — 始终尝试开原生选装 (无预设则直接出发)",
        "never — 禁用原生选装，直接穿当前装备进任务",
    };
    int32_t arenaIdx = std::clamp(g_edit.arena_equip_select, 0, 2);
    ui->SetNextItemWidth(-1.0f);
    if (ui->Combo("斗技选装 (arena_equip_select)##csl_arena", &arenaIdx, kArenaModeItems, 3)) {
        g_edit.arena_equip_select = arenaIdx;
        PersistLocked();
    }

    if (ui->Checkbox("返回标题再选档仍进任务 (rehook_on_return)", &g_edit.rehook_on_return)) {
        PersistLocked();
    }
    if (willUseArena) {
        ui->TextDisabled("斗技选装流程返回标题后自动恢复原生入口，此项仅对直进普通任务生效。");
    }

    // ---- Experimental Graphics Accelerations ----
    ui->SeparatorText("实验性图形加速 / Graphics Fast");
    if (ui->Checkbox("DX11 启动加速 (dx11_fast，需预加载 dinput8.dll)", &g_edit.dx11_fast)) {
        PersistLocked();
    }
    if (ui->Checkbox("DX12 加载加速 (dx12_fast，64MB Placed Heap)", &g_edit.dx12_fast)) {
        PersistLocked();
    }
    if (isManualTitle) {
        ui->TextDisabled("仅加速标题模式下不会启用 DX11 / DX12 启动加速（仍可预先修改保存）。");
    }

    // ---- Footer Actions & Persistence Feedback ----
    ui->Separator();
    if (ui->SmallButton("恢复默认 (自动进集会)")) {
        g_edit = IniSettings{};
        g_questIdBuf = g_edit.quest_id;
        PersistLocked();
    }
    ui->SameLine(0.0f, 8.0f);
    if (ui->SmallButton("重新读取 INI")) {
        ReloadFromDiskLocked();
    }

    const MhwOvlCol32 statusCol = g_lastSaveOk
        ? (g_saveCount > 0 ? MHW_OVL_COL32(125, 225, 155, 255) : MHW_OVL_COL32(180, 185, 195, 255))
        : MHW_OVL_COL32(250, 120, 115, 255);
    ui->TextColored(statusCol, g_statusMsg.c_str());
}

bool TryRegisterOnce() {
    if (g_registered.load(std::memory_order_acquire) || g_shutdown.load(std::memory_order_acquire)) {
        return true;
    }
    const MhwOverlayApi* api = MhwOverlay_TryAcquire();
    if (!api || !api->layers || !api->layers->RegisterTab) return false;

    std::lock_guard<std::mutex> lk(g_mu);
    if (g_registered.load(std::memory_order_acquire) || g_shutdown.load(std::memory_order_acquire)) {
        return true;
    }

    MhwOverlayTabDesc desc{};
    desc.structSize = sizeof(desc);
    desc.id = "auto_quest_start";
    desc.ownerMod = "Castle Schrade Launcher";
    desc.label = "Launcher";
    desc.sortOrder = 90;
    desc.onDrawTab = &OnDrawLauncherTab;
    desc.userData = nullptr;

    const MhwOverlayTabHandle handle = api->layers->RegisterTab(&desc);
    if (handle != MHW_OVERLAY_INVALID_HANDLE) {
        g_api = api;
        g_tab = handle;
        g_registered.store(true, std::memory_order_release);
        Log("overlay: registered 'Launcher' tab in mhw_overlay.dll (handle=%llu)",
            static_cast<unsigned long long>(handle));
        return true;
    }
    return false;
}

DWORD WINAPI OverlayRegisterThread(LPVOID) {
    // mhw_overlay.dll loads alphabetically after auto_quest_start.dll under Stracker's Loader.
    // Poll gently up to 120s and exit immediately once registered or when mhw_overlay is absent.
    for (int i = 0; i < 480; ++i) {
        if (g_shutdown.load(std::memory_order_acquire)) return 0;
        if (TryRegisterOnce()) return 0;
        if (g_stopEvent) {
            if (WaitForSingleObject(g_stopEvent, 250) == WAIT_OBJECT_0) return 0;
        } else {
            Sleep(250);
        }
    }
    return 0;
}

} // namespace

bool LoadIniForEditor(const std::string& iniPath, IniSettings& out, std::string* noteOut) {
    out = IniSettings{}; // Shipped defaults: enabled=1, title_only_hub=1, rehook_on_return=0, save_slot=0, quest_id=66845
    std::string data;
    if (!ReadWholeFile(iniPath, data)) {
        if (noteOut) *noteOut = "磁盘无 INI 文件，已按默认配置显示（修改任意项将自动生成）";
        return true;
    }

    size_t pos = 0;
    if (data.size() >= 3 &&
        static_cast<unsigned char>(data[0]) == 0xEF &&
        static_cast<unsigned char>(data[1]) == 0xBB &&
        static_cast<unsigned char>(data[2]) == 0xBF) {
        pos = 3;
    }

    bool inSection = false;
    bool sectionFound = false;
    std::unordered_map<std::string, std::string> kv;
    while (pos < data.size()) {
        size_t e = data.find('\n', pos);
        if (e == std::string::npos) e = data.size();
        const std::string line = Trim(data.substr(pos, e - pos));
        pos = e + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            inSection = (line == "[auto_quest_start]");
            if (inSection) sectionFound = true;
            continue;
        }
        if (!inSection) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = Trim(line.substr(0, eq));
        if (key.empty() || kv.find(key) != kv.end()) continue;
        kv.emplace(key, Trim(line.substr(eq + 1)));
    }

    if (!sectionFound) {
        if (noteOut) *noteOut = "INI 缺少 [auto_quest_start] 节，已按默认配置显示（修改将自动修复）";
        return true;
    }

    bool hadInvalid = false;
    auto readBool = [&](const char* key, bool def) -> bool {
        const auto it = kv.find(key);
        if (it == kv.end()) return def;
        int v = 0;
        if (!ParseStrictInt(it->second, v)) { hadInvalid = true; return def; }
        return v != 0;
    };

    out.enabled = readBool("enabled", true);
    const bool legacyTitleOnly = readBool("title_only", false);
    out.title_screen_only = readBool("title_screen_only", legacyTitleOnly);
    out.title_only_hub = readBool("title_only_hub", false);
    out.rehook_on_return = readBool("rehook_on_return", true);
    out.dx11_fast = readBool("dx11_fast", true);
    out.dx12_fast = readBool("dx12_fast", true);

    if (const auto it = kv.find("save_slot"); it != kv.end()) {
        int v = 0;
        if (ParseStrictInt(it->second, v) && v >= 0 && v <= 2) {
            out.save_slot = v;
        } else {
            hadInvalid = true;
            out.save_slot = 0;
        }
    }
    if (const auto it = kv.find("quest_id"); it != kv.end()) {
        int v = 0;
        if (ParseStrictInt(it->second, v) && v >= kQuestIdMin && v <= kQuestIdMax) {
            out.quest_id = v;
        } else {
            hadInvalid = true;
            out.quest_id = 66845;
        }
    }
    if (const auto it = kv.find("arena_equip_select"); it != kv.end()) {
        bool valid = false;
        out.arena_equip_select = ParseArenaModeIdx(it->second, &valid);
        if (!valid) hadInvalid = true;
    }

    if (noteOut && hadInvalid) {
        *noteOut = "原 INI 含无效值，界面已显示安全修正值（修改任意项将自动写回修复）";
    }
    return true;
}

bool SaveIniPreservingComments(const std::string& iniPath, const IniSettings& s, std::string* errOut) {
    if (iniPath.empty()) {
        if (errOut) *errOut = "INI 路径为空";
        return false;
    }

    const int safeSlot = std::clamp(s.save_slot, 0, 2);
    const int safeQuest = std::clamp(s.quest_id, kQuestIdMin, kQuestIdMax);
    const std::vector<std::pair<std::string, std::string>> orderedPairs = {
        {"enabled",            s.enabled ? "1" : "0"},
        {"title_screen_only",  s.title_screen_only ? "1" : "0"},
        {"title_only_hub",     s.title_only_hub ? "1" : "0"},
        {"rehook_on_return",   s.rehook_on_return ? "1" : "0"},
        {"save_slot",          std::to_string(safeSlot)},
        {"quest_id",           std::to_string(safeQuest)},
        {"dx11_fast",          s.dx11_fast ? "1" : "0"},
        {"dx12_fast",          s.dx12_fast ? "1" : "0"},
        {"arena_equip_select", ArenaModeToStr(s.arena_equip_select)},
    };
    std::unordered_map<std::string, std::string> desired;
    for (const auto& kv : orderedPairs) desired.emplace(kv.first, kv.second);

    std::string raw;
    if (!ReadWholeFile(iniPath, raw) || raw.empty()) {
        return AtomicWriteFile(iniPath, BuildDefaultIniText(s, "\r\n"), errOut);
    }

    const bool hasBom = (raw.size() >= 3 &&
                         static_cast<unsigned char>(raw[0]) == 0xEF &&
                         static_cast<unsigned char>(raw[1]) == 0xBB &&
                         static_cast<unsigned char>(raw[2]) == 0xBF);
    const char* nl = (raw.find("\r\n") != std::string::npos) ? "\r\n" : "\n";

    std::vector<std::string> lines;
    size_t pos = hasBom ? 3 : 0;
    while (pos < raw.size()) {
        size_t e = raw.find('\n', pos);
        if (e == std::string::npos) {
            std::string ln = raw.substr(pos);
            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
            lines.push_back(std::move(ln));
            break;
        }
        std::string ln = raw.substr(pos, e - pos);
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        lines.push_back(std::move(ln));
        pos = e + 1;
    }

    bool sectionFound = false;
    bool inSection = false;
    std::unordered_set<std::string> writtenKeys;
    std::vector<std::string> outLines;
    outLines.reserve(lines.size() + 12);

    auto appendMissingKeys = [&]() {
        for (const auto& kv : orderedPairs) {
            if (writtenKeys.find(kv.first) == writtenKeys.end()) {
                outLines.push_back(kv.first + "=" + kv.second);
                writtenKeys.insert(kv.first);
            }
        }
    };

    for (const std::string& origLine : lines) {
        const std::string trimmed = Trim(origLine);
        if (!trimmed.empty() && trimmed[0] == '[') {
            if (inSection) {
                // Closing [auto_quest_start] before the next section: flush any missing keys.
                appendMissingKeys();
            }
            inSection = (trimmed == "[auto_quest_start]");
            if (inSection) sectionFound = true;
            outLines.push_back(origLine);
            continue;
        }

        if (inSection && !trimmed.empty() && trimmed[0] != ';' && trimmed[0] != '#') {
            const size_t eq = origLine.find('=');
            if (eq != std::string::npos) {
                const std::string key = Trim(origLine.substr(0, eq));
                const auto it = desired.find(key);
                if (it != desired.end()) {
                    if (writtenKeys.find(key) == writtenKeys.end()) {
                        outLines.push_back(key + "=" + it->second);
                        writtenKeys.insert(key);
                    }
                    // Drop duplicate occurrences of the same managed key inside [auto_quest_start].
                    continue;
                }
            }
        }
        outLines.push_back(origLine);
    }

    if (inSection) {
        appendMissingKeys();
    }

    if (!sectionFound) {
        if (!outLines.empty() && !outLines.back().empty()) {
            outLines.emplace_back();
        }
        outLines.push_back("[auto_quest_start]");
        appendMissingKeys();
    }

    std::string result;
    if (hasBom) result.append("\xEF\xBB\xBF", 3);
    for (const std::string& ln : outLines) {
        result += ln;
        result += nl;
    }
    return AtomicWriteFile(iniPath, result, errOut);
}

void StartAsync(const std::string& iniPath, const RuntimeSummary& activeRuntime, LogFn logFn) {
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_iniPath = iniPath;
        g_runtime = activeRuntime;
        g_log = logFn;
        g_editorLoaded = false;
        g_saveCount = 0;
        g_lastSaveOk = true;
        g_statusMsg = "已与磁盘 INI 同步";
    }
    g_shutdown.store(false, std::memory_order_release);
    if (TryRegisterOnce()) return;

    if (!g_stopEvent) {
        g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    if (!g_regThread) {
        g_regThread = CreateThread(nullptr, 0, OverlayRegisterThread, nullptr, 0, nullptr);
    }
}

void Shutdown() {
    g_shutdown.store(true, std::memory_order_release);
    if (g_stopEvent) {
        SetEvent(g_stopEvent);
    }
    if (g_regThread) {
        WaitForSingleObject(g_regThread, 1000);
        CloseHandle(g_regThread);
        g_regThread = nullptr;
    }
    if (g_stopEvent) {
        CloseHandle(g_stopEvent);
        g_stopEvent = nullptr;
    }

    std::lock_guard<std::mutex> lk(g_mu);
    if (g_api && g_api->layers && g_api->layers->UnregisterTab && g_tab != MHW_OVERLAY_INVALID_HANDLE) {
        g_api->layers->UnregisterTab(g_tab);
    }
    g_tab = MHW_OVERLAY_INVALID_HANDLE;
    g_api = nullptr;
    g_registered.store(false, std::memory_order_release);
}

} // namespace overlay
