#!/usr/bin/env python3
"""Verify the vendored, unmodified SoftFloat subset without network access."""
import hashlib
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1] / 'third_party/softfloat'
manifest = json.loads((root / 'upstream.json').read_text())
for entry in manifest['files']:
    data = (root / entry['path']).read_bytes()
    digest = hashlib.sha1(b'blob ' + str(len(data)).encode() + b'\0' + data).hexdigest()
    if digest != entry['git_blob']:
        raise SystemExit('SoftFloat upstream hash mismatch: ' + entry['path'])
print(f"Verified {len(manifest['files'])} SoftFloat files from {manifest['revision']}")
