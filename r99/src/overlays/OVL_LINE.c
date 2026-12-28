#asm
	AORG 09000H
#endasm

/*
** OVL_LINE.c -- HOT overlay, >9000: lines, opcodes and symbols
**
** getlin(), flushlin(), source_rewind(), getopcod() and bbsearch() from
** R99GET.c; the symbol table routines from R99SYMB.c (wipeout() stays
** resident, in mess.c); lineout() from R99PUT.c.
*/

#include "R99CFG.h"
#include "R99gbl.h"
#include "R99Ext.h"
#include "fcntl.h"



/* Function to get an opcode from the present source line and return
 its value and attributes.  The function returns -1 if no opcode was
 on the line, 0 if the opcode was not in the opcode table, and 1
 otherwise.  If the opcode was on the line, but not in the table, the
 error is marked up.
 */

getopcod(value, attrib)
unsigned *value;
char *attrib;
{
	char c, dxop[2 * SYMLEN], temp[SYMLEN + 1];

	switch (getchr(&c, SKIP)) {
	case ALPHA:
		backchr;
		getname(temp);
		if (bbsearch(temp, value, attrib, 0, numopcs(), getopc))
			return 1;
		else {
			strcpy(dxop, temp);
			strcat(dxop, PADDING);
			if (slookup(dxop)) {
				markerr('O');
				return 0;
			}

			*value = sympoint->symvalu; /* DXOP's value */
			*attrib = 0x01; /* uses format 1 */
			return 1;
		}

	default:
		markerr('S');
		return -1;

	case END_LIN:
		return 0;

	}
}

/*
 Function to look up an item in a fixed table by binary search.  The function
 returns 1 if the item was found, 0 if not.  name points to the name to be
 looked up (null terminated).  value and attrib catch two bytes of parameters
 attached to the item if the item is found.  high and low are for the benefit of
 the recursion.  For the first call use the number of items in the table for
 high and 0 for low.  table is a pointer to a function to get an item from the
 appropriate table.  Note that in the comparison, lower case is converted to
 upper case.
 */

bbsearch(name, value, attrib, low, high, table)
char *name;
unsigned *value;
unsigned *attrib;
int low;
int high;
int (*table)();
{
	char temp[5];
	char *pntr1, *pntr2;
	int t, check;
	if (low > high)
		return 0;
	check = low + ((high - low) >> 1);
	table(check, temp, value, attrib);
	pntr1 = temp;
	pntr2 = name;
	while ((t = toupper(*pntr2++) - *pntr1) == 0 && *pntr1++ != '\0')
		;
	if (t == 0)
		return 1;
	if (t > 0)
		return bbsearch(name, value, attrib, check + 1, high, table);
	return bbsearch(name, value, attrib, low, check - 1, table);
}

/*
 Function to get a new line of source text from the disk.  Returns 0
 if EOF encountered, 1 otherwise.
 */

getlin()
{
	char c;
	int count;

	while (TRUE) {
		linptr = linbuf;
		count = 0;
		backflg = FALSE;
		while (movchr(&c)) {
			if (c == '\n') {
				*linptr++ = c;
				*linptr = '\0';
				linptr = linbuf;
				return 1;
			}
			if (count < LINLEN - 2)
				*linptr++ = c;
			count++;
		}

		/* EOF on an INCLUDE returns to the including file. */
		if (!pop_source())
			return 0;
	}
}
/*
 Function to flush rest of line - called after assembly is complete for a
 particular line, for example multiple comment fields on the same line
 */

flushlin()
{
	char c;
	int count;
	linptr = linbuf;
	count = 0;
	backflg = FALSE;
	while (movchr(&c)) {
		if (c == '\n') {
			*linptr++ = c;
			*linptr = '\0';
			linptr = linbuf;
			return 1;
		}
		if (count < LINLEN)
			*linptr++ = c;
		count++;
	}

	return 0;
}

/*
 Function to rewind the source file.

 The historical port implemented this by closing and reopening the source.
 That coupled the assembler to the old non-standard fclose() return contract
 and needlessly discarded I/O state.  IOLIB99 now provides lseek(), so keep
 the source unit open and reposition it directly.
 */
source_rewind() {
	close_includes();
	if (lseek(sorbuf.fd, 0, 0) < 0) /* SEEK_SET */
		wipeout("\nCan't rewind source.\n");
}

/*
 * Look up SYMBOL in the hashed symbol table.
 *
 * Returns:
 *   1  symbol not found and table full
 *   0  symbol found; sympoint points at it
 *  -1  symbol not found; sympoint points at the free slot
 */
slookup(symbol)
char *symbol;
{
    int h;
    int n;

    h = hash(symbol);
    n = 0;

    while (n < SYMBOLS) {
        sympoint = symtbl + h;

        if ((sympoint->symname[0] & 0x7f) == '\0')
            return -1;

        if (symcmp(symbol, sympoint->symname) == 0)
            return 0;

        h = h + 1;
        if (h == SYMBOLS)
            h = 0;

        n = n + 1;
    }

    return 1;
}

