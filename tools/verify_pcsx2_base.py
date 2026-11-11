#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the full, unmodified PCSX2 checkout used by the PCSX2 backend."""
import argparse
import hashlib
import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
LOCK = ROOT / 'ports/pcsx2/upstream.lock.json'

def verify(source=None):
    lock = json.loads(LOCK.read_text())
    source = pathlib.Path(source or ROOT / lock['source_path']).resolve()
    if not (source / 'pcsx2/VMManager.cpp').is_file():
        raise RuntimeError('Full PCSX2 source is missing. Run: git submodule update --init upstream/pcsx2')
    def git(*args):
        return subprocess.check_output(['git','-C',str(source),*args],text=True,stderr=subprocess.STDOUT).strip()
    if pathlib.Path(git('rev-parse','--show-toplevel')).resolve() != source:
        raise RuntimeError('PCSX2 source must be its own pinned Git checkout, not the parent project')
    revision = git('rev-parse','HEAD')
    if revision != lock['revision']:
        raise RuntimeError(f'PCSX2 revision mismatch: {revision}; required {lock["revision"]}')
    if git('status','--porcelain','--untracked-files=normal'):
        raise RuntimeError('PCSX2 source has local changes; use the unmodified pinned dependency')
    for entry in lock['files']:
        path = source / entry['path']
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != entry['sha256']:
            raise RuntimeError('PCSX2 source hash mismatch: ' + entry['path'])
    return {'repository':lock['repository'],'revision':revision,'source':str(source),'checked_files':len(lock['files']),
            'scope':'source integrity only; no emulator build or runtime claim'}

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source',type=pathlib.Path)
    p.add_argument('--json',action='store_true')
    a = p.parse_args()
    try:
        result = verify(a.source)
    except (OSError,RuntimeError,ValueError,subprocess.SubprocessError) as e:
        print('PCSX2 SOURCE REJECTED: '+str(e),file=sys.stderr)
        sys.exit(1)
    if a.json:
        print(json.dumps(result,indent=2))
    else:
        print(f'PCSX2 SOURCE LOCK OK: {result["revision"]}; {result["checked_files"]} source hashes')
        print(result['scope'])
