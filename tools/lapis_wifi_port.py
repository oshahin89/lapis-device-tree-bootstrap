#!/usr/bin/env python3
"""Turn the shim's Wi-Fi bring-up into the XNU driver's bring-up file.

usage: tools/lapis_wifi_port.py SHIM_TWIFI_C FLAGS_TXT OUT_C

SHIM_TWIFI_C and FLAGS_TXT are one shim probe tree (artifacts/.wifi-lps-apply: shim/twifi.c and the SHIM_DEFS
it was built with, the first SCAN_DONE of 2026-12-06). The probe flags are resolved first, as the shim's build did
(checked: the resolved file builds the same shim Image byte for byte), so OUT_C holds only the code that ran. Then,
for device/xnu27-patches/lapis_touch/lapis_wifi.c, which includes OUT_C:

  - every access through a physical address goes through lw_va() (lapis_wifi.c maps the windows: XNU's view of
    memory starts at 0x140000000, so the CONNSYS reservation at 0x85e00000 and the registers are I/O to it);
  - dual_reboot()/dual_power_reboot() stop the bring-up (lw_stop) instead of resetting the phone;
  - the shim's checks of its own environment (MMU off, the LK device tree's reservation) are lw_pool_ok();
  - the scan probe hands over to lapis_wifi.c (lw_ready) once BSS 0 is active: the point just before the probe's
    SCAN_REQ_V2, which from there on is the driver's own, for each scan Darwin asks for;
  - TX ring 0, the data ring, is set up with TX15 (lw_tx0_setup), before the DMA is switched on;
  - pmic_rd()/pmic_wr() are lapis_wifi.c's, which hold lapis_keys.c's lock of the PMIF channel around the shim's;
  - shim_main() is lw_bringup().
"""
import re
import sys


def resolve(src, flags):
    raw = src
    pat = re.compile(r'(#\s*(?:el)?if[^\n]*)\\\n')
    while pat.search(raw):
        raw = pat.sub(lambda m: m.group(1) + ' ', raw)

    def ev(expr):
        e = re.sub(r'/\*.*?\*/', '', expr)
        e = re.sub(r'//.*', '', e).strip()
        names = [a or b for a, b in re.findall(r'defined\s*\(\s*(\w+)\s*\)|defined\s+(\w+)', e)]
        if any(not n.startswith('LAPIS_') for n in names):
            return None
        rest = re.sub(r'defined\s*\(\s*\w+\s*\)|defined\s+\w+', '', e)
        if re.search(r'[A-Za-z0-9_]', rest):
            return None
        py = re.sub(r'defined\s*\(\s*(\w+)\s*\)|defined\s+(\w+)',
                    lambda m: str((m.group(1) or m.group(2)) in flags), e)
        py = py.replace('&&', ' and ').replace('||', ' or ').replace('!', ' not ')
        return eval(py)

    out, stack = [], []

    def active():
        return all(s[1] for s in stack)

    for line in raw.split('\n'):
        m = re.match(r'\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)', line)
        if m:
            d, arg = m.group(1), m.group(2)
            if d in ('ifdef', 'ifndef'):
                n = arg.split()[0]
                if n.startswith('LAPIS_'):
                    v = (n in flags) == (d == 'ifdef')
                    stack.append(['eval', v, v])
                    continue
                stack.append(['keep', True, True])
                if active():
                    out.append(line)
                continue
            if d == 'if':
                v = ev(arg)
                if v is None:
                    stack.append(['keep', True, True])
                    if active():
                        out.append(line)
                else:
                    stack.append(['eval', v, v])
                continue
            top = stack[-1]
            if top[0] == 'keep':
                if d == 'endif':
                    stack.pop()
                if active() or (d == 'endif' and all(s[1] for s in stack)):
                    out.append(line)
                continue
            if d == 'elif':
                v = ev(arg)
                if v is None:
                    sys.exit(f'lapis_wifi_port: cannot resolve #elif{arg}')
                top[1] = (not top[2]) and v
                top[2] = top[2] or v
                continue
            if d == 'else':
                top[1] = not top[2]
                top[2] = True
                continue
            if d == 'endif':
                stack.pop()
                continue
        if active():
            out.append(line)
    return '\n'.join(out)


