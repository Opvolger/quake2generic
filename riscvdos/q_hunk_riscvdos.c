// SPDX-License-Identifier: GPL-2.0-or-later
//
// Memory for models and maps, instead of other/q_hunk.c. Every model asks for 2 MB and a map for 16 MB,
// and uses much less: Hunk_End gives the rest back, and only the part that is used is cleared.
//
#include "../qcommon/qcommon.h"

static byte	*membase;
static int	hunkmaxsize, cursize;

void *Hunk_Begin (int maxsize)
{
	cursize = 0;
	hunkmaxsize = maxsize;
	membase = malloc (maxsize);
	if (!membase)
		Sys_Error ("not enough memory for %d bytes", maxsize);
	return membase;
}

void *Hunk_Alloc (int size)
{
	byte	*p = membase + cursize;

	size = (size+31)&~31;
	if (size < 0 || size > hunkmaxsize - cursize)
		Sys_Error ("Hunk_Alloc overflow");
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
