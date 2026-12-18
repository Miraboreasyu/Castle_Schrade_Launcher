#pragma once
#include <cstdint>

namespace hook { struct Ctx; }

namespace arena {

enum class SelectMode {
    Auto = 0,   // Arena/Challenge quests open native uGUIArenaCounter; normal quests use 1-phase jump
    Always = 1, // Always open native uGUIArenaCounter when the quest has vanilla arena sets
    Never = 2,  // Direct 1-phase jump even for Arena/Challenge quests
};

struct ArenaConfig {
    SelectMode mode = SelectMode::Auto;
};

using LogFn = void (*)(const char* fmt, ...);

// Returns true if questId is an Arena (3000..4999) or Challenge (63000..63999) quest.
bool IsArenaOrChallengeQuestId(uint32_t questId);

// Returns true if Castle Schrade Launcher should use the Gathering Hub -> native uGUIArenaCounter flow
// instead of the 1-phase direct quest jump.
bool ShouldUseArenaFlow(uint32_t questId, const ArenaConfig& cfg);

// Initialize arena module state (call once after config is loaded and exe base is known).
void Init(uintptr_t exeBase, uint32_t questId, const ArenaConfig& cfg, LogFn logFn);

// Notify arena module that aTitle reached state 0x11 and is transitioning to the hub.
void NotifyTitleTransitioningToHub();

// Preflight all arena-flow hook sites without modifying memory.
bool PreflightHooks(uintptr_t exeBase);

// Install all arena-flow hooks atomically (preflight first; rollback partial installs on failure).
bool InstallHooks(uintptr_t exeBase);

// Roll back any arena-flow hooks installed during startup.
void RollbackHooks();

// Query whether all arena-flow hooks are currently installed.
bool AreHooksInstalled();

} // namespace arena