def wrap_casts(text):
    """(volatile T *)OPERAND -> (volatile T *)lw_va((uintptr_t)(OPERAND)), OPERAND one primary expression."""
    cast = re.compile(r'\((?:const\s+)?volatile\s+(?:const\s+)?u?int(?:8|16|32|64)_t\s*\*\)')
    res, i = [], 0
    while True:
        m = cast.search(text, i)
        if not m:
            res.append(text[i:])
            break
        res.append(text[i:m.end()])
        j = m.end()
        k = j
        while text[k] in ' \t\n':
            k += 1
        start = k
        if text.startswith('(uintptr_t)', k):
            k += len('(uintptr_t)')
            while text[k] in ' \t\n':
                k += 1
        if text[k] == '(':
            depth = 0
            while True:
                c = text[k]
                depth += c == '('
                depth -= c == ')'
                k += 1
                if depth == 0:
                    break
        else:
            mm = re.match(r'[A-Za-z_][A-Za-z0-9_]*(?:\[[^\]]*\]|\.[A-Za-z_][A-Za-z0-9_]*|->[A-Za-z_][A-Za-z0-9_]*)*|0x[0-9a-fA-F]+[uUlL]*', text[k:])
            if not mm:
                sys.exit(f'lapis_wifi_port: cannot parse the operand at: {text[m.start():m.start() + 80]!r}')
            k += mm.end()
        operand = text[start:k]
        res.append(f'lw_va((uintptr_t)({operand}))')
        i = k
    return ''.join(res)


def edit(text, old, new, count=1):
    if text.count(old) != count:
        sys.exit(f'lapis_wifi_port: expected {count} of {old!r}, found {text.count(old)}')
    return text.replace(old, new)


def main():
    src, flags_txt, out = sys.argv[1:4]
    flags = {f[2:].split('=')[0] for f in open(flags_txt).read().split() if f.startswith('-D')}
    # what the shim's build.sh adds for `dual twifi`, and the file's own define
    flags |= {'LAPIS_DUAL', 'LAPIS_DUAL_PROBE', 'LAPIS_WIFI_PLATFORM_CONTROLS'}
    text = resolve(open(src).read(), flags)
    for header in ('console.h', 'pstore.h', 'twifi_dma_fdt.h', 'dual.h'):
        text = edit(text, f'#include "{header}"\n', '')
    text = edit(text, '#include <stdint.h>\n', '')
    text = wrap_casts(text)
    text = edit(text, 'if (sctlr & 5u) {', 'if (0 && sctlr) {\t/* lapis_wifi.c: uncached mappings, not the MMU off */')
    text = edit(text, 'if (!wlan_dma_pool_matches(wlan_handoff_fdt)) {', 'if (!lw_pool_ok()) {')
    # the data ring (TX ring 0) is set up with TX15 and the RX rings, before the DMA is switched on (lw_tx0_setup)
    text = edit(text, '\twrite_control(WFDMA_TX15_PREFETCH, 0x02c00004u);\n',
                '\twrite_control(WFDMA_TX15_PREFETCH, 0x02c00004u);\n\tlw_tx0_setup();\t/* lapis_wifi.c: the data ring */\n')
    anchor = ('wfdma_cap_checkpoint("after BSS activation", WFDMA_BSS_ON_TX + 1u,\n'
              '\t    &next_rx[2], frequency);\n')
    text = edit(text, anchor, anchor + '\tlw_ready(next_rx);\t/* lapis_wifi.c: the radio is the driver\'s from here */\n')
    # the PMIF channel is lapis_keys.c's too: lapis_wifi.c wraps these two in its lock
    text = edit(text, 'static uint32_t pmic_rd(uint32_t sid, uint32_t addr)\n', 'static uint32_t pmic_rd_unlocked(uint32_t sid, uint32_t addr)\n')
    text = edit(text, 'static int pmic_wr(uint32_t sid, uint32_t addr, uint32_t value)\n', 'static int pmic_wr_unlocked(uint32_t sid, uint32_t addr, uint32_t value)\n')
    text = edit(text, 'void shim_main(uint64_t dtb, uint64_t el_mask)', 'static void lw_bringup(uint64_t dtb, uint64_t el_mask)')
    head = ('/*\n * GENERATED by tools/lapis_wifi_port.py from the shim probe that first completed a scan (SCAN_DONE,\n'
            ' * 2026-12-06: artifacts/.wifi-lps-apply). Included by lapis_wifi.c; do not edit, regenerate.\n */\n')
    open(out, 'w').write(head + text.lstrip('\n'))
    print(f'lapis_wifi_port: {out}: {text.count(chr(10))} lines, {text.count("lw_va(")} mapped accesses')


if __name__ == '__main__':
    main()
