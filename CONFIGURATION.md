# 虚黑城启动器 / Castle Schrade Launcher (v1.4.0) — INI 配置说明

## 中文

### 配置文件位置

编辑游戏目录下的 `nativePC/plugins/auto_quest_start.ini`，与 mod 的 DLL 放在同一个目录。虽然 mod 名称为“虚黑城启动器”，配置文件仍必须保留原名 `auto_quest_start.ini`。

请先退出游戏，用记事本打开文件，修改后保存，再重新启动游戏。配置不会在游戏运行中自动刷新。

### 默认配置

```ini
[auto_quest_start]
enabled=1
title_screen_only=0
title_only_hub=1
rehook_on_return=0
save_slot=0
quest_id=66845
dx11_fast=1
dx12_fast=1
arena_equip_select=auto
```

请保留 `[auto_quest_start]` 分节名称和各配置项的英文拼写，只修改等号右侧的值。以 `;` 开头的行是说明注释，不影响设置。建议用 UTF-8 保存，避免误存为 `.ini.txt`。

### 可选 mhw_overlay.dll 面板

`mhw_overlay.dll` 接入完全可选。安装后，本插件在统一面板中注册 `Launcher` 分页（默认按 `F10` 或手柄 `LB+Back` 打开）；未安装时后台注册自动无害跳过，不构成强制依赖。

面板在任意模式下均可预先修改并自动保存全部 9 项公开 INI 选项：`enabled`、三选一启动模式（映射 `title_screen_only` / `title_only_hub`）、`save_slot`、`quest_id`、`arena_equip_select`、`rehook_on_return`、`dx11_fast` 与 `dx12_fast`。启动模式三选一具体映射为：

- `title_screen_only=0, title_only_hub=1`：自动进入集会（默认）。
- `title_screen_only=0, title_only_hub=0`：自动进入指定任务 / 斗技。
- `title_screen_only=1, title_only_hub=0`：仅加速标题 / 手动选档。

面板附带当前模式提示与“切为自动进入任务”一键按钮。即使本次启动为 `enabled=0`，也可在面板中重新启用并预改其他选项；本次启动仍不安装任何游戏 hook，也不修改游戏内存。

- **内嵌任务目录**：内嵌由 `quest_ids.csv` 生成的 512 条官方任务目录（`src/quest_catalog.h`），运行时不依赖磁盘 CSV。提供热门快捷按钮、8 个官方分类筛选（大师活动、斗技大会、挑战任务、特别任务、大师自由、下位上位活动、下位上位自由、主线任务）、按中文名 / 英文名 / 数字 ID 的即时搜索、可滚动的人类可读点选列表，以及手动 `quest_id` 输入框。
- **自动写回**：每次修改立即通过临时文件原子替换 `auto_quest_start.ini`，保留原有注释、空行、换行风格与其他分节，并去重同名键。所有修改仅在下次重启游戏后生效，不热更新当前运行中的配置。

### 标题、集会与任务模式

`title_only_hub=1` 会自动选择 `save_slot`，按存档设置正常创建集会，并使用原生据点/集会入口。保留等待缩短、资源提前加载以及场景/制作人员表裁剪；不应用任务重定向，`quest_id` 和 `rehook_on_return` 不控制任务跳转。

自动建房时也会应用该存档的开始区域选项；选择沿用上次区域时交给原生存档区域回退。剧情强制入口和区域解锁检查仍由游戏处理。日志 `hub-area` 记录存档选项、临时目的地与上次区域，该区域修复已通过用户游戏内验证。

自动集会和自动任务模式均启用首次常驻构建预算优化及字形按需生成，无需新增 INI 项。`title_screen_only=1` 不启用这两项优化。包内默认仍为自动集会；要复现自动黑龙任务测试，设置 `title_only_hub=0`。

优先级为 `title_screen_only` → `title_only_hub` → 自动任务模式（含原生斗技/挑战选装流程）。`title_screen_only=1` 或 `title_only_hub=1` 启用时，不会自动进入任务或斗技大会。两者均为 0 时自动进入配置任务。旧 `title_only` 仍作为 `title_screen_only` 缺省值兼容，显式的新键优先。

自动进集会示例：

```ini
title_screen_only=0
title_only_hub=1
```

下表的 `rehook_on_return` 行为适用于 `title_only_hub=0`：

