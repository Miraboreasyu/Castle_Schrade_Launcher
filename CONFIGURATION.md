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
arena_equip_file=
arena_dump_sets=0
```

请保留 `[auto_quest_start]` 分节名称和各配置项的英文拼写，只修改等号右侧的值。以 `;` 开头的行是说明注释，不影响设置。建议用 UTF-8 保存，避免误存为 `.ini.txt`。

### 标题、集会与任务模式

`title_only_hub=1` 会自动选择 `save_slot`，按存档设置正常创建集会，并使用原生据点/集会入口。保留等待缩短、资源提前加载以及场景/制作人员表裁剪；不应用任务重定向，`quest_id` 和 `rehook_on_return` 不控制任务跳转。

自动建房时也会应用该存档的开始区域选项；选择沿用上次区域时交给原生存档区域回退。剧情强制入口和区域解锁检查仍由游戏处理。日志 `hub-area` 记录存档选项、临时目的地与上次区域，该区域修复已通过用户游戏内验证。

自动集会和自动任务模式均启用首次常驻构建预算优化及字形按需生成，无需新增 INI 项。`title_screen_only=1` 不启用这两项优化。包内默认仍为自动集会；要复现自动黑龙任务测试，设置 `title_only_hub=0`。

优先级为 `title_screen_only` → `title_only_hub` → 自动任务模式（含斗技大会选装流程）。`title_screen_only=1` 或 `title_only_hub=1` 启用时，不会自动进入任务或斗技大会。两者均为 0 时自动进入配置任务。旧 `title_only` 仍作为 `title_screen_only` 缺省值兼容，显式的新键优先。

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

模式开关和存档开始区域修复已通过用户游戏内验证；构建与模式夹具检查补充覆盖配置和补丁边界。

未填写模式项时，保留兼容旧版的任务模式缺省值；删除 INI 不等于停用。

### enabled：总开关

- `enabled=1`：启用 mod，包括跳过开场 Splash Screen、自动选择存档并进入指定任务。
- `enabled=0`：停用整个 mod，不执行上述功能。此时也不会跳过开场。

修改总开关后同样需要重启游戏。

### save_slot：选择哪个存档

- `save_slot=0`：第一个存档位。
- `save_slot=1`：第二个存档位。
- `save_slot=2`：第三个存档位。

这里从 **0** 开始编号，不是从 1 开始。只会使用指定槽位；如果指定槽位为空，不会自动切换到其他存档。请填写 0、1 或 2，其他数值会回退到 0。

### quest_id：启动后进入哪个任务

填写任务的数字 ID，而不是任务名称。默认 `quest_id=66845` 对应“传说中的黑龙”（Fade to Black）。

请在仓库根目录的 `quest_ids.csv` 中查找任务名称，并把对应的“任务ID”填入此处。任务表仅供查询，不随安装 zip 分发，也不需要放进插件目录。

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

由于这两项图形底层优化处于早期阶段，如遇驱动兼容或画面/显存异常，可单独设为 `0` 并重启游戏以回退至原版图形资源路径。`title_screen_only=1` 时两者均不启用。

### 斗技大会装备选择与自定义套装

> 仅在自动任务模式（`title_screen_only=0` 且 `title_only_hub=0`）下生效；启动阶段共享全部跳过等待、预加载、字体/存档/DX11/DX12 加速。

- **`arena_equip_select`**（默认 `auto`）：
  - `auto`：当 `quest_id` 为斗技大会任务（`3000–4999`）或挑战任务（`63000–63999`），或配置了 `arena_equip_file` 时，启动后先进入集会区域（若存档开始区域既非星辰集会 `0x12E` 也非月辰集会 `0x132`，则自动路由到星辰集会 `0x12E`）并自动弹出游戏原生装备选择画面（`uGUIArenaCounter`），确认套装后再进入任务（原装备与道具袋由游戏原生机制自动备份，任务结束后自动还原）；普通任务保持一步直进。
  - `always`：强制所有任务走装备选择流程（非斗技任务需配合 `arena_equip_file` 提供自定义套装；若任务无原版套装且未提供有效自定义文件，将记录日志并直接进入任务）。
  - `never`：关闭装备选择画面，保持直接穿玩家当前装备进入任务的行为。
  - **返回标题行为**：斗技选装流程仅对 `kDlcInitCall` 打补丁而不修改单阶段任务跳转，因此返回标题时自动恢复原生流程，不会因 `rehook_on_return=1` 再次重定向。
- **`arena_dump_sets`**（默认 `0`）：设为 `1` 时，打开装备选择画面前自动在插件目录导出两份模板文件：`arena_equip_dump.ini`（任务原版套装，当任务存在 `rAcEquip` 时生成）与 `arena_player_equip_dump.ini`（玩家当前配装 + 全部非空装备登录组合，上限 64 组 + 道具登录组合 `1..80` 编号对照表）。
- **`arena_equip_file`**（默认留空）：指定自定义套装 INI 文件路径（相对路径基于插件目录，如 `arena_equip_file=arena_equip_custom.ini`；完整字段示例参见仓库内 `arena_equip_example.ini`）。
  - `[arena_equip]` 节配置 `set_count=1..64`（若省略或为 `0` 则按连续 `[set_0]`.. 自动推断；`1..4` 自动隐藏空槽；`6..64` 每页 5 组，键盘 `←`/`→` 或手柄十字键 `←`/`→` / `LT`/`RT` 翻页，受 `uGUIArenaCounter` 顶层焦点门控）。
  - `[set_N]` 底板与同步支持：`base_player=current`、`base_loadout=<1..224>`、`base_item_loadout=<1..80>`、`base_set=<0-based>` / `base_quest=<ID>`，以及 `wp_type`/`wp_id`（切换武器类型会清除继承的武器专属扩展）、`bowgun_mods`、`head..charm`、`armor_levels`、`mantle1/2(_upgraded)`、`*_decos`、`kinsect_id`/`kinsect_level`、`special_upgrades`、`aug_*`、`layered`、`armor_pigments`、`layered_pigments`、`weapon_layered`、`pendant`、`custom_upgrades`、`safi_awakenings`、`items`/`ammo`（含 `player`）、`keep_item_bar`/`keep_radial`、`item_bar_loadout`、`radial_loadout`（离开斗技流程自动还原染色与轮盘）。

### 集会与 IN-Q

集会设置沿用该存档中保存的设置，包括隐私偏好；请在游戏内修改并正常保存，无需在此 INI 中添加集会字段。

IN-Q 使用它自己的配置。本 mod 的公开配置共十一项，无需额外添加 IN-Q 相关配置项。

### 常见问题

**改了配置没有变化？** 确认已经退出并重新启动游戏，改的是游戏插件目录里的配置，而不是下载目录中的副本；确认文件名没有变成 `auto_quest_start.ini.txt`。

**选了第二个存档却不对？** 第二个存档对应 `save_slot=1`；第三个对应 `save_slot=2`。

**想临时恢复正常启动？** 将 `enabled` 改为 `0`，保存并重启游戏。不要删除配置文件来停用，因为缺省总开关是启用。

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
arena_equip_file=
arena_dump_sets=0
```