/* Return the hash-table index for a fixed-width symbol name. */
hash(symbol)
char *symbol;
{
    int i;
    unsigned j;
    unsigned tsymbr;
    unsigned tsymbl;

    j = 0;
    for (i = 0; i < (SYMLEN / 2); i++) {
        tsymbl = (*symbol++ & 0x7f) << 7;
        tsymbr = (*symbol++ & 0x7f) << 1;
        j += tsymbl + tsymbr;
    }

    /*  smallcp has no unsigned divide: % compiles to the SIGNED _ccdiv,
        so a 16-bit j with bit 15 set returns a NEGATIVE index and slookup
        then walks memory below symtbl.  j passes 32767 for almost every
        symbol (eight blank pairs alone come to 33280), so clear the sign
        bit before the modulo.  */
    j &= 0x7fff;

    return j % SYMBOLS;
}

/*
 * Count the symbol table entries.  If FLAG is zero (SORT), compact the
 * occupied entries at the start of symtbl and sort them by symbol name.
 */
sortsym(flag)
unsigned char flag;
{
    int n;
    int i;
    int t;
    struct symbtbl *tptr;

    n = 0;
    i = 0;
    t = sizeof(struct symbtbl);

    sympoint = symtbl;

    /*
     * Do NOT write this as:
     *
     *     for (tptr = symtbl; tptr < symend; tptr++)
     *
     * Small-C/Plus 1.06a miscompiles post-increment of a LOCAL struct
     * pointer when the pointed-to object is larger than one byte.  For
     * this 20-byte structure it stores (tptr + 20) through tptr instead
     * of storing it back into the local tptr variable.  The loop then
     * never advances and corrupts the symbol table until the machine
     * faults.
     *
     * Recompute the pointer from an integer slot index instead.
     */
    while (i < SYMBOLS) {
        tptr = symtbl + i;

        if ((tptr->symname[0] & 0x7f) != '\0') {
            if (!flag) {
                if (sympoint != tptr)
                    memcpy(sympoint, tptr, t);
                sympoint = sympoint + 1;
            }
            n = n + 1;
        }

        i = i + 1;
    }

    return n;
}

/* Compare the fixed-width symbol names, ignoring the high bit. */
symcmp(sym1, sym2)
char *sym1;
char *sym2;
{
    int i;
    int t;

    t = 0;
    for (i = 0; i < SYMLEN; i++) {
        t = ((*sym1++ & 0x7f) - (*sym2++ & 0x7f));
        if (t != 0)
            break;
    }

    return t;
}

/* Add SYMBOL if it is not already in the table. */
addsym(symbol)
char *symbol;
{
    int t;

    if (lstbuf.fd == CONO)	/*  diagnostic: -LX only  */
        puts3("ADDSYM: [", symbol, "]\n");

    t = slookup(symbol);
    if (t > 0)
        wipeout("\nSymbol Table Overflow.\n");

    if (t != 0) {
        memcpy(sympoint->symname, symbol, SYMLEN);
        sympoint->symvalu = 0;
        sympoint->symflg = 0;

        if (entflg)
            sympoint->symflg |= ENTBIT;
        if (extflg)
            sympoint->symflg |= EXTBIT;

        /* All symbols begin relocatable; pseudo-ops/instructions may clear it. */
        sympoint->symflg |= RELBIT;
    }

    return t;
}

/*
 Function to form the list output line and put it to
 the list device.  Routine also puts the line to the
 console in the event of an error.
 */
lineout() {
	char tbuf[25], *tptr, *bptr, conbuf[LINLEN];
	int count, test;

	/*  No listing file and no error on this line: this function can
	    produce no output at all, so skip the formatting entirely.
	    Without this, every line pays two memsets and a hex format
	    pass whose results are then discarded.  */
	if (lstbuf.fd == NOFILE && errcode == ' ')
		return;

	memset(tbuf, ' ', 24);
	tbuf[24] = '\0';
	memset(conbuf, '\0', LINLEN);
	tptr = tbuf;
	*tptr++ = errcode;
	tptr++;
	if (hexflg != NOCODE)
		tptr = puthex4(address, tptr);
	else
		tptr += 4;
	tptr += 3;

	/*
	 * BSS uses hexflg == FLUSH and nbytes as the amount by which the
	 * relocatable location counter advances.  Those bytes do not exist
	 * in binbuf, so listing them would read beyond the encoding buffer.
	 */
	if (hexflg == FLUSH) {
		putlin(tbuf, &lstbuf);
		putlin(linbuf, &lstbuf);

		if (lstbuf.fd != CONO && errcode != ' ') {
			strcat(conbuf, tbuf);
			strcat(conbuf, linbuf);
			putls(conbuf);
		}
		return;
	}

	count = 0;
	bptr = binbuf;
	while (TRUE) {
		test = nbytes;
		if ((count == nbytes) || (count != 0) && (count % 4 == 0)) {
			putlin(tbuf, &lstbuf);
			if (count > 4)
				putchr('\n', &lstbuf);
			else
				putlin(linbuf, &lstbuf);
			if (lstbuf.fd != CONO && errcode != ' ') {
				strcat(conbuf, tbuf);
				if (count >= 5)
					putchar('\n');
				else {
					linbuf[28] = '\n';
					linbuf[29] = '\0';
					strcat(conbuf, linbuf);
				}
				putls(conbuf);
			}
			tptr = tbuf + 2;
			tptr = puthex4(address, tptr);
			memset(tptr, ' ', 14);
			tptr += 3;
		}
		if (count == nbytes)
			return;
		count++;
		address++;
		tptr = puthex2(*bptr++, tptr);
		if (count % 2 == 0)
			tptr++;
	}
}
