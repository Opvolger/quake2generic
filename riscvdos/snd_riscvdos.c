// SPDX-License-Identifier: GPL-2.0-or-later
//
// Sound for RISC-V DOS: INT 66h behind the "DMA buffer" that snd_dma.c expects
//
#include "../client/client.h"
#include "../client/snd_loc.h"
#include "riscvdos_int.h"

#define SAMPLES	32768			// left and right together

static short	buffer[SAMPLES];
static int		sent;			// pairs that went to the kernel, counted as paintedtime
static int		played;			// pairs that were heard, in the same way
static qboolean	active;

qboolean SNDDMA_Init (void)
{
	// "sound quality" in the menu; most sounds have 22050 Hz. The kernel makes 48000 of it
	int		speed = s_khz->value == 44 ? 44100 : 22050;

	if (!bios_sound_open (speed))
		return false;
	memset (&dma, 0, sizeof(dma));
	memset (buffer, 0, sizeof(buffer));
	dma.channels = 2;
	dma.samplebits = 16;
	dma.speed = speed;
	dma.samples = SAMPLES;
	dma.submission_chunk = 1;
	dma.buffer = (byte *)buffer;
	sent = played = 0;
	active = true;
	return true;
}

// what is being played now, in samples, in the ring
int SNDDMA_GetDMAPos (void)
{
	int		now;

	if (!active)
		return 0;
	// The kernel counts at 48000 Hz, so this can be one less than the last time. It must not go back:
	// snd_dma.c would think that the whole ring was played, and skip a part of every sound
	now = sent - bios_sound_queued ();
	if (now > played)
		played = now;
	dma.samplepos = played * 2 & (SAMPLES - 1);
	return dma.samplepos;
}

void SNDDMA_BeginPainting (void)
{
}

// everything until paintedtime is ready
void SNDDMA_Submit (void)
{
	if (!active)
		return;
	if (sent > paintedtime)		// snd_dma.c started to count again
		sent = played = paintedtime;
	while (sent < paintedtime)
	{
		int		pos = sent & (SAMPLES/2 - 1);
		int		n = paintedtime - sent;

		if (n > SAMPLES/2 - pos)
			n = SAMPLES/2 - pos;
		n = bios_sound_write (buffer + pos*2, n);
		if (n <= 0)
			break;
		sent += n;
	}
}

void SNDDMA_Shutdown (void)
{
	if (active)
		bios_sound_stop ();
	active = false;
}
