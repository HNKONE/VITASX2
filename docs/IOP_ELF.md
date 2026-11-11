# Static IOP ELF lab in 0.29.0

The overloads load_elf(IopCpu&, bytes, error) and load_elf_file(IopCpu&, path,
error) load standalone IOP programs. The existing EE loader is unchanged.
This is a strict bare-metal subset, not an IRX linker, OS or PS2 BIOS loader.

## Selected input

- ELF32 little-endian System V/version 1, EM_MIPS=8, ET_EXEC=2.
- MIPS-I flags: ABI unspecified or O32, optional NOREORDER. Only e_flags bits
  0x1001 are allowed. PIC/CPIC, R5900/other ISA/ABI/ASE and unknown bits reject.
- File size 52 bytes..4 MiB; 1..128 32-byte program headers beyond the 52-byte
  ELF header, with complete table/data spans and overflow-safe bounds.
- Every nonempty PT_LOAD must fit one main IOP RAM bank. Physical mirrors and
  KSEG aliases are accepted; local page, ROM and MMIO are not ELF destinations.
- PT_LOAD p_filesz <= p_memsz, p_flags within R/W/X bits, power-of-two alignment
  and address/offset congruence. Entry is aligned with four file-backed bytes
  in an executable load. Entry in BSS or a short executable tail rejects.
- Segment overlap uses actual 2 MiB backing offsets, including BSS, all four
  physical mirrors and KSEG aliases. Adjacent segments are allowed.
- PT_DYNAMIC, PT_INTERP, PT_SHLIB and PT_TLS reject. Unknown non-load headers
  are ignored; sections/p_paddr are not loaded and no relocations are applied.

Permissions validate entry/segment metadata; they do not add runtime memory
protection to this lab. GP metadata, arguments, stack allocation and OS startup
are not supplied: guest code must initialize GP/SP and use supported CPU forms.
A valid container does not imply every guest opcode/device will be supported.
IRX-specific containers, imports, relocations and module startup remain absent.

All validation precedes mutation. A rejected image preserves CPU/registers,
main/local RAM, installed ROM, INTC, SIF attachment and peer words/queue.
Success clears ROM and resets the IOP core/main/local RAM/INTC, copies segment
bytes and leaves BSS zero. Reset retains SIF ownership/peer state as before;
a retained pending bridge request follows the existing next-step policy.
Source vectors/files are copied; later source edits cannot modify guest RAM.
File errors/null paths/oversized or incomplete reads preserve the same state.

## Original example and controls

make_iop_elf.py creates a 516-byte file independently matched by the native
fixture. Code loads argument 12345678 from a second data segment, reads zero
BSS into a0, increments the argument, saves it on the local stack, reads its
high halfword and writes the result to BSS. BREAK finishes after ten guest
instructions. Expected PC=00010024, v0=12345679, v1=1234, a0=0, SP=1f800ff0;
RAM 200=12345678, 204=12345679, 208/20c=0, local 1f800fec=12345679.

Vita DOWN verifies app0:iop_smoke.elf with IOP ELF SMOKE PASS. RIGHT runs
ux0:data/VITASX2/iop.elf on a fresh IOP without SIF, leaving EE's session alone.
SELECT cancels; execution has a one-million-step-attempt ceiling and diagnostic
exception stop. The R switch applies only to the external EE ELF. For an
optional RIGHT check, copy the generated example to that path. A generic ELF
run reports IOP ELF STOP, not the bundled verifier's PASS claim.

Host examples:

```sh
python3 tools/make_iop_elf.py build-host/iop_smoke.elf
build-host/vitasx2_host --iop-elf-check build-host/iop_smoke.elf
build-host/vitasx2_host --iop-elf path/to/program.elf
```

24 parser/memory groups bring IOP to 168; 12 native file cases and five CLI
cases cover filesystem rejection, fixture equality, ownership and a bounded
infinite guest loop. After the GIF/GS additions CTest has 47 cases; EE=370, SIF=64 and GIF=104
remain separate.
ASan/UBSan are enabled in host CI. The generator and independent C++ fixture
are compared byte for byte in the file suite.

MIPS flag definitions were checked in the primary [glibc elf.h](https://github.com/bminor/glibc/blob/master/elf/elf.h)
(EF_MIPS_NOREORDER/ABI_O32/ARCH/MACH/ASE). Loader policy and program are original;
no new upstream PCSX2 function or proprietary firmware is imported.
