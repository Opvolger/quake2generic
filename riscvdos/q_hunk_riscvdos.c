// SPDX-License-Identifier: GPL-2.0-or-later
//
// Memory for models and maps, instead of other/q_hunk.c. Every model asks for 2 MB and a map for 16 MB,
// and uses much less: Hunk_End gives the rest back, and only the part that is used is cleared. With little
// memory (the Milk-V Duo has 64 MB) there can be no 16 MB in one piece: then take what there is.
//
#include "../qcommon/qcommon.h"

static byte	*membase;
static int	hunkmaxsize, cursize;

void *Hunk_Begin (int maxsize)
{
	cursize = 0;
	while (!(membase = malloc (maxsize)) && maxsize > 0x20000)
		maxsize -= maxsize > 0x200000 ? 0x100000 : 0x10000;
	hunkmaxsize = maxsize;
	if (!membase)
		Sys_Error ("not enough memory for %d bytes", maxsize);
	return membase;
}

void *Hunk_Alloc (int size)
{
	byte	*p = membase + cursize;

	size = (size+31)&~31;
	if (size < 0 || size > hunkmaxsize - cursize)
		Sys_Error ("Hunk_Alloc: more than %d bytes needed", hunkmaxsize);
	cursize += size;
	memset (p, 0, size);
	return p;
}

int Hunk_End (void)
{
	if (realloc (membase, cursize ? cursize : 1) != membase)	// smaller: stays where it is
		Sys_Error ("Hunk_End: memory moved");
	return cursize;
}

void Hunk_Free (void *base)
{
	free (base);
}
