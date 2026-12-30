// SPDX-License-Identifier: GPL-2.0-or-later
//
// Network for RISC-V DOS: UDP with dosudp.h of github.com/Opvolger/dos-jh7110. It starts when a game
// with more players starts; one player uses only the buffers between client and server in memory
//
#include "../qcommon/qcommon.h"
#include "dosudp.h"

#define	MAX_LOOPBACK	4

typedef struct
{
	byte	data[MAX_MSGLEN];
	int		datalen;
} loopmsg_t;

typedef struct
{
	loopmsg_t	msgs[MAX_LOOPBACK];
	int			get, send;
} loopback_t;

static loopback_t				loopbacks[2];
static struct net_udp_socket	*sockets[2];

//=============================================================================
// addresses; the port is in network order, as everywhere in Quake 2

static unsigned short Swap (unsigned short port)
{
	return port << 8 | port >> 8;
}

qboolean NET_CompareAdr (netadr_t a, netadr_t b)
{
	return a.type == b.type && (a.type == NA_LOOPBACK || (!memcmp (a.ip, b.ip, 4) && a.port == b.port));
}

qboolean NET_CompareBaseAdr (netadr_t a, netadr_t b)
{
	return a.type == b.type && (a.type == NA_LOOPBACK || !memcmp (a.ip, b.ip, 4));
}

qboolean NET_IsLocalAddress (netadr_t adr)
{
	return adr.type == NA_LOOPBACK;
}

char *NET_AdrToString (netadr_t a)
{
	static char	s[64];

	if (a.type == NA_LOOPBACK)
		return "loopback";
	Com_sprintf (s, sizeof(s), "%i.%i.%i.%i:%i", a.ip[0], a.ip[1], a.ip[2], a.ip[3], Swap (a.port));
	return s;
}

// name or number, with or without :port
qboolean NET_StringToAdr (char *s, netadr_t *a)
{
	char	copy[128], *colon;

	memset (a, 0, sizeof(*a));
	if (!strcmp (s, "localhost"))
	{
		a->type = NA_LOOPBACK;
		return true;
	}
	if (!sockets[NS_CLIENT] || strlen (s) >= sizeof(copy))
		return false;
	strcpy (copy, s);
	colon = strchr (copy, ':');
	if (colon)
	{
		*colon = 0;
		a->port = Swap (atoi (colon + 1));
	}
	a->type = NA_IP;
	return !net_udp_lookup (copy, a->ip);
}

//=============================================================================

qboolean NET_GetPacket (netsrc_t sock, netadr_t *net_from, sizebuf_t *net_message)
{
	loopback_t	*loop = &loopbacks[sock];
	loopmsg_t	*msg;
	unsigned	port;
	int			size;

	if (loop->send - loop->get > MAX_LOOPBACK)
		loop->get = loop->send - MAX_LOOPBACK;
	if (loop->get < loop->send)
	{
		msg = &loop->msgs[loop->get++ & (MAX_LOOPBACK-1)];
		memcpy (net_message->data, msg->data, msg->datalen);
		net_message->cursize = msg->datalen;
		memset (net_from, 0, sizeof(*net_from));
		net_from->type = NA_LOOPBACK;
		return true;
	}
	if (!sockets[sock])
		return false;
	while ((size = net_udp_receive (sockets[sock], net_message->data, net_message->maxsize, net_from->ip, &port)) >= 0)
	{
		net_from->type = NA_IP;
		net_from->port = Swap (port);
		if (size == net_message->maxsize)
		{
			Com_Printf ("Oversize packet from %s\n", NET_AdrToString (*net_from));
			continue;
		}
		net_message->cursize = size;
		return true;
	}
	return false;
}

void NET_SendPacket (netsrc_t sock, int length, void *data, netadr_t to)
{
	loopback_t	*loop = &loopbacks[sock^1];
	loopmsg_t	*msg;

	if (to.type == NA_LOOPBACK)
	{
		if (length > MAX_MSGLEN)
			return;
		msg = &loop->msgs[loop->send++ & (MAX_LOOPBACK-1)];
		memcpy (msg->data, data, length);
		msg->datalen = length;
		return;
	}
	if (!sockets[sock])
		return;
	if (to.type == NA_BROADCAST)
		net_udp_broadcast (to.ip);
	else if (to.type != NA_IP)
		return;						// there is no IPX
	net_udp_send (sockets[sock], data, length, to.ip, Swap (to.port));
}

//=============================================================================

void NET_Config (qboolean multiplayer)
{
	cvar_t		*port;
	const char	*error;
	byte		own[4];
	int			i;

	if (!multiplayer)
	{
		for (i=0 ; i<2 ; i++)
			if (sockets[i])
			{
				net_udp_close (sockets[i]);
				sockets[i] = NULL;
			}
		return;
	}
	if (sockets[NS_CLIENT])
		return;
	error = net_udp_start (5);
	if (error)
	{
		Com_Printf ("Network: %s\n", error);
		return;
	}
	port = Cvar_Get ("port", va("%i", PORT_SERVER), CVAR_NOSET);
	sockets[NS_SERVER] = net_udp_open (port->value);
	sockets[NS_CLIENT] = net_udp_open (0);
	net_udp_address (own);
	Com_Printf ("Network: address %i.%i.%i.%i, port %i\n", own[0], own[1], own[2], own[3], (int)port->value);
}

void NET_Init (void)
{
}

void NET_Shutdown (void)
{
	NET_Config (false);
}

void NET_Sleep (int msec)
{
}
