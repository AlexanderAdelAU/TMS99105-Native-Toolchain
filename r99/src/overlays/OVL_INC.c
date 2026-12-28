#asm
	AORG 0A000H
#endasm

/*
** OVL_INC.c -- COLD overlay, >A000: INCLUDE and the module records
**
** include_source() and push_source() from R99GET.c; xref_group(),
** xref_emit(), relhead(), entnam() and relsyms() from R99REL.c.
*/

#include "R99CFG.h"
#include "R99gbl.h"
#include "R99Ext.h"
#include "REL99.h"
#include "fcntl.h"

#define INCFNLEN 64

struct xrefnode {
	unsigned loc;
	unsigned next;
};

extern int nxref;

struct source_ctx {
	int fd;
};

extern struct source_ctx srcstack[];
extern int srcsp;


push_source(fname)
char *fname;
{
	int fd;

	if (srcsp >= INCLUDE_DEPTH)
		wipeout("\nInclude nesting overflow.\n");

	if ((fd = fopen(fname, "r")) == 0) {
		puts3("\nCan't open include file: ", fname, "\n");
		markerr('F');
		return 0;
	}

	save_source(srcstack + srcsp);
	srcsp++;
	start_source_fd(fd);
	return 1;
}

include_source()
{
	char c, d, quote, fname[INCFNLEN], *fp;
	unsigned char attr;
	unsigned dummy;

	hexflg = NOCODE;
	fp = fname;
	*fp = '\0';

	attr = getchr(&c, SKIP);
	if (attr == END_LIN) {
		markerr('S');
		return 0;
	}

	if (attr == QUOTE) {
		quote = c;
		while ((d = *linptr++) != quote && d != '\n' && d != '\0') {
			if (fp < fname + INCFNLEN - 1)
				*fp++ = d;
		}
		if (d != quote)
			markerr('"');
	} else {
		backchr;
		while ((d = *linptr) != '\n' && d != '\0' && d != ';' && d != ','
				&& d != ' ' && d != '\t') {
			if (fp < fname + INCFNLEN - 1)
				*fp++ = d;
			linptr++;
		}
	}
	*fp = '\0';

	if (fname[0] == '\0') {
		markerr('S');
		return 0;
	}

	if (getitem(&dummy, SMALST) != END_LIN)
		markerr('T');

	if (errcode != ' ')
		return 0;

	return push_source(fname);
}

/* Emit one EXT "XREFS" + XCHAIN(count,name) + CHAIN(loc)* group. */
xref_group(sp)
struct symbtbl *sp;
{
	unsigned u;
	int count;
	struct xrefnode *xp;

	count = 0;
	u = sp->symvalu;
	while (u != 0) {
		xp = u;
		count = count + 1;
		u = xp->next;
	}

	item = EXT;
	memcpy(symbol, REL99_EXT_XREFS, SYMLEN);
	putrel();

	item  = XCHAIN;
	type  = ABS;
	field = count;
	memcpy(symbol, sp->symname, SYMLEN);
	putrel();

	u = sp->symvalu;
	while (u != 0) {
		xp = u;
		item  = CHAIN;
		type  = PREL;
		field = xp->loc;
		putrel();
		u = xp->next;
	}

	/* Restore the normal external-symbol value for listings/diagnostics. */
	sp->symvalu = 0;
}

/* Emit every used external symbol's accumulated reference chain. */
xref_emit() {
	int i;
	struct symbtbl *sp;

	if (pass < 2)
		return;

	i = 0;
	while (i < nssymbols) {
		sp = symtbl + i;
		if ((sp->symflg & EXTBIT) && sp->symvalu != 0)
			xref_group(sp);
		i = i + 1;
	}
}

/*
 Output the module header consisting of Common size and 
 Programme Indicator.
 */
relhead() {
	xref_reset();       /* start a fresh reference list for this module */
	outrem = 8; /* initialise */
	outchunk = 0;
	item = PNAME; /* programme name */
	field = 0;
	/* strcpy(symbol,progname); *//* copy name over */
	memcpy(symbol, progname, SYMLEN);
	putrel();

	/* now output all the entry symbols this module can resolve */
	entnam();

	/* data size */
	item = DSIZE; /* zero this not supported */
	type = 0;
	field = 0;
	putrel();

	/*  programme size */

	item = PSIZE;
	type = PREL;
	field = progsize; /* high value of programme counter */
	putrel();

}
/*
 Output the entry symbols - assume symbols not sorted
 */
entnam() {
	int n, t;
	/*	n = nssymbols;  /*sortsym(NOSORT);	/*Get number of sorted symbols */
	n = SYMBOLS;
	sympoint = symtbl; /* begin at start of table */
	while (n > 0) { /* begin looking for ent symbols */
		if (sympoint->symflg & ENTBIT) {
			item = ENAME; /* entry table for this module */
			memcpy(symbol, sympoint->symname, SYMLEN);
			putrel();
		}
		sympoint++;
		--n;
	}
}
/*
 This function will output all the referenced externals
 and entry points into the object file
 */
relsyms() {
	int n;

	n = nssymbols;
	sympoint = symtbl;
	while (n > 0) {
		/* Entry points only: externals are emitted by xref_emit() as
		 * explicit grouped reference lists (XREFS scheme). */
		if (sympoint->symflg & ENTBIT) {
			item  = EPOINT;
			/* an EQU constant is exported absolute, not relocated */
			type  = (sympoint->symflg & RELBIT) ? PREL : ABS;
			field = sympoint->symvalu;
			memcpy(symbol, sympoint->symname, SYMLEN);
			putrel();
		}
		sympoint++;
		--n;
	}
	xref_emit();        /* emit grouped EXT "XREFS" reference lists */
}
