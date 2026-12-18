# 虚黑城启动器 / Castle Schrade Launcher (v1.4.0)

MHW: Iceborne **15.23 / Steam build 15539686，Windows x64** 启动加速与原生斗技选装插件。跳过开场展示和已识别的固定等待；支持停在标题、自动进入集会、自动进入指定任务，以及斗技/挑战任务使用游戏原生流程选装后出击。插件不注入或修改任何装备。

## 安装与默认行为

先安装支持 `nativePC/plugins` 的 Stracker's Loader（不随包提供）。退出游戏，把压缩包内的 `nativePC` 文件夹复制到游戏根目录。

默认自动选择第一个存档，沿用该存档的集会设置与开始区域。修改 `nativePC/plugins/auto_quest_start.ini` 后需要重启游戏。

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

|配置|作用|
|---|---|
|`enabled`|`0` 完全停用，不安装 hook 或修改游戏内存；`1` 启用。非整数的非法值也会安全停用并记录日志。|
|`title_screen_only`|`1` 只加速到标题，完整保留资源加载与手动选档，优先级最高。|
|`title_only_hub`|`1` 自动选档并按存档的开始区域设置进入据点/集会；保留预加载和资源裁剪，不进入普通或斗技/挑战任务。|
|`rehook_on_return`|仅直进普通任务模式有效：`0` 返回标题后手动选档正常进入据点/集会；`1` 仍重定向到指定任务。开启 `title_only_hub=1` 或进入斗技选装流程时，返回标题不触发任务重定向。|
|`save_slot`|`0 / 1 / 2` 对应三个存档槽；空槽不会改选其他角色。自动模式下无效或越界会降级为手动选档（见下文）。|
|`quest_id`|仅自动任务模式有效；`66845` 为传说中的黑龙。查阅仓库内 `quest_ids.csv`；无效或越界会降级为手动选档。|
|`dx11_fast`|实验性 DX11 启动加速：`1` 启用后台异步 + 按需编译着色器与延迟创建遮挡查询池（需提前预加载 `dinput8.dll`，如安装了 SharpPluginLoader / `winmm.dll`）；`0` 不安装任何 DX11 加速 hook。非法值会关闭该项并记录日志。|
|`dx12_fast`|实验性 DX12 加载加速：`1` 启用 64MB Placed Heap 纹理与缓冲区子分配器（仅装 Stracker's Loader 即可生效）；`0` 不安装任何 DX12 加速 hook。非法值会关闭该项并记录日志。|
|`arena_equip_select`|仅自动任务模式有效：`auto`（默认，斗技 `3000–4999` / 挑战 `63000–63999` 任务进入集会并打开原生 `uGUIArenaCounter` 装备选择界面）、`always`（所有任务尝试原生选装，任务没有原版套装时直接出发）、`never`（跳过原生选装直接出发）。仅调用游戏原生流程，不注入或修改任何装备、幻化、染色、道具栏或轮盘。|

缺失或无效配置会安全降级：

- 缺少、无法打开 `auto_quest_start.ini`，或文件中没有 `[auto_quest_start]` 节时，插件保持启用但降级为 `title_screen_only=1`（停在手动选档），并在日志中写明原因。
- 自动模式下，`save_slot` 无效或越界（仅允许 `0 / 1 / 2`）、自动任务模式下 `quest_id` 无效或越界（仅允许 `101–67809`），或任一模式开关（含旧版 `title_only`）无法解析为整数时，不再静默改选 0 号槽或 66845 黑龙，而是降级为 `title_screen_only=1` 并记录原因；自动集会、任务重定向与斗技流程同时关闭。`quest_id` 在仅集会或仅标题模式下会被忽略并记录日志。
- `enabled` 写入非整数的非法值时直接停用插件，不安装 hook、不修改游戏内存，并在日志中说明原因。
- `arena_equip_select` 非法时回退 `auto`；`dx11_fast` / `dx12_fast` 非法时各自关闭对应加速，不触发手动选档降级。

## 三种模式

|模式|title_screen_only|title_only_hub|首次启动|
|---|---:|---:|---|
|标题|1|任意|缩短等待、跳过开场展示，手动选档，完整加载|
|集会（默认）|0|1|自动选档、按存档设置建房和进入区域|
|任务|0|0|自动选档、建房并进入 `quest_id` 指定任务|

开始区域使用游戏内保存的选项；选择沿用上次区域时使用原生回退。剧情强制入口与区域解锁规则仍由游戏处理。集会隐私等设置在游戏内修改并保存。

真实资源加载和 I/O 就绪条件仍保留。自动模式提前请求部分启动资源，并裁剪启动标题场景与制作人员表资源；返回标题时恢复需要的原生资源路径。只到标题模式不启用预加载或裁剪。

