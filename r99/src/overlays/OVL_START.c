#asm
	AORG 08000H
#endasm

/*
** OVL_START.c -- COLD overlay, >8000: start and finish
**
** setfiles() and p1dump() from R99.c, and finish(): the statistics, the
** symbol listing and the closing of files that ended main().
*/

#include "stdio.h"
#include "R99CFG.h"
#include "R99gbl.h"
#include "R99Ext.h"
#include "fcntl.h"

extern char srcname[24];


/*  The assembler starts here.  */

/* Diagnostic only: dump the raw Pass-1 symbol table without altering it. */
p1dump()
{
	int i, j;
	struct symbtbl *sp;

	putls("\nPASS 1 SYMBOL TABLE\n");
	putls("SLOT SYMBOL           VALUE FLAGS\n");

	for (i = 0; i < SYMBOLS; i++) {
		sp = symtbl + i;
		if ((sp->symname[0] & 0x7f) != '\0') {
			linptr = linbuf;
			linptr = puthex4(i, linptr);
			*linptr++ = ' ';

			for (j = 0; j < SYMLEN; j++)
				*linptr++ = sp->symname[j] & 0x7f;

			*linptr++ = ' ';
			linptr = puthex4(sp->symvalu, linptr);
			*linptr++ = ' ';
			linptr = puthex2(sp->symflg, linptr);
			*linptr++ = '\n';
			*linptr = '\0';
			putls(linbuf);
		}
	}
}

/*
 Function to set up the file structure.  Routine is called with
 the original argc and argv from main().
 */

setfiles(argc, argv)
int argc;
int *argv;
{
	char sorfname[24], lstfname[24], hexfname[24], *tptr, *arg;
	int noobj;

	/*
	 *  R99 <file> [switches]
	 *
	 *      -L      listing to <file>.L99      (also -LA..-LD, -L-)
	 *      -LX     listing to the console
	 *      -LY     listing to the list device
	 *      -N      no object file - syntax check only
	 *      -R, -H  object to <file>.R99: this is the DEFAULT, and the
	 *              switch is still accepted so old command lines work
	 *      -S      accepted and ignored; the source name is the file name
	 *
	 *  The .R99 object is produced by DEFAULT.  A leading '-' is optional
	 *  on every switch, so the older bare forms (LX, L-, H-) still work.
	 */

	if (--argc == 0) {
		putls("\nNo file info supplied.\n");
		putls("\nUsage: R99 <file> [options]\n");
		putls("  -L   listing to <file>.L99\n");
		putls("  -LX  listing to console\n");
		putls("  -LY  listing to list device\n");
		putls("  -N   syntax check only (no .R99 object)\n");
		putls("  -R   object output (.R99, default)\n");
		putls("  -H   same as -R (compatibility)\n");
		putls("  -S   accepted for compatibility\n");
		exit(-1);
	}
	argv++;

	sorbuf.fd = lstbuf.fd = hexbuf.fd = NOFILE;
	lstbuf.pointr = lstbuf.space;
	hexbuf.pointr = hexbuf.space;
	noobj = 0;

	sorfname[0] = '\0';
	arg = *argv++;
	--argc;
	strcpy(progname, arg); /* copy programme name */
	strcat(sorfname, arg);
	for (tptr = sorfname; *tptr != '\0'; tptr++)
		if (*tptr == '.')
			*tptr = '\0';
	strcpy(lstfname, sorfname);
	strcpy(hexfname, lstfname);
	strcat(sorfname, ".A99");
	strcat(lstfname, ".L99");
	strcat(hexfname, ".R99");

	while (argc > 0) {
		arg = *argv++;
		--argc;
		if (*arg == '-')
			arg++;
		switch (*arg++) {
		case 'L':
			switch (*arg) {
			case 'X':
				lstbuf.fd = CONO;
				break;

			case 'Y':
				lstbuf.fd = LST;
				break;

			default:
				if ((lstbuf.fd = fopen(lstfname, "w")) == 0)
					wipeout("\nCan't open list.\n");
				break;
			}
			break;

		case 'N':
			noobj = 1;
			break;

		case 'H':
		case 'R':
			noobj = 0; /* the object is the default anyway */
			break;

		case 'S':
			break; /* the source name is the file argument */

		default:
			wipeout("\nIllegal command line.\n");
		}
	}

	strcpy(srcname, sorfname);
	if ((sorbuf.fd = fopen(sorfname, "r")) == 0)
		wipeout("\nCan't open source.\n");

	/*  fopen() leaves a newly opened source at byte zero.  Do not close and
	    reopen it merely to rewind; source_rewind() is needed only between
	    assembler passes and now uses lseek(). */

	/*  Open the object LAST, so a source that will not open cannot
	    leave an empty .R99 behind.  */
	if (noobj == 0) {
		strcpy(objname, hexfname);	/*  wipeout() removes it on abort  */
		if ((hexbuf.fd = fopen(hexfname, "wb")) == 0)
			wipeout("\nCan't open R99 file.\n");
	}

}