|title_screen_only|rehook_on_return|首次启动|返回标题后手动选档|
|---:|---:|---|---|
|0|1|自动选择配置存档并进入配置任务|使用玩家选中的存档进入配置任务|
|0|0|自动选择配置存档并进入配置任务|恢复原生流程，正常进入该存档的据点/集会区域|
|1|任意|保留完整原生加载与手动选档|原生存档入口，不自动进入任务|

`title_screen_only=1` 优先级更高，只缩短已识别的显示/过渡等待和存档成功后的最短等待，并沿用现有原生 Logo 完成流程跳过开场展示。自动选档、自动建房、任务重定向、资源提前加载和场景/制作人员表裁剪均不启用。真实加载与 I/O 完成条件不会被跳过。此时 `save_slot`、`quest_id` 和 `rehook_on_return` 不替玩家作选择。

`rehook_on_return=0` 不影响首次自动进任务；在下一次进入标题准备阶段恢复原生存档入口。后续由玩家选档，按该存档进度及原生据点/集会逻辑进入游戏，新角色教程等原生规则仍保留。

`rehook_on_return=1` 保留旧版行为：返回标题后不自动选档，但手动选择存档后仍进入 `quest_id` 对应任务。

随包配置默认 `title_screen_only=0`、`title_only_hub=1`，`rehook_on_return=0`；如仍有旧 `title_only`，则用于前者的缺省值。只首次自动进任务可在两个模式均为0时设置 `rehook_on_return=0`；只想快速到标题后手动开始请设 `title_screen_only=1`。修改后重启游戏。

模式开关和存档开始区域修复已通过用户游戏内验证；构建与模式夹具检查补充覆盖配置安全降级、启动回滚、返回标题恢复范围和补丁边界。

有效的 INI 中未填写模式项时，保留兼容旧版的任务模式缺省值；但删除 INI 或缺少 `[auto_quest_start]` 时会安全降级为 `title_screen_only=1`，并非停用。

### 缺失或无效配置的安全降级

- 缺少、无法打开 `auto_quest_start.ini`，或文件中没有 `[auto_quest_start]` 节：插件保持启用，但安全降级为 `title_screen_only=1`（停在手动选档），并在日志中写明原因。
- 自动模式下，`save_slot` 无效或越界（仅允许 `0 / 1 / 2`）、自动任务模式下 `quest_id` 无效或越界（仅允许 `101–67809`），或 `title_only` / `title_screen_only` / `title_only_hub` / `rehook_on_return` 无法解析为整数时，不再静默改选 0 号槽或 66845 黑龙，而是降级为 `title_screen_only=1` 并在日志中写明原因；自动集会、任务重定向与斗技流程同时关闭。
- `quest_id` 在自动集会或仅标题模式下不参与任务跳转，无效值会被忽略并记录日志；`save_slot` 在仅标题模式下也仅记录日志，不触发降级。
- `enabled` 应填写 `0` 或 `1`；空值或无法解析为整数的非法值会直接停用插件（不安装 hook、不修改游戏内存），并在日志中说明原因。
- `arena_equip_select` 非法时回退 `auto`；`dx11_fast` 或 `dx12_fast` 非法时分别停用对应加速，不触发手动选档降级。

### enabled：总开关

- `enabled=1`：启用 mod；自动进入集会还是任务由下述模式开关决定。
- `enabled=0`：停用整个 mod，不安装 hook、不修改游戏内存，也不会跳过开场。若安装了可选的 `mhw_overlay.dll`，仍可在面板中将其改回 `1`，并在下次重启后重新启用。
- `enabled` 写入空值或无法解析为整数的非法值（如 `abc`）时直接安全停用，并在日志中说明原因。

修改总开关后同样需要重启游戏。

### save_slot：选择哪个存档

- `save_slot=0`：第一个存档位。
- `save_slot=1`：第二个存档位。
- `save_slot=2`：第三个存档位。

这里从 **0** 开始编号，不是从 1 开始。只会使用指定槽位；如果指定槽位为空，不会自动切换到其他存档。请填写 0、1 或 2；自动模式下无效或越界会按上文安全降级为 `title_screen_only=1`，不会静默改选 0 号槽。仅标题模式下该值会被忽略并记录日志。

### quest_id：启动后进入哪个任务

填写任务的数字 ID，而不是任务名称。默认 `quest_id=66845` 对应“传说中的黑龙”（Fade to Black）。

