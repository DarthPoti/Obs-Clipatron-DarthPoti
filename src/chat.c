/* Clipatron by DarthPoti - lectura del chat de Twitch
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Se conecta al chat como espectador anonimo (IRC de Twitch, sin cuenta ni
 * contrasena: solo lee, nunca escribe). Cada mensaje se pasa al filtro para
 * contar el ritmo del chat. Se reconecta solo si se corta. */
#include <obs-module.h>
#include <util/threading.h>
#include <util/platform.h>
#include <util/dstr.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "chat.h"
#include "detect.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define BAD_SOCK INVALID_SOCKET
#define close_sock closesocket
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
typedef int sock_t;
#define BAD_SOCK (-1)
#define close_sock close
#endif

#define IRC_HOST "irc.chat.twitch.tv"
#define IRC_PORT "6667"

struct clip_chat {
	char channel[32];
	clip_chat_cb cb;
	void *param;
	pthread_t thread;
	volatile bool stop;
	volatile bool connected;
};

static void set_nonblock(sock_t s, bool on)
{
#ifdef _WIN32
	u_long m = on ? 1 : 0;
	ioctlsocket(s, FIONBIO, &m);
#else
	int fl = fcntl(s, F_GETFL, 0);
	fcntl(s, F_SETFL, on ? (fl | O_NONBLOCK) : (fl & ~O_NONBLOCK));
#endif
}

/* conecta con un tiempo maximo, para poder cerrar OBS sin esperas */
static sock_t connect_irc(struct clip_chat *c)
{
	struct addrinfo hints = {0}, *res = NULL;
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	/* CLIPATRON_IRC=host:puerto solo para las pruebas automaticas */
	char host[128] = IRC_HOST, port[8] = IRC_PORT;
	const char *test = getenv("CLIPATRON_IRC");
	if (test && strchr(test, ':')) {
		snprintf(host, sizeof(host), "%.*s", (int)(strchr(test, ':') - test), test);
		snprintf(port, sizeof(port), "%s", strchr(test, ':') + 1);
	}
	if (getaddrinfo(host, port, &hints, &res) != 0 || !res)
		return BAD_SOCK;
	sock_t s = BAD_SOCK;
	for (struct addrinfo *ai = res; ai && !c->stop; ai = ai->ai_next) {
		s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
		if (s == BAD_SOCK)
			continue;
		set_nonblock(s, true);
		connect(s, ai->ai_addr, (int)ai->ai_addrlen);
		bool ok = false;
		for (int i = 0; i < 50 && !c->stop && !ok; i++) { /* 10 s */
			fd_set w, e;
			FD_ZERO(&w);
			FD_ZERO(&e);
			FD_SET(s, &w);
			FD_SET(s, &e);
			struct timeval tv = {0, 200000};
			int r = select((int)s + 1, NULL, &w, &e, &tv);
			if (r > 0) {
				int err = 0;
				socklen_t len = sizeof(err);
				getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &len);
				ok = err == 0 && FD_ISSET(s, &w);
				if (!ok)
					break;
			}
		}
		if (ok)
			break;
		close_sock(s);
		s = BAD_SOCK;
	}
	freeaddrinfo(res);
	return s;
}

