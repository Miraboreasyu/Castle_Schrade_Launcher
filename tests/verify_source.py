"""Static & 15.23 binary regression guards. These complement (not replace) in-game testing."""
from pathlib import Path
import csv
import os
import re

ROOT = Path(__file__).resolve().parents[1]
s_main = (ROOT / 'src/auto_quest_start.cpp').read_text(encoding='utf-8')
s_arena_h = (ROOT / 'src/arena_equip.h').read_text(encoding='utf-8')
s_arena = (ROOT / 'src/arena_equip.cpp').read_text(encoding='utf-8')
s_all = s_main + '\n' + s_arena_h + '\n' + s_arena

for forbidden in ['GetProcAddress', 'BetterINQ_', 'ApplyFood', 'ApplyEquip', 'ApplyItem',
                  'FoodThread', 'BiqLateApplyThread', 'one_phase', 'equip_loadout',
                  'item_store', 'food_enable', 'use_biq', 'XInput']:
    assert forbidden not in s_all, f'Forbidden symbol found: {forbidden}'

ini_keys_int = re.findall(r'IniGet\(ini, "auto_quest_start", "([a-z0-9_]+)"', s_main)
ini_keys_str = re.findall(r'IniGetStr\(ini, "auto_quest_start", "([a-z0-9_]+)"', s_main)
assert ini_keys_int == [
    'enabled', 'title_only', 'title_screen_only', 'title_only_hub',
    'rehook_on_return', 'save_slot', 'quest_id', 'dx11_fast', 'dx12_fast',
    'arena_dump_sets',
], ini_keys_int
assert ini_keys_str == ['arena_equip_select', 'arena_equip_file'], ini_keys_str

ini_file_keys = re.findall(r'^([a-z0-9_]+)\s*=', (ROOT / 'auto_quest_start.ini').read_text(encoding='utf-8-sig'), re.M)
assert ini_file_keys == [
    'enabled', 'title_screen_only', 'title_only_hub', 'rehook_on_return',
    'save_slot', 'quest_id', 'dx11_fast', 'dx12_fast',
    'arena_equip_select', 'arena_equip_file', 'arena_dump_sets',
], ini_file_keys

for required in ['0x25E0D7', '0x1E7E890', '0x25FF03', '0x25FF0D', '0x25FF17',
                 '0x25FD83', '0x18D7130', '0x1B8F190', '0x261180', '0x22AD900',
                 'savedLobbyUi[0x258]', '0x18CA820', '0x0620C30', '0x1B0F5A0',
                 'createHub(net, 1, 0, 0)', 'c->rax = 0x1A',
                 'Wr32(gui + 0x28F0, 5)', 'c->rdx = 0',
                 'hook::InitArena(base, end, 0x4000)',
                 '!c.title_screen_only && !c.title_only_hub']:
    assert required in s_main, f'Missing in auto_quest_start.cpp: {required}'

for required in ['sizeof(CAcEquip) == 0x228', '0x1AC0FC0', '0x255E00', '0x1033180',
                 '0x1035360', '0x10332D0', '0x1035200', '0x1036EE0', '0x1B64980',
                 '0x1B467A0', '0x11373F0', '0x11372F0', '0x1FB7CC0', '0x1ADB2F0',
                 '0x1B5A8A0', '0x1B65870', '0x2495F0', '0x249B70', '0x268CC0',
                 '0x268C30', '0xF51300', '0x5011F00', '0x5012128', '0x1896CB0',
                 '0x1374820', '0x197E860', '0x1374A90', '0x197E8A0', '0x197E690',
                 '0x197E6B0', '0x1671510', '0x1671540', '0x1672C20',
                 '0x1351364', '0x135028F', '0x1036EC9', '0x13676CA', '0x0B1BF70',
                 '0x1672160', '0x1672A50', '0x19A81E0', '0x2041700', '0x1354C40',
                 '0x1354D40', '0x134FA30', '0x13687F0', '0x135D110',
                 '0x135D210']:
    assert required in s_all, f'Missing in arena_equip: {required}'

worker = s_main[s_main.index('DWORD WINAPI Worker'):]
assert worker.index('if (!g_cfg.enabled) return 0;') < worker.index('PatchAll(')
assert worker.index('if (!g_cfg.enabled) return 0;') < worker.index('InstallHookOnce(')

