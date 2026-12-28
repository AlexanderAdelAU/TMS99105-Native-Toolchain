/*
 9900 Cross-Assembler  v. 2.1

 May, 1980

 Copyright (c) 1980 William C. Colley, III.

 File:	r99.c

 It all begins here.
 */

/*  Get globals:  */

#include "stdio.h"
#include "R99CFG.h"
#include "R99gbl.h"
#include "R99Ext.h"
#include "fcntl.h"

extern char srcname[24];
extern avail();
extern alloc();

main(argc, argv)
int argc;
int *argv;
{
	int n, m;
	unsigned u;
	char *padp;

	ovlinit();	/*  OVL99: before anything maps an overlay  */
	putls("\n----------------------------------------------");
	putls("\nTMS9900 Relocatable Cross-Assembler  vers 2.0\n");
	putls("Copyright (c) 1980  William C. Colley, III\n");
	putls("(TMS 99105A version by Alexander. Cameron Jan 1984 and May 2015 )\n");
	putls("----------------------------------------------\n");

	/*  PADDING must be SYMLEN-1 blanks.  The relationship lives in a
	    comment and nothing has ever checked it; A99 shipped for years
	    with 11 blanks against SYMLEN 16 and names carried two
	    uninitialised tail bytes.  Check it once, here.  */
	padp = PADDING;
	if (padp[SYMLEN - 1] != '\0' || padp[SYMLEN - 2] == '\0')
		wipeout("\nPADDING does not match SYMLEN.\n");

	/*  The symbol table lives on its own pages behind segments C and D
	    (>C000-DFFF, overlay SYM in OVLMAP.TXT), mapped once here and never
	    again, so the heap keeps the resident memory.  symmap() also maps
	    HOT, the overlay every line needs (R99OVL.A99).  */
	symmap();
	symtbl = SYMBASE;

	putls("Available memory = ");
	linptr = linbuf;
	linptr = putdec(avail(), linptr);
	*linptr = '\0';
	putls(linbuf);
	putls(" bytes\n");
	setfiles(argc, argv);

	sympoint = symtbl; /*  Initialize symbol table.	*/
	symend = symtbl + SYMBOLS;
	memset(sympoint, '\0', SYMBOLS * sizeof(struct symbtbl)); /* symflg added  */
	memset(itemflg, '\0', 3); /*  Initialize encode buffer	*/
	memset(symptr, '\0', 3);
	ifsp = 0; /*  Initialise if stack.	*/
	ifstack[ifsp] = 0xffff;
	hxbytes = 0; /*  Initialise hex generator.	*/
	pc = errcount = progsize = 0;
	pass = 1;
	if (lstbuf.fd == CONO)
		putls("Pass 1\n");
	while (pass != 3) /*  The actual assembly starts here.	*/
	{
		errcode = ' ';
		if (!getlin()) {
			strcpy(linbuf, "\tEND\t\t;You forgot this!\n");
			linptr = linbuf;
			markerr('*');
			ifstack[ifsp] = 0xffff;
		}
		asmline(); /*  Get binary from line.	*/
		if (pass > 1) {
			lineout(); /*  In pass 2, list line.	*/
			relout(); /*  In pass 2, build rel file.	*/
		} else
			progsize += nbytes; /* keep track of module size */
		pc += nbytes;
		if (pass == 0) /*  This indicates end of pass 1.	*/
		{
			if (lstbuf.fd == CONO)
				p1dump(); /*  diagnostic: raw slot view of the table  */
			pass = 2;
			pc = 0;
			errcount = 0; /*  pass 2 re-reports every error  */
			ifsp = 0;
			ifstack[ifsp] = 0xffff;
			source_rewind();
			relhead(); /*  module header - must follow the rewind  */
			if (lstbuf.fd == CONO)
				putls("Pass 2\n");
		}
	}
	finish();		/*  OVL_START.c: statistics, listing, close  */
}