请在仓库根目录的 `quest_ids.csv` 中查找任务名称，并把对应的“任务ID”填入此处。任务表仅供查询，不随安装 zip 分发，也不需要放进插件目录。安装可选的 `mhw_overlay.dll` 时，也可直接在面板内嵌目录中搜索并点选，运行时不依赖该 CSV 文件。

`quest_id` 必须是 `101–67809` 范围内的整数。自动任务模式中无效或越界会安全降级为 `title_screen_only=1` 并记录原因，不会静默改用 `66845`；在自动集会或仅标题模式下不参与任务跳转，无效值会被忽略并记录日志。

例如：使用第二个存档，启动后进入黑龙任务：

```ini
[auto_quest_start]
enabled=1
title_screen_only=0
title_only_hub=0
save_slot=1
quest_id=66845
```

请选择该角色能够正常承接的任务。任务 ID 数值通过检查不代表任务一定存在或角色已经满足接取条件；不要随意填写数字。

### dx11_fast 与 dx12_fast：实验性图形 API 加速开关

- `dx11_fast=1`（默认）：在 DX11 模式下启用实验性启动加速（后台异步 + 按需编译着色器、按需创建 `ID3D11Predicate` 查询池、跳过无效 DX12 PSO 缓存读取）。设为 `0` 时不安装任何 DX11 加速 hook。
  - **加载时机说明**：MHW 在完成 DX11 设备与启动期着色器初始化之后才动态加载 `dinput8.dll`。若仅安装 Stracker's Loader，`dx11_fast` 会在着色器已构建完毕后安装（自动无害跳过，无副作用）；若同时安装了会在进程启动期提前预加载 `dinput8.dll` 的加载器（如 SharpPluginLoader `winmm.dll` 并配置 `"PreloadDLLs": ["dinput8.dll"]`），则可完整拦截并加速 DX11 启动期着色器与查询池创建。
- `dx12_fast=1`（默认）：在 DX12 模式下启用实验性加载加速（使用 64MB `ID3D12Heap` Placed Resource 池化分配默认堆纹理与缓冲区，减少驱动内核分配开销）。仅安装 Stracker's Loader 即可完整生效；设为 `0` 时不安装任何 DX12 加速 hook。

由于这两项图形底层优化处于早期阶段，如遇驱动兼容或画面/显存异常，可单独设为 `0` 并重启游戏以回退至原版图形资源路径。非法值只会停用对应加速并记录日志，不影响其余配置解析。`title_screen_only=1` 时两者均不启用。

### 原生斗技 / 挑战任务选装

> 仅在自动任务模式（`title_screen_only=0` 且 `title_only_hub=0`）下生效；启动阶段共享全部跳过等待、预加载、字体/存档/DX11/DX12 加速。本插件只调用游戏原生斗技/挑战任务选装流程，不注入或修改任何装备、防具/武器幻化、染色、道具栏或快捷轮盘。旧版自定义斗技装备功能已彻底移除：`arena_equip_file`、`arena_dump_sets` 与 `arena_equip_example.ini` 已不再是配置项或仓库文件，也不会读取自定义套装或导出任何配装文件。

- **`arena_equip_select`**（默认 `auto`）：
  - `auto`：当 `quest_id` 为斗技大会任务（`3000–4999`）或挑战任务（`63000–63999`）时，启动后先进入集会区域（若存档开始区域既非星辰集会 `0x12E` 也非月辰集会 `0x132`，则临时路由到星辰集会 `0x12E`）并打开游戏原生 `uGUIArenaCounter` 装备选择界面；玩家在原生界面选择任务自带预设并确认后，由游戏原生流程出发，装备备份与还原也由游戏原生机制处理。普通任务保持一步直进。
  - `always`：对所有任务都尝试进入集会并打开原生装备选择界面；若该任务没有原版斗技套装（0 组），插件会记录日志并直接出发，不弹出选择界面。
  - `never`：不进入原生选装流程，直接出发。
  - `arena_equip_select` 写入无法识别的值时回退 `auto` 并记录日志。
  - 若玩家取消或关闭原生装备选择界面，插件记录日志并停留在集会，不自动出发。
  - **返回标题行为**：斗技选装流程只使用其所需的启动位点；返回标题时仅恢复本插件实际修改过的位点，不会检查或覆盖其他 Mod 对未改位点的修改，也不会因 `rehook_on_return=1` 再次重定向到任务。

### 集会与 IN-Q

集会设置沿用该存档中保存的设置，包括隐私偏好；请在游戏内修改并正常保存，无需在此 INI 中添加集会字段。