Keep the section name `[auto_quest_start]` and the setting names unchanged. Edit only the values after `=`. Lines beginning with `;` are comments. Save as UTF-8 and make sure the filename does not end in `.ini.txt`.

### Startup modes & precedence (`title_screen_only > title_only_hub > quest/arena`)

The shipped defaults are `title_screen_only=0`, `title_only_hub=1`, and `rehook_on_return=0`. The old `title_only` key is a fallback for `title_screen_only`; an explicit new key wins.

- `title_screen_only=0, title_only_hub=1` automatically selects the configured save and creates its saved session, then uses native hub/progression entry (using the save's start-area preference). Prefetching and resource trimming stay enabled. Quest redirection and Arena equip flow are disabled, including on return to title. `title_screen_only=1` has higher priority.

- `title_screen_only=1` shortens known fixed waits and retains the native Logo-completion skip. Native resource loading, manual save selection and native game entry are preserved. Automatic save/session actions, quest redirection, Arena equip flow, prefetching and resource trimming are disabled. This mode overrides `rehook_on_return`; it does not use `save_slot` or `quest_id` to choose for the player.
- `title_screen_only=0, title_only_hub=0, rehook_on_return=0` keeps the first automatic quest/Arena startup, then restores native save-entry instructions on the next title visit. Later manual save selections follow the selected character's normal hub/progression rules.
- `title_screen_only=0, title_only_hub=0, rehook_on_return=1` keeps the previous behavior for normal direct-quest entry (later manual save selections redirect to `quest_id`). Note: when the Arena equipment-selection flow is active, returning to title restores `kDlcInitCall` cleanly and does not re-redirect to the quest.

Real asynchronous readiness and I/O completion remain native. Restart after edits. Existing custom configurations can add the two keys without replacing save_slot or quest_id. Mode switches and saved start-location routing have been verified in-game by the user; build and fixture checks cover configuration and patch boundaries.

### enabled — Master switch

- `1`: Enable the mod, including splash-screen skipping, automatic save selection, and automatic quest entry.
- `0`: Disable the entire mod, including splash-screen skipping.

Restart the game after changing this setting.

### save_slot — Save selection

- `0`: First save slot.
- `1`: Second save slot.
- `2`: Third save slot.

Slot numbering starts at **0**. The mod uses only the selected slot; an empty slot does not trigger automatic selection of another character. Use 0, 1, or 2; other values fall back to slot 0.

### quest_id — Quest selection

Enter the numeric quest ID, not its name. The default, `66845`, is **Fade to Black**.

Look up your quest in the repository's `quest_ids.csv` and copy its ID into this setting. The CSV is a reference list (not packaged in the installable plugin zip) and does not need to be installed in the plugins folder.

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

Because these low-level graphics optimizations are experimental, set either option to `0` and restart the game if you encounter any driver compatibility, rendering, or VRAM issues. Neither option is active when `title_screen_only=1`.

### Arena equipment selection & custom preset sets

> Active only in automatic quest mode (`title_screen_only=0` and `title_only_hub=0`). Shares all startup timer skips, prefetching, font/save/DX11/DX12 accelerations with hub and direct-quest modes.

- **`arena_equip_select`** (default `auto`):
  - `auto`: For Arena (`3000–4999`) / Challenge (`63000–63999`) quests, or when `arena_equip_file` is set, enters the Gathering Hub (redirecting non-Hub start preferences to Astera Hub `0x12E`) and opens the native `uGUIArenaCounter` equipment selector before departing.
  - `always`: Always open the equipment selector (non-Arena quests require `arena_equip_file`; if a quest has 0 presets and no valid custom file, the plugin logs and departs directly without opening the UI).
  - `never`: Disable Arena equipment selection and keep direct quest entry.
- **`arena_dump_sets`** (default `0`): Set to `1` to export `arena_equip_dump.ini` (quest vanilla presets, when present) and `arena_player_equip_dump.ini` (live equipped gear + all populated Equipment Loadouts up to 64 sets + Item Loadout `1..80` reference list).
- **`arena_equip_file`** (default empty): Path to a custom preset INI (relative paths resolve next to the DLL; see `arena_equip_example.ini` in the repository).
  - `[arena_equip]`: `set_count=1..64` (inferred from contiguous `[set_0]..` when `0`/omitted; `1..4` hides empty slots; `6..64` paginates 5/page via keyboard `Left`/`Right` or gamepad `D-Pad Left/Right` / `LT`/`RT`, gated on top-level `uGUIArenaCounter` focus).
  - `[set_N]` bases & overrides: `base_player=current`, `base_loadout=1..224`, `base_item_loadout=1..80`, `base_set`/`base_quest`, plus `wp_type`/`wp_id` (changing `wp_type` clears inherited weapon-specific extras), `bowgun_mods`, `head..charm`, `armor_levels`, `mantle1/2(_upgraded)`, `*_decos`, `kinsect_id`/`kinsect_level`, `special_upgrades`, `aug_*`, `layered`, `armor_pigments`, `layered_pigments`, `weapon_layered`, `pendant`, `custom_upgrades`, `safi_awakenings`, `items`/`ammo` (including `player`), `keep_item_bar`/`keep_radial`, `item_bar_loadout`, and `radial_loadout` (pigments and radial menu are restored automatically on Arena exit).

### Session settings and IN-Q

Gathering-session settings, including privacy preferences, are inherited from the selected save. Change and save those settings in the game; do not add session fields to this INI.

IN-Q keeps its own configuration. No additional IN-Q settings are required in this mod's INI. The public configuration consists of eleven options.

### Troubleshooting

If a change has no effect, restart the game, verify that you edited the installed configuration rather than a downloaded copy, and check that the filename is not `auto_quest_start.ini.txt`.

To temporarily restore normal startup, set `enabled=0`, save, and restart. Do not delete the configuration to disable the mod: the default master-switch value is enabled.