patches = s_main[s_main.index('bool PatchAll('):s_main.index('void ApplyReturnTitlePolicy() {')]
assert patches.index('cfg.title_screen_only') < patches.index('kDlcInitCall')
assert patches.index('if (cfg.title_only_hub || cfg.use_arena_flow) return true;') < patches.index('kOnePhaseJump')

rows = list(csv.reader((ROOT / 'quest_ids.csv').open(encoding='utf-8-sig', newline='')))
assert len(rows) == 513
assert len({row[0] for row in rows[1:]}) == 512

# Verify all expected byte arrays directly against unpacked MHW 15.23 .text if available.
text_bin = Path(os.environ.get('MHW_TEXT_BIN', str(ROOT.parents[1] / 'mhw_semantic/index_final/text_1523.bin')))
binary_checked = 0
if text_bin.is_file():
    blob = text_bin.read_bytes()
    TEXT_RVA = 0x1000
    checks = [
        # (rva, expected_bytes, is_ctx_hook)
        (0x25FF03, bytes([0x75, 0x18]), False),
        (0x25FF0D, bytes([1, 0, 0, 0]), False),
        (0x25FF17, bytes([1, 0, 0, 0]), False),
        (0x25FD83, bytes([0xE8, 0xA8, 0x73, 0x67, 0x01]), False),
        (0x25E0D7, bytes([0x48, 0x89, 0x5C, 0x24, 0x78, 0x48, 0x89, 0x74, 0x24, 0x60]), True),
        (0x1E7E890, bytes([0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20]), True),
        (0x24C740, bytes([0x4C, 0x8B, 0xDC, 0x56, 0x48, 0x81, 0xEC, 0xA0, 0, 0, 0]), True),
        (0x1AC0FC0, bytes([0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20]), True),
        (0x255E00, bytes([0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30]), True),
        (0x1033180, bytes([0x40, 0x56, 0x48, 0x83, 0xEC, 0x30]), True),
        (0x1035360, bytes([0x48, 0x89, 0x6C, 0x24, 0x18, 0x57, 0x48, 0x81, 0xEC, 0xE0, 0x00, 0x00, 0x00]), True),
        (0x10332D0, bytes([0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10]), True),
        (0x1035200, bytes([0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10]), True),
        (0x1036EE0, bytes([0x48, 0x8B, 0xC4, 0x55, 0x53, 0x57, 0x48, 0x8D, 0x68, 0xA1]), True),
        (0x1B64980, bytes([0x40, 0x53, 0x48, 0x83, 0xEC, 0x70, 0x48, 0x8D, 0x4C, 0x24, 0x20]), True),
        (0x1B467A0, bytes([0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10]), True),
        (0x1351364, bytes([0x48, 0x8B, 0xCB, 0x48, 0x83, 0xC4, 0x50]), True),
        (0x135028F, bytes([0x48, 0x8B, 0xCB, 0x48, 0x81, 0xC4, 0xC0, 0x02, 0x00, 0x00]), True),
        (0x1036EC9, bytes([0x48, 0x8B, 0x5C, 0x24, 0x30]), True),
        (0x13676CA, bytes([0x41, 0xC6, 0x86, 0xA0, 0x91, 0x26, 0x00, 0x01]), True),
    ]
    md = None
    try:
        import capstone
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        md.detail = True
    except ImportError:
        pass
    for rva, expected, is_hook in checks:
        off = rva - TEXT_RVA
        actual = blob[off:off + len(expected)]
        assert actual == expected, f'Byte mismatch at RVA 0x{rva:X}: expected {expected.hex()} got {actual.hex()}'
        if is_hook and md is not None:
            insns = list(md.disasm(actual, 0x140000000 + rva))
            assert sum(i.size for i in insns) == len(expected), f'Displaced bytes at 0x{rva:X} split an instruction!'
            for ins in insns:
                for op in ins.operands:
                    assert not (op.type == capstone.x86.X86_OP_MEM and op.mem.base == capstone.x86.X86_REG_RIP), \
                        f'RIP-relative instruction in displaced bytes at 0x{ins.address:X}: {ins.mnemonic} {ins.op_str}'
        binary_checked += 1

print(f'PASS: 11 public settings + legacy alias, title/hub/arena boundaries, native startup + arena hooks verified ({binary_checked} 15.23 .text sites checked), 512 quest IDs.')