IN-Q 使用它自己的配置。本 mod 的公开配置共 9 项：`enabled`、`title_screen_only`、`title_only_hub`、`rehook_on_return`、`save_slot`、`quest_id`、`dx11_fast`、`dx12_fast`、`arena_equip_select`；旧版 `title_only` 仅作为 `title_screen_only` 的兼容缺省值，不计入这 9 项。无需额外添加 IN-Q 相关配置项。

### 常见问题

**改了配置没有变化？** 确认已经退出并重新启动游戏，改的是游戏插件目录里的配置，而不是下载目录中的副本；确认文件名没有变成 `auto_quest_start.ini.txt`。

**配置缺失或写错为什么停在标题？** 插件会按上文安全降级为 `title_screen_only=1`，停在手动选档而不是自动选槽或进任务；具体原因写在 DLL 旁的 `auto_quest_start.log`。

**选了第二个存档却不对？** 第二个存档对应 `save_slot=1`；第三个对应 `save_slot=2`。

**想临时恢复正常启动？** 将 `enabled` 改为 `0`，保存并重启游戏。不要通过删除配置文件来停用：缺失 INI 会保持启用，但安全降级为 `title_screen_only=1` 停在手动选档并记录原因。

---

## English

### Configuration file

Edit `nativePC/plugins/auto_quest_start.ini` inside your game directory, next to the mod DLL. The mod is named **Castle Schrade Launcher**, but the configuration file must still be named `auto_quest_start.ini`.

Close the game, edit the file with a text editor, save it, and restart the game. Configuration changes are not applied live.

### Default configuration

```ini
[auto_quest_start]
enabled=1
title_screen_only=0
title_only_hub=1
rehook_on_return=0
save_slot=0
quest_id=66845
dx11_fast=1
dx12_fast=1
arena_equip_select=auto
```

Keep the section name `[auto_quest_start]` and the setting names unchanged. Edit only the values after `=`. Lines beginning with `;` are comments. Save as UTF-8 and make sure the filename does not end in `.ini.txt`.

### Optional `mhw_overlay.dll` panel

`mhw_overlay.dll` integration is fully optional. When installed, the plugin registers a `Launcher` tab in the unified overlay (opened by default with `F10` or gamepad `LB+Back`); when it is absent, background registration harmlessly skips, with no mandatory dependency.

In any mode, the panel can pre-edit and automatically save all nine public INI options: `enabled`, a three-way startup-mode selector mapped to `title_screen_only` / `title_only_hub`, `save_slot`, `quest_id`, `arena_equip_select`, `rehook_on_return`, `dx11_fast`, and `dx12_fast`. The three startup-mode choices map as follows:

- `title_screen_only=0, title_only_hub=1`: Auto Hub (default).
- `title_screen_only=0, title_only_hub=0`: Auto Quest / Arena.
- `title_screen_only=1, title_only_hub=0`: Title-Only acceleration / manual save selection.

The panel includes current-mode guidance and a one-click **Switch to Auto Quest** button. Even when the current launch started with `enabled=0`, you can re-enable the plugin and pre-edit other options in the panel; that launch still installs no game hooks and modifies no game memory.

- **Embedded quest catalog**: The panel embeds all 512 official quests in `src/quest_catalog.h` (generated from `quest_ids.csv`), with no runtime dependency on a CSV on disk. It provides popular quick-pick buttons, eight official category filters (`大师活动` Master Rank Events, `斗技大会` Arena, `挑战任务` Challenge Quests, `特别任务` Special Assignments, `大师自由` Master Rank Optional, `下位上位活动` Low/High Rank Events, `下位上位自由` Low/High Rank Optional, `主线任务` Assigned), instant search by Chinese name, English name, or numeric ID, a scrollable human-readable selection list, and a manual `quest_id` input field.
- **Automatic writeback**: Every edit immediately writes a temporary file and atomically replaces `auto_quest_start.ini`, preserving existing comments, blank lines, newline style, and other sections while deduplicating repeated keys. All changes take effect only after the next game restart and are not hot-reloaded into the running configuration.

### Startup modes & precedence (`title_screen_only > title_only_hub > quest/arena`)

The shipped defaults are `title_screen_only=0`, `title_only_hub=1`, and `rehook_on_return=0`. The old `title_only` key is a fallback for `title_screen_only`; an explicit new key wins.

