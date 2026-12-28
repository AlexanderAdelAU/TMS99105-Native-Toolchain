/*
 * R99 build-size configuration.
 *
 * SBC native profile.
 *
 * R99.EXE is a paged EXE (OVL99, OVLMAP.TXT): resident code and the heap
 * at >1000-7FFF, code overlays HOT and COLD in the window at >8000-BFFF,
 * and the symbol table on its own pages behind >C000-DFFF (overlay SYM).
 * The XREF accumulator is dynamic: pass 2 allocates one 4-byte node per
 * actual external reference from the heap, so small assemblies do not pay
 * for unused XREF capacity.
 */

#define LINLEN          128	/*  Must be at least 102: the 4-symbols-per-line table
                                dump at the end of main writes 4 * 25 + 2 bytes into
                                linbuf.  At 96 it spilled 6 bytes into binbuf.  */
#define BUFSIZE          16
#define SYMBOLS         409	/*  Symbol-table slots.  slookup() now uses bounded
                                linear probing, so every slot is reachable.
                                At 20 bytes a slot, at most 409 fit in the
                                8K at SYMBASE.  */
#define SYMBASE      0xC000	/*  symtbl: overlay SYM, C/2 and D/1  */
#define INCLUDE_DEPTH     1