自动模式还包含多项启动与进入区域加速：提高首次常驻索引构建预算；在 `sMhMain::ctor` 与 `aLogo` 阶段将批量字形预热改为原生按需生成并跳过同语种重复刷新；三槽存档 Blowfish 并行解密与标题无脏字节冗余重写跳过；在空闲窗口提前并行预取本地化常驻资源与通用 `aPlayable`（任务表与 HUD）资源。此外提供两项可通过 INI 独立开关的实验性图形底层加速：`dx12_fast`（64MB `ID3D12Heap` Placed Resource 纹理与缓冲区子分配器，仅装 Stracker's Loader 即可生效）与 `dx11_fast`（后台异步 + 按需编译着色器与按需创建 `ID3D11Predicate` 查询池；由于游戏在初始化 DX11 之后才动态加载 `dinput8.dll`，`dx11_fast` 需配合进程启动期提前预加载 `dinput8.dll` 的环境——例如安装了 SharpPluginLoader `winmm.dll` 并启用 `PreloadDLLs`——才能拦截启动期着色器构建，仅装 Stracker's Loader 时自动无害跳过）。在测试机样本中，完整插件包环境下进入月辰集会（`ready -> stage-init`）中位数：DX12 由 12.73s 降至 11.34s，DX11（含 SPL 预加载）由 18.36s 降至 11.08s；仅安装 Stracker's Loader + 本插件的纯净环境下 DX12 `ready -> stage-init` 为 8.88–9.62s（从 Steam 启动到月辰集会画面淡入完成约 14.76–15.74s）。这些是特定硬件样本对比，不是固定性能保证；若遇驱动兼容或显存异常，可将 `dx11_fast` 或 `dx12_fast` 设为 `0` 回退至原生图形路径。

不要重命名 DLL 或 INI；不要通过删除 INI 停用插件（缺失时会降级为手动选档，仍非停用）。日志位于 DLL 旁的 `auto_quest_start.log`，其中记录配置降级原因，`hub-area` 记录存档开始区域选项。卸载时删除两个插件文件。

## 可选 mhw_overlay.dll 面板

安装 `mhw_overlay.dll` 时，本插件会在统一面板中注册 `Launcher` 分页（默认按 `F10` 或手柄 `LB+Back` 打开）；该接入完全可选，未安装时后台注册自动无害跳过，零强制依赖。

- **全部配置**：面板暴露全部 9 项公开 INI 选项：`enabled`、三选一启动模式（映射 `title_screen_only` / `title_only_hub`）、`save_slot`、`quest_id`、`arena_equip_select`、`rehook_on_return`、`dx11_fast` 与 `dx12_fast`。所有选项在任意模式下均可预先修改；界面附带当前模式提示与“切为自动进入任务”一键按钮。即使本次启动为 `enabled=0`，也可在面板中重新启用并预改其他选项；本次启动仍不安装任何游戏 hook，也不修改游戏内存。
- **内嵌任务目录**：内嵌由 `quest_ids.csv` 生成的 512 条官方任务目录（`src/quest_catalog.h`），不依赖磁盘 CSV。提供热门快捷按钮、8 个官方分类筛选（大师活动、斗技大会、挑战任务、特别任务、大师自由、下位上位活动、下位上位自由、主线任务）、按中文名 / 英文名 / 数字 ID 的即时搜索、可滚动的人类可读点选列表，以及手动 `quest_id` 输入框。
- **自动写回**：每次修改都会立即写入临时文件并原子替换 `auto_quest_start.ini`，保留原有注释、空行、换行风格与其他分节，并对同名键去重。修改仅在下次重启游戏后生效，不热更新当前运行中的配置。

## 验证与兼容性

启动加速、资源裁剪、模式开关与按存档开始区域进入集会已经用户游戏内验证。构建与模式夹具检查补充覆盖配置安全降级、补丁边界、启动回滚、返回标题仅恢复实改位点与原生斗技流程；不表示所有任务和剧情进度组合均已验证。请选用角色可以正常承接的任务。

使用特定版本的内存 hook，不修改磁盘上的游戏程序或直接编辑存档。其他游戏版本或修改相同位置的 mod 可能不兼容；返回标题时只恢复本插件实际改过的位点，不覆盖其他 Mod 的修改。兼容 SharpPluginLoader（自动进集会/任务模式下仍可正常初始化 D3D 面板并呼出 UI）；实验性兼容 MHW DLSS / Frame Generation（`dx12_fast` 改用 `ID3D12Device` 虚表挂钩，不改动游戏纹理/缓冲区构造函数字节）。IN-Q 可选，独立配置；本插件不管理普通任务的装备、道具或猫饭，斗技/挑战任务也仅调用游戏原生选装流程，不注入或修改任何装备、幻化、染色、道具栏或轮盘。