- `title_screen_only=0, title_only_hub=1` automatically selects the configured save and creates its saved session, then uses native hub/progression entry (using the save's start-area preference). Prefetching and resource trimming stay enabled. Quest redirection and Arena equip flow are disabled, including on return to title. `title_screen_only=1` has higher priority.

- `title_screen_only=1` shortens known fixed waits and retains the native Logo-completion skip. Native resource loading, manual save selection and native game entry are preserved. Automatic save/session actions, quest redirection, Arena equip flow, prefetching and resource trimming are disabled. This mode overrides `rehook_on_return`; it does not use `save_slot` or `quest_id` to choose for the player.
- `title_screen_only=0, title_only_hub=0, rehook_on_return=0` keeps the first automatic quest/Arena startup, then restores native save-entry instructions on the next title visit. Later manual save selections follow the selected character's normal hub/progression rules.
- `title_screen_only=0, title_only_hub=0, rehook_on_return=1` keeps the previous behavior for normal direct-quest entry (later manual save selections redirect to `quest_id`). Note: when the native Arena selection flow is active, returning to title restores only the patch sites this plugin actually modified and does not re-redirect to the quest.

Real asynchronous readiness and I/O completion remain native. Restart after edits. The removed custom-Arena keys are no longer read; the public configuration consists of nine settings, with legacy `title_only` accepted only as a fallback for `title_screen_only`. Mode switches and saved start-location routing have been verified in-game; build and fixture checks cover configuration fallback, startup rollback, return-title scope, native Arena flow, and patch boundaries.

### Safe fallback for missing or invalid configuration

- A missing or unreadable `auto_quest_start.ini`, or a file without the `[auto_quest_start]` section, keeps the plugin enabled but safely falls back to `title_screen_only=1` (manual save selection) and logs the reason.
- In automatic modes, an invalid or out-of-range `save_slot` (only `0 / 1 / 2` are allowed), an invalid or out-of-range `quest_id` in automatic quest mode (only `101–67809` is allowed), or a non-integer `title_only` / `title_screen_only` / `title_only_hub` / `rehook_on_return` no longer silently chooses slot 0 or quest `66845`; the plugin falls back to `title_screen_only=1`, logs the reason, and disables automatic hub entry, redirection, and the Arena flow.
- `quest_id` is ignored and logged when it is not used by automatic quest entry (native hub or title-screen-only modes); an invalid `save_slot` is likewise only logged in title-screen-only mode.
- `enabled` should be `0` or `1`; an empty value or non-integer invalid value directly disables the plugin (no hooks and no memory changes) and logs the reason.
- An invalid `arena_equip_select` falls back to `auto`; an invalid `dx11_fast` or `dx12_fast` disables only that acceleration and does not trigger manual-save fallback.

### enabled — Master switch

- `1`: Enable the mod; the mode switches determine whether startup enters the hub or a quest.
- `0`: Disable the entire mod, including splash-screen skipping, hooks, and memory changes. With the optional `mhw_overlay.dll` panel installed, you can still re-enable it there; the new value takes effect after the next restart.
- An empty or non-integer invalid value (for example `abc`) safely disables the plugin and logs the reason.

Restart the game after changing this setting.

### save_slot — Save selection

- `0`: First save slot.
- `1`: Second save slot.
- `2`: Third save slot.

Slot numbering starts at **0**. The mod uses only the selected slot; an empty slot does not trigger automatic selection of another character. Use `0`, `1`, or `2`; an invalid or out-of-range value triggers the safe fallback to `title_screen_only=1` in automatic modes instead of silently choosing slot 0. It is ignored and logged in title-screen-only mode.

### quest_id — Quest selection

Enter the numeric quest ID, not its name. The default, `66845`, is **Fade to Black**.

Look up your quest in the repository's `quest_ids.csv` and copy its ID into this setting. The CSV is a reference list (not packaged in the installable plugin zip) and does not need to be installed in the plugins folder. With the optional `mhw_overlay.dll` panel installed, you can also search and select directly from its embedded catalog, which has no runtime dependency on the CSV file.

`quest_id` must be an integer in the `101–67809` range. An invalid or out-of-range value in automatic quest mode safely falls back to `title_screen_only=1` and logs the reason instead of silently using `66845`. It is ignored and logged when automatic quest entry is not active (native hub or title-screen-only modes).

Example: use the second save slot and enter Fade to Black:

```ini
[auto_quest_start]
enabled=1
title_screen_only=0
title_only_hub=0
save_slot=1
quest_id=66845
```

Choose a quest that your character can normally accept. A numeric ID passing validation does not guarantee that the quest exists or that the character meets its requirements.

### dx11_fast and dx12_fast — Experimental graphics API accelerations

- `dx11_fast=1` (default): Enables experimental DX11 startup acceleration (background + on-demand shader compilation, lazy `ID3D11Predicate` pool, and skipping unused DX12 PSO cache loads). Setting `0` skips installing all DX11 acceleration hooks.
  - **Load-order note**: MHW initializes DX11 and compiles `ShaderPackage` *before* dynamically calling `LoadLibrary("dinput8.dll")`. With Stracker's Loader (`dinput8.dll`) alone, `dx11_fast` arrives after early DX11 shader compilation has already finished (acting as a harmless no-op). When `dinput8.dll` is preloaded at process start (for example, when SharpPluginLoader `winmm.dll` is installed with `"PreloadDLLs": ["dinput8.dll"]`), `dx11_fast` intercepts early DX11 init in time.
- `dx12_fast=1` (default): Enables experimental DX12 loading acceleration (64 MB `ID3D12Heap` placed-resource sub-allocators for default-heap textures and buffers). Works out of the box with Stracker's Loader alone; setting `0` skips installing all DX12 acceleration hooks.

Because these low-level graphics optimizations are experimental, set either option to `0` and restart the game if you encounter any driver compatibility, rendering, or VRAM issues. An invalid value disables only that optimization and is logged without affecting other settings. Neither option is active when `title_screen_only=1`.

### Native Arena / Challenge selection

> Active only in automatic quest mode (`title_screen_only=0` and `title_only_hub=0`). Shares all startup timer skips, prefetching, font/save/DX11/DX12 accelerations with hub and direct-quest modes. This plugin only invokes the game's native Arena/Challenge selection flow and never injects or modifies equipment, armor/weapon layered appearance, pigments, item bar order, or radial menus. The former custom-Arena feature has been removed: `arena_equip_file`, `arena_dump_sets`, and `arena_equip_example.ini` are no longer settings or repository files, and no custom sets are read or equipment dumps exported.

- **`arena_equip_select`** (default `auto`):
  - `auto`: For Arena (`3000–4999`) / Challenge (`63000–63999`) quests, enters the Gathering Hub (routing other start preferences to Astera Hub `0x12E`) and opens the native `uGUIArenaCounter` selector; the player chooses a game-provided preset and confirms, then departs through the native flow. Equipment backup and restoration also follow native game behavior. Normal quests use direct entry.
  - `always`: Attempts the native selector for every quest; if a quest has 0 vanilla Arena sets, the plugin logs and departs directly without opening the selector.
  - `never`: Skips the native selection flow and departs directly.
  - An unrecognized `arena_equip_select` value falls back to `auto` and is logged.
  - If the player cancels or closes the native selector, the plugin logs it and remains in the Gathering Hub without departing.
  - **Return-to-title behavior**: The Arena flow uses only the startup sites it needs. Returning to title restores only the sites this plugin actually modified; it does not inspect or overwrite changes other mods made to sites this plugin did not modify, and `rehook_on_return=1` does not redirect from this flow to the quest.

### Session settings and IN-Q

Gathering-session settings, including privacy preferences, are inherited from the selected save. Change and save those settings in the game; do not add session fields to this INI.

IN-Q keeps its own configuration. No additional IN-Q settings are required in this mod's INI. The public configuration consists of nine settings: `enabled`, `title_screen_only`, `title_only_hub`, `rehook_on_return`, `save_slot`, `quest_id`, `dx11_fast`, `dx12_fast`, and `arena_equip_select`. Legacy `title_only` is accepted only as a fallback default for `title_screen_only` and is not counted among those nine settings.

### Troubleshooting

If a change has no effect, restart the game, verify that you edited the installed configuration rather than a downloaded copy, and check that the filename is not `auto_quest_start.ini.txt`.

If the plugin stops at the title screen because configuration is missing or invalid, it has safely fallen back to `title_screen_only=1` for manual save selection; the reason is written to `auto_quest_start.log` next to the DLL.

To temporarily restore normal startup, set `enabled=0`, save, and restart. Do not delete the configuration to disable the mod: a missing INI keeps the plugin enabled but safely falls back to `title_screen_only=1` for manual save selection and logs the reason.
