# SPDX-License-Identifier: GPL-3.0-or-later
"""Fingerprint EE executable metadata and PT_LOAD bytes, excluding debug paths."""
import hashlib,struct
from pathlib import Path
def image_digest(path):
    data=Path(path).read_bytes();header=struct.unpack_from('<16sHHIIIIIHHHHHH',data)
    ident,kind,machine,version,entry,phoff,_,flags,_,phsize,phnum,*_=header
    assert ident[:7]==b'\x7fELF\x01\x01\x01' and machine==8 and version==1 and phsize==32
    h=hashlib.sha256(struct.pack('<5I',kind,machine,version,entry,flags));loads=[]
    for n in range(phnum):
        p=struct.unpack_from('<8I',data,phoff+n*phsize)
        if p[0]==1:loads.append(p)
    assert loads
    for _,offset,va,pa,filesz,memsz,permissions,alignment in sorted(loads,key=lambda p:p[2]):
        assert filesz<=memsz and offset+filesz<=len(data)
        h.update(struct.pack('<6I',va,pa,filesz,memsz,permissions,alignment));h.update(data[offset:offset+filesz])
    return h.hexdigest()