## English (v1.4.0)

Startup acceleration and native Arena/Challenge selection launcher for MHW: Iceborne 15.23 (Steam build 15539686), Windows x64. Install Stracker's Loader first, then copy `nativePC` into the game directory. Restart after editing the INI.

The shipped configuration automatically selects save slot 0 and creates a session using that save's lobby settings and start-location preference. Native story and area-unlock checks remain in control. The public configuration has nine settings: `enabled`, `title_screen_only`, `title_only_hub`, `rehook_on_return`, `save_slot`, `quest_id`, `dx11_fast`, `dx12_fast`, and `arena_equip_select`; legacy `title_only` is accepted only as a fallback for `title_screen_only`.

- **Mode precedence (`title_screen_only > title_only_hub > quest/arena`)**:
  - `title_screen_only=1`: shorten known waits and skip opening presentation, retain full loading and manual save selection. Overrides hub and Arena/quest modes.
  - `title_screen_only=0, title_only_hub=1`: automatic save/session startup into the saved start area, with resource prefetching and trimming (never enters a quest or Arena flow).
  - Both switches `0`: automatic entry into `quest_id`. For normal quests, `rehook_on_return` controls whether later manual save selections redirect to that quest.
- **Native Arena / Challenge selection (`arena_equip_select`)** *(only when `title_screen_only=0` and `title_only_hub=0`)*:
  - `auto` *(default)*: for Arena (`3000–4999`) / Challenge (`63000–63999`) quests, enters the Gathering Hub (routing other start preferences to Astera Hub `0x12E`) and opens the native `uGUIArenaCounter` selector; confirm a game-provided preset to depart. Normal quests use direct entry.
  - `always`: attempts the native selector for every quest; if the quest has no vanilla Arena sets, the plugin logs and departs directly without opening the selector.
  - `never`: skips the native selector and departs directly.
  - This only invokes the game's native selection flow: the plugin does not inject or modify equipment, layered armor, pigments, item bar order, or radial menus. Cancelling the native selector leaves the player in the Gathering Hub.
- **Safe fallback**: a missing or unreadable INI, a missing `[auto_quest_start]` section, or invalid/out-of-range `save_slot`, automatic-quest `quest_id`, or mode-switch integer (including legacy `title_only`) falls back to `title_screen_only=1` (manual save selection) and logs the reason; it never silently chooses slot 0 or quest `66845`. A non-integer `enabled` value disables the plugin; invalid `arena_equip_select` falls back to `auto`; invalid `dx11_fast` or `dx12_fast` disables that individual optimization.
- `enabled=0` disables the entire plugin. `save_slot` is zero-based; empty slots do not fall back to another character.

### Optional `mhw_overlay.dll` panel

When `mhw_overlay.dll` is installed, the plugin registers a `Launcher` tab in the unified overlay (opened by default with `F10` or gamepad `LB+Back`). This integration is completely optional; when `mhw_overlay.dll` is absent, background registration harmlessly skips, with zero mandatory dependencies.

- **All settings**: The panel exposes all nine public INI options: `enabled`, a three-way startup-mode selector mapped to `title_screen_only` / `title_only_hub`, `save_slot`, `quest_id`, `arena_equip_select`, `rehook_on_return`, `dx11_fast`, and `dx12_fast`. Every option can be pre-edited in any mode; the panel includes current-mode guidance and a one-click **Switch to Auto Quest** button. Even when the current launch started with `enabled=0`, you can re-enable the plugin and pre-edit other options in the panel; that launch still installs no game hooks and modifies no game memory.
- **Embedded quest catalog**: The panel embeds all 512 official quests from `quest_ids.csv` via `src/quest_catalog.h`, with no runtime dependency on a disk CSV. It provides popular quick-pick buttons, eight official category filters (`大师活动` Master Rank Events, `斗技大会` Arena, `挑战任务` Challenge Quests, `特别任务` Special Assignments, `大师自由` Master Rank Optional, `下位上位活动` Low/High Rank Events, `下位上位自由` Low/High Rank Optional, `主线任务` Assigned), instant search by Chinese name, English name, or numeric ID, a scrollable human-readable selection list, and a manual `quest_id` input field.
- **Automatic writeback**: Every change immediately writes a temporary file and atomically replaces `auto_quest_start.ini`, preserving existing comments, blank lines, newline style, and other sections while deduplicating repeated keys. Changes take effect only after the next game restart and are never hot-reloaded into the running configuration.

