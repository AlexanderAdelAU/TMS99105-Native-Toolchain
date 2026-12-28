#asm
	AORG 08000H
#endasm

/*
** OVL_TOK.c -- HOT overlay, >8000: the item scanner (from R99GET.c)
**
** getitem(), getname(), getnum() and _aton() split out of R99GET.c, which
** keeps the per-character routines resident.
*/

#include "R99CFG.h"
#include "R99gbl.h"
#include "R99Ext.h"
#include "fcntl.h"


/*
 Internal function in getnum to convert a character to a digit.  The base
 is passed so that this routine can check for digits larger than the base.
 */

_aton(letter, base)
char letter;
unsigned base;
{
	char n;
	if (letter >= '0' && letter <= '9')
		n = letter - '0';
	else if (letter >= 'A' && letter <= 'F')
		n = letter - ('A' - 10);
	else {
		markerr('E');
		evalerr = TRUE;
		return 0;
	}
	if (n < base)
		return n;
	markerr('D');
	evalerr = TRUE;
	return 0;
}

/*
 Function to get an Intel format number from the present input line.
 value points to the number to be returned, and base points to an
 unsigned short where the base of the number will be saved during internal
 computations.  The function returns a fixed value of 1 and flags errors
 as it goes along.
 */

getnum(number, base)
unsigned *number;
unsigned char *base;
{
	char c1, c2;
	unsigned b;
	/*	return 0xffff; */
	if ((c1 = getchr(&c2, NOSKIP)) != ALPHA && c1 != NUMERIC) {
		backchr;
		return 0xffff;
	}
	if ((b = getnum(number, base)) == 0xffff) {
		*number = 0;
		switch (toupper(c2)) {
		case 'H':
			*base = 16;
			return 1;
		case 'D':
			*base = 10;
			return 1;
		case 'O':
		case 'Q':
			*base = 8;
			return 1;
		case 'B':
			*base = 2;
			return 1;
		default:
			*base = 10;
			b = 1;
		}
	}
	*number += b * _aton(toupper(c2), *base);
	return b * *base;
}

/*
 Function to get an item from the present source line.  Items may be
 looked-up symbols, numeric constants, string constants, operators, etc.
 The function returns the attribute of the item gotten.  value is a
 pointer to where the value of the item will be stored, and quoteflg
 determines whether getitem will look for one- and two-character string
 constants or not.
 */

getitem(value, quoteflg)
unsigned *value;
unsigned char quoteflg;
{
	char c, c1, *tmpptr, tempbuf[2 * SYMLEN];
	unsigned char base, attrib;
	if (backflg) {
		backflg = FALSE;
		*value = oldvalu;
		return oldattr;
	}
	switch ((attrib = getchr(&c, SKIP))) {
	case END_LIN:
	case COMMA:
		return attrib;

	case NUMERIC:
		backchr;
		getnum(value, &base);
		return VALUE;

	case BAS_DES:
		switch (c) {
		case '#':
			base = 16;
			break;

		case '%':
			base = 2;
		}
		*value = 0;
		while ((attrib = getchr(&c, NOSKIP)) == NUMERIC || attrib == ALPHA) {
			*value = *value * base + _aton(toupper(c), base);

		}
		backchr;
		return VALUE;

	case OPERATR:
		switch (c) {
		case '>':
		case '=':
		case '<':
			getchr(&c1, NOSKIP);
			if (c == '>' && c1 == '=')
				c = GRTEQ;
			else if (c == '>' && c1 == '<')
				c = NOTEQ;
			else if (c == '=' && c1 == '>')
				c = GRTEQ;
			else if (c == '=' && c1 == '<')
				c = LESEQ;
			else if (c == '<' && c1 == '>')
				c = GRTEQ;
			else if (c == '<' && c1 == '=')
				c = LESEQ;
			else
				backchr;

		default:
			*value = c;
			return attrib;
		}

	case QUOTE:
		if (quoteflg) {
			*value = c;
			return attrib;
		}
		tmpptr = tempbuf;
		attrib = 0;
		while ((getchr(&c1, NOSKIP), c1) != '\n' && c1 != c)
			if (++attrib <= 2)
				*tmpptr++ = c1;
		if (c1 == '\n' || attrib > 2) {
			if (c1 == '\n')
				backchr;
			evalerr = TRUE;
			markerr('"');
			return VALUE;
		}
		tmpptr = tempbuf;
		for (*value = 0; attrib != 0; attrib--)
			*value = (*value << 8) + *tmpptr++;
		return VALUE;

	case ALPHA:
		backchr;
		getname(tempbuf);
		if ((*value = chkoprat(tempbuf) & 0xff) != NO_OPR)
			return OPERATR;
		strcat(tempbuf, PADDING);
		switch (slookup(tempbuf)) {
		case 0:
			*value = sympoint->symvalu;
			if (pass == 2) {
				if (sympoint->symflg & EXTBIT) {
					/* XREFS: add this location to the EXT symbol's dynamic
					 * reference chain and leave an ABS 0 placeholder.  No in-code chain, and
					 * NO RELBIT - so R99ASMLN emits the operand as ABS and
					 * the linker patches it with the resolved address. */
					xref_add(sympoint, pc + nbytes - 2);
					*value = 0;
				}
				itemflg[0] |= sympoint->symflg; /* assume REL & XXX = REL */
				symptr[0] = sympoint->symname;
				relflg = sympoint->symflg & RELBIT;
			}
			if (sympoint->symname[0] > 0x7f)
				directok = FALSE;
			return VALUE;

		case -1:
			if (extflg == TRUE && pass == 1) {
				if (addsym(tempbuf)) {
					sympoint->symvalu = 0; /* show as last link in chain */
					sympoint->symflg &= EXTBIT; /* Assume not found is external and Relocatable */
					relflg = sympoint->symflg & RELBIT;
					return VALUE;
				}
			} else {
				evalerr = TRUE;
				markerr('U');
				return VALUE;
			}
		}
	}
}

/*
 Function to get a symbol name, opcode, or label from the present source
 line.  The name is returned (null terminated) in buffer.  Names are
 terminated by any non-alphanumeric character.

 Names terminated by '##' are flagged as 'external' symbols and thus
 generate a zero value in the object, and an 'X' indicator in the REL
 file output.
 */
getname(buffer)
char *buffer;
{
	char c, d, count;
	count = 0;
	while ((c = getchr(&d, NOSKIP)) == ALPHA || c == NUMERIC)
		if (++count < SYMLEN)		/*  leave room for the NUL  */
			*buffer++ = d;
	/*  REL99 encodes the symbol length in four bits, so SYMLEN-1 is a
	    hard ceiling for the whole toolchain.  Say so instead of
	    truncating: a name cut here still assembles, and the mismatch
	    only surfaces as an unresolved symbol at link time - which is
	    exactly how _unstage_fcb was lost between two r99 vintages.  */
	if (count >= SYMLEN)
		markerr('L');
	switch (c) {
	case HATCH:
		if ((c = getchr(&d, NOSKIP)) == HATCH)
			extflg = TRUE;
		else
			backchr;
		*buffer = '\0';
		return;

	case COLON:
		if ((c = getchr(&d, NOSKIP)) == COLON)
			entflg = TRUE;
		else
			backchr;
		*buffer = '\0';
		return;

	case QUOTE:  /* Allow quote ' mark to be used for certain labels */
		*buffer++ = d;

		if ((c = getchr(&d, NOSKIP)) == COLON)
			;
		else
			backchr;

		*buffer = '\0';
		return;

	}
	backchr;
	*buffer = '\0';
}