/*
 Statistics, the symbol listing and closing the files: the end of
 main(), moved here because it runs once.
 */

finish()
{
	int n, m;
	unsigned u;

	/*  print statistics  */
	putls("Programme size = ");
linptr = linbuf;
linptr = putdec(progsize, linptr);
*linptr = '\0';
putls(linbuf);
putls("  ");
linptr = linbuf;
linptr = puthex4(progsize, linptr);
*linptr = '\0';
putls(linbuf);
putls("(Hex)\n");
	/*  floor(100 * free / SYMBOLS) in two steps: 100 * free passes 32767
	    once SYMBOLS is over 327, and smallcp's / and % are signed.  */
	u = 10 * (SYMBOLS - nssymbols);
	u = 10 * (u / SYMBOLS) + (10 * (u % SYMBOLS)) / SYMBOLS;
	putls("\nSymbol table use factor = ");
linptr = linbuf;
linptr = putdec(100 - u, linptr);
*linptr = '\0';
putls(linbuf);
putls("%\n");

	/*  List number of errors.	*/

	linptr = linbuf;
	*linptr++ = '\n';
	if (errcount == 0)
		strcpy(linptr, "No");
	else {
		linptr = putdec(errcount, linptr);
		*linptr = '\0';
	}
	strcat(linbuf, " error(s).\n");
	putls(linbuf);
	if (lstbuf.fd != CONO && lstbuf.fd != NOFILE) {
		putlin(linbuf, &lstbuf);
		/*		putchr('\f',&lstbuf); */
	}
	if (lstbuf.fd != NOFILE) /*  If needed, sort and list
	 symbol table.		*/
	{
		n = nssymbols;
		sympoint = symtbl;
		while (n > 0) {
			linptr = linbuf;
			for (m = 0; m < 4; m++) {
				memcpy(linptr, sympoint->symname, SYMLEN);
				linptr += SYMLEN;					/* Don't know why this works */
				*linptr++ = ' ';
				*linptr++ = ' ';
				linptr = puthex4(sympoint->symvalu, linptr);
				if (sympoint->symflg & EXTBIT)
					*linptr++ = '*'; /* mark external */
				else if (sympoint->symflg & RELBIT)
					*linptr++ = '\''; /* mark relocatable */
				else
					*linptr++ = ' ';

				*linptr++ = ' ';
				*linptr++ = ' ';
				sympoint++;
				if (--n <= 0)
					break;
			}
			*linptr++ = '\n';
			*linptr = '\0';
			putlin(linbuf, &lstbuf);
		}
		putchr(CPMEOF, &lstbuf);
	}
	flush(&lstbuf);
	if (sorbuf.fd > 0) {
		fclose(sorbuf.fd);
		sorbuf.fd = NOFILE;
	}
	//wipeout("\r");
}