`quest_ids.csv` (512 quests) stays in the repository as a reference file and does not need to be installed (`export_release.py` packages only `nativePC/plugins/auto_quest_start.dll` and `nativePC/plugins/auto_quest_start.ini` into `dist/Castle_Schrade_Launcher-v1.4.0.zip`). Do not rename the DLL or INI. Compatible with SharpPluginLoader (its D3D UI overlay initializes normally even when skipping the Title Screen into Hub/Quest). Experimental compatibility with MHW DLSS / Frame Generation when `dx12_fast=1` (uses an `ID3D12Device` vtable hook without modifying native texture/buffer constructor code bytes). IN-Q is optional and independently configured. The plugin does not manage equipment, items, or meals; for Arena/Challenge quests it only invokes the native selector and never injects or modifies gear, layered armor, pigments, item bar order, or radial menus. Full configuration details are in [CONFIGURATION.md](CONFIGURATION.md).

Automatic modes also accelerate resident-index construction, defer exhaustive glyph prewarming in both `sMhMain::ctor` and `aLogo` (skipping duplicate same-language refreshes), parallelize 3-slot Blowfish save decryption while skipping redundant bit-identical title re-saves, and overlap localized-resident plus universal `aPlayable` (quest table + HUD) prefetches during idle startup windows. Two experimental graphics-API toggles are also included (`dx12_fast` for 64 MB `ID3D12Heap` placed-resource texture and buffer sub-allocators; `dx11_fast` for background/on-demand DX11 shader compilation and lazy `ID3D11Predicate` creation); set either to `0` to skip installing its hooks entirely. Note that MHW initializes DX11 *before* dynamically loading `dinput8.dll`: `dx12_fast` and all shared startup optimizations work with Stracker's Loader alone (`ready -> stage-init` 8.88–9.62s / 14.76–15.74s Steam-launch-to-Hub in clean-install DX12 samples; 11.34s with a full modpack), whereas `dx11_fast`'s pre-logo shader/predicate hooks only intercept early DX11 init when `dinput8.dll` is preloaded at process start (e.g., alongside SharpPluginLoader `winmm.dll` with `PreloadDLLs`, where `ready -> stage-init` dropped from 18.36s to 11.08s; otherwise it is a harmless no-op). Results vary by hardware, and all optimizations are disabled in title-screen-only mode.

## 构建与打包 / Build

Visual Studio 2022 C++ Build Tools / Windows SDK (x64), Python 3.9+。克隆或检出仓库时需包含 `third_party/mhw_hook` 子模块；已有工作副本请先初始化子模块：

```bat
git submodule update --init
build.bat
python tests\verify_source.py
python tests\verify_modes.py
python export_release.py
```

无需 Ghidra、游戏二进制或 IN-Q 源码。`verify_source.py` 校验 9 项公开配置与旧版 `title_only` 兼容、512 条 `quest_ids.csv`，并校验 `src/quest_catalog.h` 与 `quest_ids.csv` 的 512 条任务 ID 一致；在存在 15.23 `.text` 样本时核对 12 处位点字节；`verify_modes.py` 运行离线模式/补丁/DX11/DX12/SPL 通知/原生斗技优先级测试，校验全部 35 个 Hook（30 个启动/图形 Hook + 5 个原生斗技流程 Hook）均可装入 `0x4000` 字节跳板区，并覆盖启动半成功回滚、返回标题仅恢复实改位点（与其他 Mod 共存）、INI 缺失/无效降级，以及 `mhw_overlay` INI 保注释原子写回、同名键去重、非热更新往返与 512 条任务目录回归测试。`export_release.py` 默认清理旧构建产物并执行干净构建，再运行 `verify_source.py` 与 `verify_modes.py` 离线测试（可用 `--skip-build` / `--skip-tests` 显式跳过），随后仅把 `nativePC/plugins/auto_quest_start.dll` 与 `nativePC/plugins/auto_quest_start.ini` 打入 `dist\Castle_Schrade_Launcher-v1.4.0.zip`；`dist/manifest.json` 分开记录 `git_commit`、DLL SHA-256（`build.dll_sha256`）、`offline_tests` 与 `live_regression`（未记录实机回归时为 `pending`）。`quest_ids.csv`、README、配置说明和许可证保留在仓库目录中。实现和调查记录见 [docs/research](docs/research)。

The build requires the `third_party/mhw_hook` submodule: clone with `--recurse-submodules`, or run `git submodule update --init` in an existing checkout. `verify_source.py` also checks that the 512 quest IDs in `src/quest_catalog.h` match `quest_ids.csv`; `verify_modes.py` additionally covers `mhw_overlay` comment-preserving atomic INI writeback, duplicate-key deduplication, non-hot-reload roundtrip, and the embedded 512-quest catalog.

## License and credits

MIT. Hook implementation and quest reference derive from Better-IN-Q (Miraboreasyu/Better-IN-Q on GitHub). Copyright and license notices are retained in [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
