"""Build private copies of direct PPU call chains, leaving both lifts untouched."""
from pathlib import Path
import re
import sys

# Only virtual entries can be intercepted by ppu_register_function. The other
# edges are compiled as direct C++ calls (including EABC's tail trampoline).
COPIES = {
    0: [0x1AB8C, 0x20648, 0x204C0, 0x1EF50],
    4: [0x194D6C, 0x193F50, 0x1B529C],
    5: [0x1B6674],
    6: [0x20CEA4, 0x20C8D8],
    13: [0x47E268],
}
PROBES = [
    0x194D6C, 0x192830, 0x2BE214, 0x1B6674, 0x1B529C, 0x20D6C4,
    0x20CEA4, 0x20C8D8, 0x1A220, 0x1EF50, 0x1EABC, 0x47E268,
    0x47DF28, 0x47E118, 0x46E488, 0x46E2C8, 0x46E7F8, 0x46E638,
    0x46F070, 0x46EEB0, 0x47DF6C, 0x47DFB0,
]
# Never replace the global draw-list insertion function.
ENTRIES = set(PROBES) - {0x2BE214, 0x192830}


def generate(root, us):
    def symbol(va):
        return f"func_{va - (0x70 if us and va >= 0x2B47E0 else 0):08X}"

    table = (root / "ppu_recomp_table.cpp").read_bytes().decode("latin1")
    bodies = {}
    for chunk, targets in COPIES.items():
        source = (root / f"ppu_recomp_{chunk:03}.cpp").read_bytes().decode("latin1").replace("\r\n", "\n")
        if chunk == 0:
            preamble = source[:source.index("void func_00010200(")]
        for va in targets:
            start = source.index(f"void {symbol(va)}(")
            bodies[va] = source[start:source.index("\n}", start) + 2]

    lines = [preamble, '#include "port_region.h"',
             'extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context*));',
             'void manual_probe(ppu_context*, uint32_t, void (*)(ppu_context*));']
    names = {}
    for va in sorted(set(bodies) | set(PROBES)):
        name = symbol(va)
        if f"0x{name[5:]}ULL, {name}," not in table:
            raise ValueError(f"Missing regional entry {name}")
        names[name] = f"probe_{va:X}" if va in PROBES else f"copy_{va:X}"
        lines.append(f"static void {names[name]}(ppu_context*);")
    edges = set()

    def redirect(match):
        name = match[0]
        if name in names:
            edges.add(name)
        return names.get(name, name)

    for va, body in bodies.items():
        tail = body.split("{", 1)[1]
        lines.append(f"static void copy_{va:X}(ppu_context* ctx) {{" +
                     re.sub(r"\bfunc_[0-9A-F]{8}\b", redirect, tail))
    for va in (set(bodies) - ENTRIES) | {0x1B529C, 0x20D6C4, 0x1A220, 0x1EF50, 0x1EABC, 0x2BE214, 0x192830}:
        if symbol(va) not in edges:
            raise ValueError(f"Missing direct edge {symbol(va)}")
    for va in PROBES:
        target = f"copy_{va:X}" if va in bodies else symbol(va)
        lines.append(f"static void probe_{va:X}(ppu_context* ctx) {{ manual_probe(ctx, 0x{va:X}, {target}); }}")
    lines.append("void register_manual_probes() {")
    for va in sorted(ENTRIES):
        lines.append(f"    ppu_register_function(bakugan::port_va(0x{va:X}), probe_{va:X});")
    return "\n".join(lines + ["}", ""])


if __name__ == "__main__":
    Path(sys.argv[2]).write_bytes(generate(Path(sys.argv[1]), sys.argv[3] == "US").encode("latin1"))
