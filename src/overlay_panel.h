#pragma once
#include <string>

namespace overlay {

using LogFn = void (*)(const char* fmt, ...);

struct IniSettings {
    bool enabled = true;
    bool title_screen_only = false;
    bool title_only_hub = true;
    bool rehook_on_return = false;
    int save_slot = 0;          // 0..2
    int quest_id = 66845;       // 101..67809
    bool dx11_fast = true;
    bool dx12_fast = true;
    int arena_equip_select = 0; // 0=auto, 1=always, 2=never
};

struct RuntimeSummary {
    bool enabled = true;
    bool title_screen_only = false;
    bool title_only_hub = false;
    bool use_arena_flow = false;
    bool fallback_triggered = false;
    int save_slot = 0;
    int quest_id = 66845;
    std::string fallback_reason;
};

// Load editable settings from disk INI (falls back to shipped defaults for missing/invalid keys).
bool LoadIniForEditor(const std::string& iniPath, IniSettings& out, std::string* noteOut = nullptr);

// Atomically save all 9 public keys to disk INI while preserving existing comments,
// blank lines, other sections, and line endings (or writing a clean default template if missing).
bool SaveIniPreservingComments(const std::string& iniPath, const IniSettings& s, std::string* errOut = nullptr);

// Start background registration loop waiting for optional mhw_overlay.dll.
// Does NOT patch game memory or install game hooks; exits once registered, timed out, or shut down.
void StartAsync(const std::string& iniPath, const RuntimeSummary& activeRuntime, LogFn logFn);

// Unregister overlay tab and stop the background thread cleanly.
void Shutdown();

} // namespace overlay
