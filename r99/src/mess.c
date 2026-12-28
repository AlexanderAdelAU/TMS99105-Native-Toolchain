/*
** mess.c -- message functions
*/

#include "R99CFG.h"
#include "R99gbl.h"
#include "R99Ext.h"

/* Print a literal string without adding a newline. */
putls(str)
char *str;
{
	while(*str)
		putchar(*str++);
}

puts2(str1, str2)
char *str1;
char *str2;
{
  putls(str1);
  putls(str2);
  }

puts3(str1, str2, str3)
char *str1;
char *str2;
char *str3;
{
  putls(str1);
  putls(str2);
  putls(str3);
  }
cant(str)
char *str;
{
  error2(str, " - Can't Open");
  }
error2(str1, str2)
char *str1;
char *str2;
{
  putls(str1);
  error(str2);
  }
error(reason)
char *reason;
{
  putls(reason);
  exit(0);
  }

/*
** memcpy -- Small-C byte copy
**
** The TMS9900/TMS99105 is big endian, but memcpy copies bytes exactly
** as stored; no byte swapping is performed.
*/
memcpy(dest, src, count)
char *dest;
char *src;
unsigned count;
{
	while(count--)
		*dest++ = *src++;
}

/*
** memset -- Small-C byte fill
*/
memset(dest, value, count)
char *dest;
int value;
unsigned count;
{
	while(count--)
		*dest++ = value;
}

/*  markerr() came from R99EVAL.c and wipeout() from R99SYMB.c: both are
    called from everywhere, so they stay resident.  */

/*
 Function to mark up an error in the line if one isn't
 already marked up.  The error code letter comes in
 through letter.
 */

markerr(letter)
char letter;
{
	if (errcode == ' ') {
		errcode = letter;
		errcount++;
	}
}

/*  Abort an assembly with an explanatory message.

    Any object written so far is discarded.  exit() closes open units,
    so without this a truncated .R99 is left on the disc looking like a
    real one - LINK99 then reports only "Abnormal End of REL File",
    which is a long way from the actual cause.  */
wipeout(reason)
char *reason;
{
    putls(reason);

    if (hexbuf.fd > 0) {
        fclose(hexbuf.fd);
        hexbuf.fd = 0;
        if (objname[0])
            delete(objname);
    }

    exit(-1);
}

