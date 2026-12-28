This is a native Relocatable Assembler and runs on the TMS99105 SBC.  It loads at 0x1000 and the R99 object is produced by default.   The production of the Assembly Listing is optional.

<p align="center">
  <img src="R99.png" alt="R99 Image" width="600">
</p>

## R99.EXE: a paged EXE with OVL99 overlays

R99 is built as `R99.EXE`, like SMALLC99, LINK99 and FileEdit, instead of the flat
`R99.COM`. The command line and the `.R99` it writes are unchanged. **ERA an old
`R99.COM` on the SBC**: the shell would run it in place of `R99.EXE`.

- **Symbol table:** 409 entries, up from 300, on pages of its own at >C000–>DFFF, so
  the heap keeps the resident memory. A module from about 6K of code (SMALLC99's
  `LINK99.A99`, which ran out at 300) now assembles.
- **Free memory:** "Available memory" rose from 3,172 to 4,444 bytes. File
  buffers (548 bytes each) and the external-reference chains (4 bytes per
  reference) come from it.
- **Speed:** about 1% more instructions than R99.COM (118 test files in
  `sbcemu`).
- **Same output:** built with the old 300-entry table, R99.EXE writes byte-identical
  `.R99` files to R99.COM for all 116 test files that R99.COM assembles correctly. With
  409 entries the symbol records come out in a different order, so the files differ
  byte for byte but decode to the same content (checked with DREL).

### Memory

| Address | Contents |
|---|---|
| >1000–>7FFF | Resident: `main()`, `asmline()`, the character reader, the tables, listing output, I/O, OVL99 glue; then the heap |
| >8000–>BFFF | **HOT** (8/2 9/2 A/2 B/2): what every line needs: the item scanner, lines, opcodes and symbols, the listing line, expressions, object output |
| >8000–>AFFF | **COLD** (8/3 9/3 A/3): the command line, statistics and symbol listing, `fopen`/`fclose`, `INCL`, the module header and symbol records |
| >C000–>DFFF | **SYM** (C/2 D/1): the symbol table, mapped once at start-up (a guest: no code) |

- `OVLMAP.TXT` declares the overlays, and `link99 -Y` builds the table and thunks.
- `symmap()` (`src/R99OVL.A99`) maps SYM and then HOT before anything else runs.
  HOT then owns the window for the whole run, so a call into it takes OVCALL's fast path.
- A COLD call maps HOT back when it returns.
- **Pages are per segment:** 8/2 and C/2 are different RAM. D pages 2–11 are the shell's
  internal commands (DIR to COPY) and are never touched; D page 1 is the
  shell's spare page for a `.COM` run, unused while an EXE runs.

### Source layout

| Folder | Contents |
|---|---|
| `src/` | Resident modules: `R99.c` (`main`), `R99GET.c`, `R99ASMLN.c`, `R99TBLS.c`, `R99PUT.c`, `mess.c`, `R99data.c`, and the OVL99 glue `OVLMGR.A99`, `OVCALL.A99`, `R99OVL.A99` |
| `src/overlays/` | One file per 4K page: `OVL_TOK`, `OVL_LINE`, `OVL_EVAL`, `OVL_REL` (HOT); `OVL_START`, `OVL_INC` (COLD); the SYM markers `OVL_SYMC`, `OVL_SYMD` |
| `lib/` | The I/O runtime. The build writes `OVL_IO.C` (COLD) as `IOOPEN.C` with its `AORG` in front |

- **Rules for overlay modules:**
  - they hold no data: overlay data would not be there when another overlay is mapped
    (`nxref` moved to `R99data.c`);
  - a library routine called only from overlays has to be referenced from resident code,
    or link99 places it above the window (`toupper`, in `R99OVL.A99`).
- **Moved functions:** each function's code is unchanged. Only these moved:
  - `markerr` and `wipeout` to `mess.c`;
  - the end of `main()` into `finish()` (`OVL_START.c`);
  - the rest of `R99SYMB.c`, `R99EVAL.c` and `R99REL.c`, and parts of `R99GET.c`,
    `R99PUT.c` and `R99.c`, into the overlay pages.
- **Use-factor fix:** the "Symbol table use factor" sum is done in two steps, so
  `100 * free` no longer overflows with more than 327 entries.

### Building

- **Windows:** `make_R99_SBC.ps1`. It needs link99 3.10.3 or later
  (`toolchain\link99.exe` is now the 3.10.3 from `link99\tools\`). After linking it checks:
  - the overlay table (SYM ID 1, HOT ID 2, COLD ID 3, and their pages);
  - that each overlay module fits its 4K page.
- **Linux (for checking):** `tools/build_r99.sh -b HOSTBIN` repeats the same steps with the
  host `smallcp`, `r99` and `link99` built by SmallC99's `tools/build_smallc99.sh`. It reads
  `make_R99_SBC.ps1`'s module lists, so the two stay in step.

### `EXT`, `ENT` and `WORD` checks

- **`WORD` of an external symbol** now records the reference at the word itself
  (`EXT foo` / `W1: WORD foo` / `WORD 1,foo`). It used to be one word early, so the
  linker patched the word before and the `WORD` stayed 0. Instruction operands
  (`B @foo`, `LI R1,foo`) were always right.
- **`ENT` of a name no label defines** is a `U` error. It used to export the name
  silently with the value 0.
- **A name that is both `EXT` and `ENT`** is an `M` error, in either order. It used to
  get a garbage reference chain. FileEdit's `OVL_VIEW.C` declared `extern vfind();` and
  then defined `vfind()`; the `extern` line is removed.
- **`ENT` of an `EQU` constant** exports the constant as it is (an absolute entry).
  It used to give a false `M` on the `EQU` line, and the entry was exported as
  relocatable, so the linker added the module base to it. An `EQU` of a label
  (`R EQU lab`) stays relocatable. It needs SBC LINK99 from this change or the
  Windows link99 3.10.5: older linkers get the value wrong.
