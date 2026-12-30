// SPDX-License-Identifier: GPL-2.0-or-later
//
// quake2generic for RISC-V DOS: picture with the VESA functions, keyboard, mouse, time and main().
// The renderer draws directly in the picture of the kernel, which puts it on the screen.
//
// Extra options, before the + commands: -width W -height H; -novsync (do not wait for the vertical
// blank); -timedemo NAME (play this demo as fast as possible, show the speed and stop)
//
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "../client/client.h"
#include "../quakegeneric.h"
#include "../quake2.h"
#include "riscvdos_int.h"

// from ref_soft/r_local.h, which cannot be included together with client.h
typedef enum { rserr_ok, rserr_invalid_fullscreen, rserr_invalid_mode, rserr_unknown } rserr_t;
typedef struct
{
	byte		*buffer;
	byte		*colormap;
	byte		*alphamap;
	int			rowbytes;
	int			width;
	int			height;
} soft_viddef_t;
extern soft_viddef_t vid;

qboolean VID_GetModeInfo (int *width, int *height, int mode);
void VID_NewWindow (int width, int height);

static qboolean	graphics;
static qboolean	vsync = true;
static byte		colors[256][4];
static qboolean	new_colors;

//=============================================================================
// picture

static int FindMode (int width, int height, byte **screen)
{
	static union { byte b[512]; uint64_t align; } info, about;
	uint16_t	*list;

	if (!vesa_info (&info))
		return -1;
	for (list = (uint16_t *)(uintptr_t)*(uint32_t *)(info.b + 14) ; *list != 0xffff ; list++)
		if (vesa_mode_info (*list, &about) && about.b[25] == 8
			&& *(uint16_t *)(about.b + 18) == width && *(uint16_t *)(about.b + 20) == height)
		{
			*screen = *(byte **)(about.b + 72);	// the 64 bits address of RISC-V DOS
			return *list;
		}
	return -1;
}

int SWimp_Init (void *hInstance, void *wndProc)
{
	return true;
}

rserr_t SWimp_SetMode (int *pwidth, int *pheight, int mode, qboolean fullscreen)
{
	int		width, height, nr;
	byte	*screen;

	if (!VID_GetModeInfo (&width, &height, mode))
		return rserr_invalid_mode;
	nr = FindMode (width, height, &screen);
	if (nr < 0)
		return rserr_invalid_mode;
	Com_Printf ("...setting mode %d: %d %d\n", mode, width, height);
	Cvar_Set ("nostdout", "1");		// no messages through the picture
	if (!vesa_set_mode (nr))
		return rserr_invalid_mode;
	vesa_palette_8bits ();
	graphics = true;
	new_colors = true;
	vid.buffer = screen;
	vid.rowbytes = width;
	*pwidth = width;
	*pheight = height;
	VID_NewWindow (width, height);
	return rserr_ok;
}

void SWimp_Shutdown (void)
{
	if (graphics)
		bios_set_mode (0x03);
	graphics = false;
	Cvar_Set ("nostdout", "0");
}

void SWimp_SetPalette (const unsigned char *palette)
{
	int		i;

	if (!palette)
		return;
	for (i=0 ; i<256 ; i++)
	{
		colors[i][0] = palette[i*4+2];
		colors[i][1] = palette[i*4+1];
		colors[i][2] = palette[i*4];
	}
	new_colors = true;
}

void SWimp_BeginFrame (float camera_separation)
{
}

void SWimp_EndFrame (void)
{
	if (!graphics)
		return;
	if (new_colors)
		vesa_set_palette (0, 256, colors);
	new_colors = false;
	bios_show_screen (vsync);
}

void SWimp_AppActivate (qboolean active)
{
}

//=============================================================================
// keyboard and mouse

// scan codes of a US keyboard
static const byte scan_to_key[128] =
{
	0, K_ESCAPE, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', K_BACKSPACE, K_TAB,
	'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', K_ENTER, K_CTRL, 'a', 's',
	'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', K_SHIFT, '\\', 'z', 'x', 'c', 'v',
	'b', 'n', 'm', ',', '.', '/', K_SHIFT, '*', K_ALT, K_SPACE, 0,
	K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10,
	0, 0, K_KP_HOME, K_KP_UPARROW, K_KP_PGUP, K_KP_MINUS, K_KP_LEFTARROW, K_KP_5, K_KP_RIGHTARROW, K_KP_PLUS,
	K_KP_END, K_KP_DOWNARROW, K_KP_PGDN, K_KP_INS, K_KP_DEL,
	[0x56] = '\\', [0x57] = K_F11, [0x58] = K_F12,
};

static int ExtendedKey (int scan)
{
	switch (scan)
	{
	case 0x1c: return K_KP_ENTER;
	case 0x35: return K_KP_SLASH;
	case 0x45: return K_PAUSE;
	case 0x47: return K_HOME;
	case 0x48: return K_UPARROW;
	case 0x49: return K_PGUP;
	case 0x4b: return K_LEFTARROW;
	case 0x4d: return K_RIGHTARROW;
	case 0x4f: return K_END;
	case 0x50: return K_DOWNARROW;
	case 0x51: return K_PGDN;
	case 0x52: return K_INS;
	case 0x53: return K_DEL;
	default: return scan_to_key[scan];		// right Ctrl and Alt
	}
}

// a turn of the wheel is a key that goes down and up; default.cfg does not know the wheel
static void Wheel (int key, char *binding)
{
	if (!keybindings[key])
		Key_SetBinding (key, binding);
	Quake2_SendKey (key, true);
	Quake2_SendKey (key, false);
}

