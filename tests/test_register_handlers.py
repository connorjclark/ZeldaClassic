# Checks that the engine handles every ZASM register that ZScript can read or
# write.
#
# The compiler writes a register name (ZScript::VarToString in
# src/parser/ByteCode.cpp) into the ZASM, and the ZASM parser turns it back
# into a number with `variable_list` (src/zq/ffasm.cpp). The engine reads that
# register in get_register_slow and writes it in set_register_slow
# (src/zc/ffscript.cpp). If those have no case for it, the read or write does
# nothing at all, as npcdata->SetSizeFlag() did before it was removed. A
# register handled only in run_script's command switch counts as unhandled:
# scripts never reach it there.
#
# The symbol tables (src/parser/symbols) say which registers scripts use: a
# "get" entry reads its register, a "set" entry not marked FL_RDONLY writes it,
# and so does every OSetRegister in a function's code.
#
# This reads the source files, so it needs no build.

import re
import unittest

from pathlib import Path

root_dir = Path(__file__).parent.parent

# Registers known not to be handled. Remove one from here when it's fixed.
KNOWN_UNHANDLED = {
    'get': {
        'IDATAWEAPZOFS': 'itemdata->WeaponDrawZOffset',
        'LINKOFLIP': 'Hero->GetOriginalFlip()',
    },
    'set': {
        'DMAPMAP': 'Game->DMapMap[] (deprecated)',
        'DMAPOFFSET': 'Game->DMapOffset[] (deprecated)',
        'GAMESTANDALONE': 'Game->Standalone',
        'IDATAWEAPZOFS': 'itemdata->WeaponDrawZOffset',
        'INPUTMOUSEB': 'Hero->InputMouseB',
        'LINKTILEMOD': 'Hero->TileMod',
        'NPCMFLAGS': 'npc->MiscFlags',
        'PUSHBLOCKX': 'Screen->MovingBlockX',
        'PUSHBLOCKY': 'Screen->MovingBlockY',
        'SCREENEFLAGSD': 'Screen->EFlags[] (deprecated)',
        'SCREENFLAGSD': 'Screen->Flags[] (deprecated)',
    },
}

# Scratch registers the compiler uses within a function's code. Their numbers
# are below 8, so set_register/get_register handle them without the slow path.
SCRATCH_REGISTERS = {'INDEX', 'INDEX2', 'EXP1', 'EXP2', 'SFRAME', 'NUL', 'SFTEMP'}


def function_body(src: str, signature: str) -> str:
    start = src.index(signature)
    return src[start : src.index('\n}', start)]


def read_compiler_names() -> dict[str, str]:
    """Maps the compiler's register macros to the names it writes in the ZASM."""
    src = (root_dir / 'src/parser/ByteCode.cpp').read_text()
    body = function_body(src, 'string ZScript::VarToString(int32_t ID)')
    names = {}
    pending = []
    for line in body.splitlines():
        pending += re.findall(r'\bcase\s+(\w+)\s*:', line)
        if m := re.search(r'return\s+"(\w+)"', line):
            for reg in pending:
                names[reg] = m.group(1)
            pending = []
        elif 'return' in line or 'break' in line:
            pending = []
    return names


def read_parser_registers() -> dict[str, str]:
    """Maps the names in the ZASM to the engine's register macros."""
    src = (root_dir / 'src/zq/ffasm.cpp').read_text()
    start = src.index('script_variable variable_list[]')
    body = src[start : src.index('};', start)]
    registers = {}
    for m in re.finditer(r'\{\s*"(\w+)"\s*,\s*([^,]+?)\s*,\s*(\d+)', body):
        # Ranges (like D or GD) are handled before the switch.
        if int(m.group(3)) > 1:
            continue
        registers.setdefault(m.group(1), m.group(2))
    return registers


def read_handled() -> dict[str, set[str]]:
    src = (root_dir / 'src/zc/ffscript.cpp').read_text()
    get_body = function_body(src, 'int32_t get_register_slow(const int32_t arg)')
    set_body = function_body(src, 'void set_register_slow(int32_t arg, int32_t value)')
    return {
        'get': set(re.findall(r'\bcase\s+(\w+)\s*:', get_body)),
        'set': set(re.findall(r'\bcase\s+(\w+)\s*:', set_body)),
    }


def read_used_registers() -> dict[str, dict[str, str]]:
    """Returns the registers ZScript reads and writes, each with where it is used."""
    used = {'get': {}, 'set': {}}
    entry = re.compile(
        r'\s*\{\s*"(\w+)(?:\[\])?"\s*,\s*\w+\s*,\s*\w+\s*,\s*([A-Z_]\w*)\s*,\s*([\w|\s]+?)\s*,'
    )
    set_register = re.compile(
        r'OSetRegister\(new VarArgument\((\w+)\),\s*new VarArgument\((\w+)\)\)'
    )
    for path in sorted((root_dir / 'src/parser/symbols').glob('*.cpp')):
        for i, line in enumerate(path.read_text().splitlines()):
            where = f'{path.name}:{i + 1}'
            if m := entry.match(line):
                name, reg, flags = m.groups()
                if name.startswith('get'):
                    used['get'].setdefault(reg, where)
                elif name.startswith('set') and 'FL_RDONLY' not in flags:
                    used['set'].setdefault(reg, where)
            for m in set_register.finditer(line):
                used['set'].setdefault(m.group(1), where)
                used['get'].setdefault(m.group(2), where)
    return used


class TestRegisterHandlers(unittest.TestCase):

    def setUp(self):
        self.compiler_names = read_compiler_names()
        self.parser_registers = read_parser_registers()
        self.handled = read_handled()
        self.used = read_used_registers()

    def check(self, kind: str):
        checked = 0
        failures = []
        known = KNOWN_UNHANDLED[kind]
        fn = f'{kind}_register_slow'
        for reg, where in sorted(self.used[kind].items()):
            # Only the compiler's register macros: function code also passes
            # C++ variables to VarArgument.
            if reg in SCRATCH_REGISTERS or not reg.isupper():
                continue
            name = self.compiler_names.get(reg, reg)
            engine_reg = self.parser_registers.get(name)
            if engine_reg is None:
                if re.fullmatch(r'(D|A|GD)\d+', name):
                    continue
                failures.append(f'{reg} ({where}): the ZASM parser has no register {name}')
                continue
            checked += 1
            is_handled = engine_reg in self.handled[kind]
            if reg in known:
                if is_handled:
                    failures.append(
                        f'{reg} ({known[reg]}) is handled now: remove it from KNOWN_UNHANDLED'
                    )
            elif not is_handled:
                failures.append(f'{reg} ({where}): no case for {engine_reg} in {fn}')
        for reg in sorted(known.keys() - self.used[kind].keys()):
            failures.append(
                f'{reg} ({known[reg]}) is no longer used: remove it from KNOWN_UNHANDLED'
            )
        # Guards against this test silently checking nothing, should the code it
        # reads change.
        self.assertGreater(checked, 500)
        self.assertEqual(failures, [])

    def test_reads(self):
        self.check('get')

    def test_writes(self):
        self.check('set')


if __name__ == '__main__':
    unittest.main()
