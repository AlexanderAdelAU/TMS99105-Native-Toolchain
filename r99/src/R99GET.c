/*
 TMS9900/99105  Cross-Assembler  v. 1.0

 January, 1985

 Original 6800 version Copyright (c) 1980 William C. Colley, III.
 Modified for the TMS9900/99105A  Series by Alexander Cameron.

 File:	a99get.c

 Routines to get source text from the disk and return it in
 manageable chunks such as operators, labels, opcodes, etc.
 */

/*  Get Globals:  */
#include "R99CFG.h"
#include "R99gbl.h"
#include "R99Ext.h"
#include "fcntl.h"

/*  Include-file source stack.  INCLUDE is implemented below the line reader,
    so the rest of the assembler still sees one continuous source stream.
    Source bytes come straight from IOLIB99 getc(), which buffers per unit
    and normalises CR-LF / LF / CR to '\n', so all we keep per level is the
    unit number. */

#define INCFNLEN 64

struct source_ctx {
	int fd;
};

struct source_ctx srcstack[INCLUDE_DEPTH];
int srcsp = 0;
char srcname[24];

save_source(ctx)
struct source_ctx *ctx;
{
	ctx->fd = sorbuf.fd;
}

restore_source(ctx)
struct source_ctx *ctx;
{
	sorbuf.fd = ctx->fd;
}

start_source_fd(fd)
int fd;
{
	sorbuf.fd = fd;
}

pop_source()
{
	if (srcsp == 0)
		return 0;
	fclose(sorbuf.fd);
	srcsp--;
	restore_source(srcstack + srcsp);
	return 1;
}

close_includes()
{
	while (srcsp != 0) {
		fclose(sorbuf.fd);
		srcsp--;
	restore_source(srcstack + srcsp);
	}
}

/*
 Function to push back an item so that getitem will retrieve it
 a second time.  Only one level of pushback is supported.
 */

backitem(value, attrib)
int value;
unsigned attrib;
{
	oldvalu = value;
	oldattr = attrib;
	backflg = TRUE;
}

/*
 Function to check a string against the list of operators that get spelled out.
 This list consists of GE, GT, LE, LT, EQ, NE, AND, OR, XOR, NOT, MOD, SHL,
 SHR, HIGH, LOW.  The function returns the token for the operator if the
 string is an operator, the token NO_OPR otherwise.
 */

chkoprat(string)
char *string;
{
	int t;

	t = 0;
	return NO_OPR;
	/*	unsigned short s,t;
	 return (bsearch(string,&s,&t,0,numoprs(),getopr())) ? t : NO_OPR; */
}

/*
 Function to get a character from the present source line.  The function
 returns the attribute of the character fetched.  value is a pointer to
 the location where the character itself will be saved, and skipflg
 determines whether or not white space is skipped.
 */

getchr(value, skipflg)
char *value;
unsigned char skipflg;
{
	unsigned char c;
	while (TRUE) {
		c = getattr(*value = *linptr++);
		if ((c != TRASH) && (c != BLANK || skipflg != SKIP)) {
			return c;
		}
	}
}

/*
 Get the next source character from IOLIB99.  getc() buffers the unit
 itself and normalizes every accepted text line ending to logical '\n'
 (LF, 0x0A). Returns 0 at end of file: the library's -1, or a ^Z (XMODEM pads the
 last block with them).  The high bit is stripped as it always was.
 */
movchr(dest)
char *dest;
{
	int c;
	if ((c = getc(sorbuf.fd)) == -1)
		return 0;
	return ((*dest = c & 0x7f) == CPMEOF) ? 0 : 1;
}