static void HandleInput (void)
{
	static int	old_buttons;
	unsigned	event;
	int			i, n, key, buttons, changed, wheel;

	for (n=0 ; n<32 && (event = bios_key_event ()) != 0 ; n++)
	{
		key = event & KEY_EXTENDED ? ExtendedKey (event & 0x7f) : scan_to_key[event & 0x7f];
		if (key)
			Quake2_SendKey (key, !(event & KEY_RELEASED));
	}
	wheel = bios_mouse_wheel (&buttons);
	for ( ; wheel<0 ; wheel++)
		Wheel (K_MWHEELUP, "weapprev");
	for ( ; wheel>0 ; wheel--)
		Wheel (K_MWHEELDOWN, "weapnext");
	changed = buttons ^ old_buttons;
	old_buttons = buttons;
	for (i=0 ; i<3 ; i++)
		if (changed & (1<<i))
			Quake2_SendKey (K_MOUSE1 + i, buttons >> i & 1);
}

void QG_GetMouseDiff (int *dx, int *dy)
{
	bios_mouse_move (dx, dy);
}

void QG_CaptureMouse (void)
{
	int		dx, dy;

	bios_mouse_move (&dx, &dy);		// forget what it did in the menu
}

void QG_ReleaseMouse (void)
{
}

//=============================================================================
// system

int QG_Milliseconds (void)
{
	static uint64_t	start;
	uint64_t		now = bios_microseconds ();

	if (!start)
		start = now;
	return (now - start) / 1000;
}

void QG_Mkdir (const char *path)
{
	mkdir (path);
}

// names of files that fit a pattern, with the directory in front, as in the Windows version
static struct ffblk	find;
static char			find_name[MAX_OSPATH];
static int			find_dir;

static char *FindResult (int error, unsigned musthave, unsigned canthave)
{
	for ( ; !error ; error = findnext (&find))
	{
		if (find.ff_name[0] == '.')
			continue;
		if ((musthave & SFF_SUBDIR) && !(find.ff_attrib & FA_DIREC))
			continue;
		if ((canthave & SFF_SUBDIR) && (find.ff_attrib & FA_DIREC))
			continue;
		strcpy (find_name + find_dir, find.ff_name);	// Sys_FindFirst looked if it fits
		strlwr (find_name + find_dir);
		return find_name;
	}
	return NULL;
}

char *Sys_FindFirst (char *path, unsigned musthave, unsigned canthave)
{
	char	*slash = strrchr (path, '/');

	find_dir = slash ? slash + 1 - path : 0;
	if (find_dir + (int)sizeof(find.ff_name) > (int)sizeof(find_name))
		return NULL;
	memcpy (find_name, path, find_dir);
	return FindResult (findfirst (path, &find, FA_DIREC | FA_RDONLY), musthave, canthave);
}

char *Sys_FindNext (unsigned musthave, unsigned canthave)
{
	return FindResult (findnext (&find), musthave, canthave);
}

void Sys_FindClose (void)
{
}

//=============================================================================

// -width, -height and -timedemo become the + commands of Quake 2. Returns 1 for a speed test
static int Options (int *pargc, char **argv, char **out)
{
	static char	mode[8], demo[MAX_QPATH];
	int			i, n = 0, w = 0, h = 0, mw, mh, timedemo = 0;

	for (i=0 ; i<*pargc ; i++)
	{
		if (!strcmp (argv[i], "-width") && i+1 < *pargc)
			w = atoi (argv[++i]);
		else if (!strcmp (argv[i], "-height") && i+1 < *pargc)
			h = atoi (argv[++i]);
		else if (!strcmp (argv[i], "-novsync"))
			vsync = false;
		else if (!strcmp (argv[i], "-timedemo") && i+1 < *pargc)
		{
			Com_sprintf (demo, sizeof(demo), "%s.dm2", argv[++i]);
			timedemo = 1;
			vsync = false;
		}
		else if (n < 56)
			out[n++] = argv[i];
	}
	if (w || h)
	{
		for (i=0 ; VID_GetModeInfo (&mw, &mh, i) ; i++)
			if ((!w || w == mw) && (!h || h == mh))
				break;
		if (!VID_GetModeInfo (&mw, &mh, i))
		{
			printf ("Sizes for -width and -height:\n");
			for (i=0 ; VID_GetModeInfo (&mw, &mh, i) ; i++)
				printf ("  %dx%d\n", mw, mh);
			exit (1);
		}
		sprintf (mode, "%d", i);
		out[n++] = "+set", out[n++] = "sw_mode", out[n++] = mode;
	}
	if (timedemo)
	{
		out[n++] = "+set", out[n++] = "timedemo", out[n++] = "1";
		out[n++] = "+map", out[n++] = demo;
	}
	out[n] = NULL;
	*pargc = n;
	return timedemo;
}

int main (int argc, char **argv)
{
	static char	*args[64];
	int			time, oldtime, newtime, timedemo, frames = 0, start = 0;

	timedemo = Options (&argc, argv, args);
	Quake2_Init (argc, args);

	oldtime = Quake2_Milliseconds ();
	while (1)
	{
		HandleInput ();
		do
		{
			newtime = Quake2_Milliseconds ();
			time = newtime - oldtime;
		} while (time < 1);
		Quake2_Frame (time);
		oldtime = newtime;

		if (!timedemo)
			continue;
		if (cls.state == ca_active && cl.timedemo_start)
		{
			frames = cl.timedemo_frames;
			start = cl.timedemo_start;
		}
		else if (frames)
		{
			time = Quake2_Milliseconds () - start;
			cls.state = ca_uninitialized;	// do not save the size of the test in config.cfg
			CL_Shutdown ();				// text mode
			printf ("%dx%d: %d frames %.1f seconds %.1f fps\n", vid.width, vid.height,
				frames, time / 1000.0, frames * 1000.0 / time);
			exit (0);
		}
	}
}