static bool send_all(sock_t s, const char *txt)
{
	size_t n = strlen(txt), off = 0;
	while (off < n) {
		int r = send(s, txt + off, (int)(n - off), 0);
		if (r <= 0) {
#ifdef _WIN32
			if (WSAGetLastError() == WSAEWOULDBLOCK) {
#else
			if (errno == EAGAIN || errno == EWOULDBLOCK) {
#endif
				os_sleep_ms(20);
				continue;
			}
			return false;
		}
		off += (size_t)r;
	}
	return true;
}

/* lee lineas hasta que se corta o se pide parar */
static void session(struct clip_chat *c, sock_t s)
{
	char buf[16384];
	size_t len = 0;
	char hello[128];
	snprintf(hello, sizeof(hello), "NICK justinfan%d\r\nJOIN #%s\r\n",
		 10000 + rand() % 89999, c->channel);
	if (!send_all(s, hello))
		return;
	uint64_t last_rx = os_gettime_ns();
	while (!c->stop) {
		fd_set r;
		FD_ZERO(&r);
		FD_SET(s, &r);
		struct timeval tv = {0, 300000};
		int sel = select((int)s + 1, &r, NULL, NULL, &tv);
		if (sel < 0)
			return;
		if (sel == 0) {
			/* Twitch manda PING cada ~5 min; si no llega nada en 7, reconectar */
			if (os_gettime_ns() - last_rx > 420ULL * 1000000000ULL)
				return;
			continue;
		}
		int n = recv(s, buf + len, (int)(sizeof(buf) - 1 - len), 0);
		if (n <= 0) {
#ifdef _WIN32
			if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
#else
			if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
#endif
				continue;
			return;
		}
		last_rx = os_gettime_ns();
		len += (size_t)n;
		buf[len] = 0;
		char *start = buf, *nl;
		while ((nl = strstr(start, "\r\n")) != NULL) {
			*nl = 0;
			char text[1024];
			int kind = clip_irc_parse(start, text, sizeof(text));
			if (kind == 2) {
				send_all(s, "PONG :tmi.twitch.tv\r\n");
			} else if (kind == 1) {
				if (c->cb)
					c->cb(c->param, text);
			} else if (strstr(start, " JOIN #") && !c->connected) {
				c->connected = true;
				blog(LOG_INFO, "[Clipatron] leyendo el chat de #%s", c->channel);
			} else if (strstr(start, "NOTICE") && strstr(start, "failed")) {
				blog(LOG_WARNING, "[Clipatron] Twitch rechaza la conexion al chat: %s", start);
			}
			start = nl + 2;
		}
		len = strlen(start);
		memmove(buf, start, len + 1);
		if (len >= sizeof(buf) - 1)
			len = 0; /* linea absurda: se descarta */
	}
}

static void *chat_thread(void *data)
{
	struct clip_chat *c = data;
	os_set_thread_name("clipatron-chat");
#ifdef _WIN32
	WSADATA wsa;
	WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
	srand((unsigned)os_gettime_ns());
	int wait_s = 2;
	while (!c->stop) {
		sock_t s = connect_irc(c);
		if (s != BAD_SOCK) {
			session(c, s);
			close_sock(s);
			if (c->connected)
				wait_s = 2; /* estuvo conectado: reintento rapido */
		}
		if (c->stop)
			break;
		if (c->connected || s == BAD_SOCK)
			blog(LOG_WARNING,
			     "[Clipatron] sin conexion con el chat de #%s; "
			     "reintento en %d s",
			     c->channel, wait_s);
		c->connected = false;
		for (int i = 0; i < wait_s * 10 && !c->stop; i++)
			os_sleep_ms(100);
		wait_s = wait_s < 60 ? wait_s * 2 : 60;
	}
#ifdef _WIN32
	WSACleanup();
#endif
	return NULL;
}

struct clip_chat *clip_chat_start(const char *channel, clip_chat_cb cb,
				  void *param)
{
	struct clip_chat *c = bzalloc(sizeof(*c));
	if (!clip_channel_clean(channel, c->channel, sizeof(c->channel))) {
		bfree(c);
		return NULL;
	}
	c->cb = cb;
	c->param = param;
	if (pthread_create(&c->thread, NULL, chat_thread, c) != 0) {
		bfree(c);
		return NULL;
	}
	return c;
}

void clip_chat_stop(struct clip_chat *c)
{
	if (!c)
		return;
	c->stop = true;
	pthread_join(c->thread, NULL);
	bfree(c);
}

bool clip_chat_connected(const struct clip_chat *c)
{
	return c && c->connected;
}

const char *clip_chat_channel(const struct clip_chat *c)
{
	return c ? c->channel : "";
}
