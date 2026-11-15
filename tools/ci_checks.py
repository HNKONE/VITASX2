#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run every configured CTest and require compiled-guest integration coverage."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

p = argparse.ArgumentParser()
p.add_argument('--build', required=True)
p.add_argument('--ctest', default='ctest')
p.add_argument('--profile', required=True)
a = p.parse_args()
build = Path(a.build).resolve()
configured = json.loads(subprocess.check_output([a.ctest, '--test-dir', str(build), '--show-only=json-v1'], text=True))
expected = {t['name'] for t in configured['tests']}
required = {'tlb_random', 'native_tlb', 'scratchpad_mmu', 'ee_mmu', 'tlb_translate', 'tlb_probe', 'process_exit', 'tlb_descriptors', 'idle_clock', 'gs_present', 'gs_upload', 'gs_vram32', 'gs_display', 'gs_crt_syscall', 'gs_imr_syscalls', 'gs_control', 'iop_fileio_rpc', 'idle_dmac_rpc', 'dmac_reset', 'sif_rpc_init', 'ee_ram_aliases', 'sif1_dma', 'cache_hit', 'sif_registers', 'dmac_interrupts', 'sif0_dma', 'branch_link', 'osd_config', 'thread_scheduler', 'semaphores', 'intc_handlers', 'intc12_dispatch', 'syscall_dispatch', 'ee_timers', 'bootstrap_kernel', 'ee_elf_profile', 'qualification_trace', 'compiled_homebrew', 'graphics_elf_file_io', 'ee_selftest', 'iop_selftest', 'sif_selftest', 'gif_selftest', 'gif_dma_selftest'}
if json.loads((Path(__file__).resolve().parents[1]/'ci/candidate.json').read_text())['publish']:
    required.add('sdk_present')
if 'sdk_present' in expected:
    required.update(('sdk_tlb_translate','sdk_tlb_probe','sdk_idle','sdk_tlb','sdk_exit','sdk_lifecycle'))
if not required <= expected:
    raise SystemExit('Required integration tests are not configured: ' + ', '.join(sorted(required-expected)))
with (build/'ctest-results.txt').open('w') as log:
    child = subprocess.Popen([a.ctest, '--test-dir', str(build), '--output-on-failure', '--test-output-size-passed', '1000000', '--test-output-size-failed', '1000000', '--output-junit', 'checks.xml'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for line in child.stdout:
        log.write(line); sys.stdout.write(line); sys.stdout.flush()
    result = child.wait()
root = ET.parse(build/'checks.xml').getroot()
cases = root.findall('.//testcase')
observed = {c.attrib['name'] for c in cases}
failed = [c.attrib['name'] for c in cases if c.find('failure') is not None or c.find('error') is not None]
skipped = [c.attrib['name'] for c in cases if c.find('skipped') is not None]
ok = result == 0 and expected == observed and not failed and not skipped and len(cases) == len(expected)
report = {'profile': a.profile, 'success': ok, 'configured': len(expected), 'executed': len(cases), 'failed': failed, 'skipped': skipped, 'missing': sorted(expected-observed), 'compiled_guest_integration': required <= observed}
(build/'checks.json').write_text(json.dumps(report, indent=2, sort_keys=True)+'\n')
print(json.dumps(report, sort_keys=True))
raise SystemExit(0 if ok else 1)
