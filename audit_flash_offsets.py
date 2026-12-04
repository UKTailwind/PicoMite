#!/usr/bin/env python3
"""Audit PicoMite map files after all-variant builds. Read-only, Python stdlib.

Usage: python audit_flash_offsets.py [build-root] [headroom-kib]
Default build-root: merge-v8/build; default headroom: 16 KiB.
Both successful and failed linker maps are processed. No flash layout is edited.
"""
import csv
import re
import sys
from pathlib import Path

root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('merge-v8/build')
reserve_kib = int(sys.argv[2]) if len(sys.argv) > 2 else 16
if reserve_kib < 0:
    raise SystemExit('headroom must be >= 0')
FLASH_BASE = 0x10000000
STEP = 16 * 1024
end_re = re.compile(r'^\s*(0x[0-9a-fA-F]+)\s+PROVIDE\s*\(__flash_binary_end\s*=\s*\.\)')
assert_re = re.compile(r'^\s*0x([0-9a-fA-F]+)\s+ASSERT\s*\(\(__flash_binary_end <=')
heap_re = re.compile(r'^\.heap\s+(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)')

def roundup(x, step):
    return (x + step - 1) // step * step

def parse_map(path):
    end = status = heap = None
    with path.open('r', encoding='utf-8', errors='replace') as f:
        for line in f:
            m = end_re.match(line)
            if m: end = int(m.group(1), 16)
            m = assert_re.match(line)
            if m: status = 'PASS' if int(m.group(1), 16) == 1 else 'FAIL'
            m = heap_re.match(line)
            if m: heap = (int(m.group(1),16), int(m.group(2),16))
    return end, status, heap

def get_variant(map_path):
    cache = map_path.parent / 'CMakeCache.txt'
    if cache.is_file():
        compile_variant = None
        vga_bits = None
        for line in cache.read_text(encoding='utf-8',errors='replace').splitlines():
            if line.startswith('COMPILE:'):
                compile_variant = line.partition('=')[2].strip()
            elif line.startswith('M2P2_VGA_BITS:'):
                vga_bits = line.partition('=')[2].strip()
        if compile_variant == 'M2P2VGA' and vga_bits == '4':
            return 'M2P2VGA4'
        if compile_variant:
            return compile_variant
    return map_path.parent.name

files = sorted(root.rglob('PicoMite.elf.map')) if root.exists() else []
if not files:
    raise SystemExit(f'No PicoMite.elf.map files under {root}')
results=[]
for path in files:
    end,status,heap = parse_map(path)
    if end is None or not (FLASH_BASE <= end < FLASH_BASE+16*1024*1024):
        results.append(dict(variant=get_variant(path), status='NO_END', map=str(path)))
        continue
    used=end-FLASH_BASE
    minimum=roundup(used,STEP)
    proposed=roundup(used+reserve_kib*1024,STEP)
    results.append(dict(variant=get_variant(path),status=status or 'UNKNOWN',
        end_hex=f'0x{end:08X}',used_bytes=used,used_kib=f'{used/1024:.2f}',
        minimum_kib=minimum//1024,proposed_kib=proposed//1024,
        headroom_bytes=proposed-used,map=str(path),
        heap_start_hex=f'0x{heap[0]:08X}' if heap else '',
        heap_bytes=heap[1] if heap else ''))

fields=['variant','status','end_hex','used_bytes','used_kib','minimum_kib','proposed_kib','headroom_bytes','heap_start_hex','heap_bytes','map']
report=root/'flash-offset-audit.csv'
with report.open('w',encoding='utf-8-sig',newline='') as out:
    w=csv.DictWriter(out,fieldnames=fields);w.writeheader();w.writerows(results)
print(f'FLASH size audit; required spare: {reserve_kib} KiB, 16 KiB offset alignment')
print(f'{"variant":20} {"link":7} {"used KiB":>9} {"minimum":>9} {"proposed":>9} {"spare KiB":>9}')
for r in results:
    if 'used_bytes' not in r:
        print(f'{r["variant"]:20} {r["status"]:7} - missing __flash_binary_end')
        continue
    print(f'{r["variant"]:20} {r["status"]:7} {r["used_kib"]:>9} {r["minimum_kib"]:>9} {r["proposed_kib"]:>9} {r["headroom_bytes"]/1024:>9.2f}')
print(f'CSV: {report}')
print('WARNING: proposed values are firmware-only. Before editing configuration.h,')
print('         also check all program/slot/stream regions fit in the platform flash map.')
