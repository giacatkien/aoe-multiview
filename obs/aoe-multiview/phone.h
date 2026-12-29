/* Bien dien thoai thanh ban phim dieu khien: mot may chu web nho chay ngay trong OBS, chi nghe trong mang noi bo.
 *
 *  - Moi lenh phai kem ma bi mat, gui trong tieu de X-Key. Trang lay ma tu dia chi trong ma QR (/MA): de ma
 *    sau dau # thi ung dung quet ma nhu Zalo hay cat mat.
 *  - Ma chi co 6 so cho de go, nen nhap sai nhieu lan thi khoa mot phut: do het mot trieu ma mat hang thang.
 *  - Moi dien thoai tu dat mot ten ngau nhien (X-Phone). Chi web.max may duoc noi cung luc; may im lang
 *    WEB_IDLE ms thi mat cho, nen dien thoai doi trinh duyet hay ngat han deu khong giu cho mai.
 *  - Moi ket noi chay mot luong rieng, KHONG bao gio cho luong UI: lenh thi xep hang cho UI, con trang thai
 *    la ban sao UI soan san. Nho vay tat may chu luc nao cung duoc, khong khoa cheo.
 *
 * Copyright (C) 2026 giacatkien. GPL-2.0-or-later. */
#pragma once

#define WEB_PORT 8316
#define WEB_CLIENTS 16
#define WEB_REQUEST 8192
#define WEB_KEY 6
#define WEB_MAX 8      /* nhieu nhat bao nhieu dien thoai */
#define WEB_NAME 32
#define WEB_IDLE 10000 /* ms */
#define WEB_WRONG 10   /* so lan nhap sai trong mot phut thi khoa */
#define WEB_LETTERS "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"

static const char web_page[] = {
#embed "phone.html"
	, 0};

static struct {
	bool on;
	int port;
	char key[WEB_KEY + 1];
	volatile LONG max;
	SOCKET listener;
	HANDLE thread;
	volatile LONG stop;

	CRITICAL_SECTION lock; /* bao ve phan duoi */
	struct web_client {
		HANDLE thread;
		SOCKET s;
		bool busy;
		char ip[16];
	} client[WEB_CLIENTS];
	char *state;
	ULONGLONG asked, built;
	bool queued;
	struct web_seen { /* may nao da goi toi, ket qua ra sao: de biet vi sao khong noi duoc */
		char ip[16];
		const char *what;
		ULONGLONG at;
	} seen[8];
	struct web_phone {
		char name[WEB_NAME + 1];
		ULONGLONG at; /* 0: cho trong */
	} phone[WEB_MAX];
	ULONGLONG wrong_since, locked_until;
	int wrong;
} web = {.max = 1, .listener = INVALID_SOCKET};

static void task_web_do(void *param);    /* UI: thuc hien lenh, param la JSON cap phat bang bmalloc */
static void task_web_state(void *param); /* UI: soan lai trang thai */

static void web_note(const char *ip, const char *what)
{
	EnterCriticalSection(&web.lock);
	struct web_seen *e = web.seen;
	for (int i = 0; i < 8; i++) {
		if (strcmp(web.seen[i].ip, ip) == 0) {
			e = &web.seen[i];
			break;
		}
		if (web.seen[i].at < e->at)
			e = &web.seen[i];
	}
	const bool fresh = strcmp(e->ip, ip) != 0 || e->what != what;
	snprintf(e->ip, sizeof(e->ip), "%s", ip);
	e->what = what;
	e->at = GetTickCount64();
	LeaveCriticalSection(&web.lock);
	if (fresh)
		info("điện thoại %s: %s", ip, what);
}
static const char seen_page[] = "đã mở được trang", seen_ok[] = "đã kết nối", seen_key[] = "mã kết nối không đúng",
		  seen_full[] = "đã đủ số điện thoại cho phép", seen_lock[] = "nhập sai mã nhiều lần, chờ một phút",
		  seen_tls[] = "trình duyệt gọi bằng https, cần gõ http://", seen_far[] = "bị chặn vì ở ngoài mạng nội bộ";

static void web_reply(SOCKET s, const char *status, const char *type, const char *body, size_t len)
{
	char head[512];
	const int n = snprintf(head, sizeof(head),
			       "HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %zu\r\n"
			       "Cache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n"
			       "Referrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\n\r\n",
			       status, type, len);
	if (send(s, head, n, 0) != n)
		return;
	while (len > 0) {
		const int sent = send(s, body, (int)min(len, 65536), 0);
		if (sent <= 0)
			return;
		body += sent;
		len -= sent;
	}
	/* cho phia kia doc het roi moi dong, neu khong goi cuoi co the bi mat */
	shutdown(s, SD_SEND);
	char rest[256];
	for (int i = 0; i < 64 && recv(s, rest, sizeof(rest), 0) > 0; i++)
		;
}

static void web_error(SOCKET s, const char *status)
{
	web_reply(s, status, "text/plain", status, strlen(status));
}

/* Gia tri mot dong tieu de; tra ve do dai, -1 neu khong co */
static int web_header(const char *head, const char *name, char *out, size_t size)
{
	const size_t n = strlen(name);
	for (const char *p = strstr(head, "\r\n"); p && p[2] && p[2] != '\r'; p = strstr(p + 2, "\r\n")) {
		if (_strnicmp(p + 2, name, n) != 0 || p[2 + n] != ':')
			continue;
		const char *v = p + 3 + n;
		v += strspn(v, " \t");
		const size_t len = min(strcspn(v, "\r\n"), size - 1);
		memcpy(out, v, len);
		out[len] = 0;
		return (int)len;
	}
	*out = 0;
	return -1;
}

/* Dien thoai nay co duoc dieu khien khong; NULL la duoc, khong thi la dong trang thai tra ve */
static const char *web_refuse(const char *head, const char *ip)
{
	char key[64], name[64];
	const bool guess = web_header(head, "X-Key", key, sizeof(key)) == WEB_KEY; /* ma kieu cu khong tinh la do */
	const bool ok = guess && memcmp(key, web.key, WEB_KEY) == 0;
	const int len = web_header(head, "X-Phone", name, sizeof(name));
	const bool named = len >= 8 && len <= WEB_NAME && (int)strspn(name, WEB_LETTERS) == len;
	const ULONGLONG now = GetTickCount64();
	struct web_phone *mine = NULL, *spare = NULL;
	const char *status = NULL, *what = seen_ok;

	EnterCriticalSection(&web.lock);
	for (int i = 0; i < web.max; i++) {
		struct web_phone *p = &web.phone[i];
		if (p->at && named && strcmp(p->name, name) == 0)
			mine = p;
		else if (!spare && (!p->at || now - p->at > WEB_IDLE))
			spare = p;
	}
	if (ok && mine) {
		mine->at = now; /* may dang noi khong bi va lay khi ai do go sai */
	} else if (now < web.locked_until && guess) {
		status = "429 Too Many Requests";
		what = seen_lock;
	} else if (!ok || !named) {
		status = "403 Forbidden";
		what = seen_key;
		if (guess && !ok) {
			if (now - web.wrong_since > 60000) {
				web.wrong_since = now;
				web.wrong = 0;
			}
			if (++web.wrong >= WEB_WRONG) {
				web.wrong = 0;
				web.locked_until = now + 60000;
			}
		}
	} else if (spare) {
		snprintf(spare->name, sizeof(spare->name), "%s", name);
		spare->at = now;
	} else {
		status = "409 Conflict";
		what = seen_full;
	}
	LeaveCriticalSection(&web.lock);
	web_note(ip, what);
	return status;
}

static int web_phones(void)
{
	int n = 0;
	const ULONGLONG now = GetTickCount64();
	EnterCriticalSection(&web.lock);
	for (int i = 0; i < web.max; i++)
		n += web.phone[i].at && now - web.phone[i].at <= WEB_IDLE;
	LeaveCriticalSection(&web.lock);
	return n;
}

static void web_serve(SOCKET s, const char *ip)
{
	char *buf = bzalloc(WEB_REQUEST + 1), length[16];
	int got = 0, body = 0, want = 0;
	const ULONGLONG since = GetTickCount64();
	while (got < WEB_REQUEST && GetTickCount64() - since < 5000) {
		const int n = recv(s, buf + got, WEB_REQUEST - got, 0);
		if (n <= 0)
			break;
		got += n;
		buf[got] = 0;
		if (*buf < 'A' || *buf > 'Z') {
			/* https: dong ngay de trinh duyet quay ve http, khong bat nguoi dung cho */
			if (*buf == 0x16)
				web_note(ip, seen_tls);
			goto done;
		}
		if (!body) {
			char *end = strstr(buf, "\r\n\r\n");
			if (!end)
				continue;
			body = (int)(end - buf) + 4;
			want = web_header(buf, "Content-Length", length, sizeof(length)) > 0 ? atoi(length) : 0;
			if (want < 0 || body + want > WEB_REQUEST) {
				web_error(s, "413 Payload Too Large");
				goto done;
			}
		}
		if (got >= body + want)
			break;
	}
	if (!body || got < body + want)
		goto done;
	buf[body + want] = 0;

	const bool peek = strncmp(buf, "HEAD /", 6) == 0;
	const char *path = buf + (peek ? 6 : 5);
	const size_t name = strcspn(path, "? ");
	const char *refused;
	/* "/" hoac "/MA" (ke ca ma kieu cu); ung dung quet ma hay noi them "?..." vao sau */
	if ((peek || strncmp(buf, "GET /", 5) == 0) &&
	    name <= 16 && strspn(path, WEB_LETTERS) == name) {
		if (!peek)
			web_note(ip, seen_page);
		web_reply(s, "200 OK", "text/html", web_page, peek ? 0 : sizeof(web_page) - 1);
	} else if (strncmp(buf, "GET /api/state ", 15) != 0 && strncmp(buf, "POST /api/do ", 13) != 0) {
		web_error(s, "404 Not Found");
	} else if ((refused = web_refuse(buf, ip)) != NULL) {
		Sleep(300); /* doan mo ma thi cham lai */
		web_error(s, refused);
	} else if (*buf == 'G') {
		EnterCriticalSection(&web.lock);
		web.asked = GetTickCount64();
		char *state = bstrdup(web.state ? web.state : "{}");
		LeaveCriticalSection(&web.lock);
		web_reply(s, "200 OK", "application/json", state, strlen(state));
		bfree(state);
	} else {
		obs_queue_task(OBS_TASK_UI, task_web_do, bstrdup(buf + body), false);
		EnterCriticalSection(&web.lock);
		web.built = 0; /* cho thay ket qua ngay */
		LeaveCriticalSection(&web.lock);
		web_reply(s, "200 OK", "application/json", "{}", 2);
	}
done:
	bfree(buf);
}

static DWORD WINAPI web_client_main(void *param)
{
	struct web_client *c = param;
	web_serve(c->s, c->ip);
	EnterCriticalSection(&web.lock);
	closesocket(c->s);
	c->s = INVALID_SOCKET;
	c->busy = false;
	LeaveCriticalSection(&web.lock);
	return 0;
}

/* Chi nhan may trong mang noi bo, ke ca khi may tinh cam thang ra Internet */
static bool web_local_peer(const struct sockaddr_in *a)
{
	const uint32_t ip = ntohl(a->sin_addr.s_addr);
	return ip >> 24 == 10 || ip >> 24 == 127 || ip >> 20 == 0xAC1 || ip >> 16 == 0xC0A8 || ip >> 16 == 0xA9FE ||
	       ip >> 22 == 0x191; /* 100.64/10: Tailscale va mang cung loai */
}

static DWORD WINAPI web_accept_main(void *unused)
{
	UNUSED_PARAMETER(unused);
	while (!web.stop) {
		struct sockaddr_in from = {0};
		int size = sizeof(from);
		SOCKET s = accept(web.listener, (struct sockaddr *)&from, &size);
		if (s == INVALID_SOCKET) {
			if (!web.stop)
				Sleep(50);
			continue;
		}
		const DWORD limit = 3000;
		setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&limit, sizeof(limit));
		setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&limit, sizeof(limit));

		char ip[16] = "";
		inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
		if (!web_local_peer(&from))
			web_note(ip, seen_far);
		struct web_client *free_one = NULL;
		EnterCriticalSection(&web.lock);
		for (int i = 0; i < WEB_CLIENTS && !free_one; i++)
			if (!web.client[i].busy)
				free_one = &web.client[i];
		if (free_one && web_local_peer(&from) && !web.stop) {
			free_one->busy = true;
			free_one->s = s;
			memcpy(free_one->ip, ip, sizeof(ip));
		} else {
			free_one = NULL;
		}
		LeaveCriticalSection(&web.lock);
		if (!free_one) {
			closesocket(s);
			continue;
		}
		if (free_one->thread) {
			WaitForSingleObject(free_one->thread, INFINITE); /* da xong viec, chi con thoat */
			CloseHandle(free_one->thread);
		}
		free_one->thread = CreateThread(NULL, 0, web_client_main, free_one, 0, NULL);
		if (!free_one->thread) {
			EnterCriticalSection(&web.lock);
			closesocket(s);
			free_one->s = INVALID_SOCKET;
			free_one->busy = false;
			LeaveCriticalSection(&web.lock);
		}
	}
	return 0;
}

/* ------------------------------------------------------------------------ */
/* Luong UI                                                                  */

static void web_new_key(void)
{
	for (int i = 0; i < WEB_KEY; i++) {
		unsigned int v = 0;
		if (rand_s(&v) != 0) {
			web.key[0] = 0;
			return;
		}
		web.key[i] = (char)('0' + v % 10);
	}
	web.key[WEB_KEY] = 0;
	EnterCriticalSection(&web.lock);
	memset(web.phone, 0, sizeof(web.phone));
	web.wrong = 0;
	web.locked_until = 0;
	LeaveCriticalSection(&web.lock);
}

/* Luu rieng ngoai bo scene: doi bo scene khong phai quet lai ma */
static char *web_file(void)
{
	char *dir = obs_module_config_path("");
	if (dir)
		os_mkdirs(dir);
	bfree(dir);
	return obs_module_config_path("phone.json");
}

static void web_save(void)
{
	char *path = web_file();
	obs_data_t *d = obs_data_create();
	obs_data_set_bool(d, "on", web.on);
	obs_data_set_int(d, "port", web.port);
	obs_data_set_int(d, "max", web.max);
	obs_data_set_string(d, "key", web.key);
	if (path)
		obs_data_save_json(d, path);
	obs_data_release(d);
	bfree(path);
}

static void web_stop(void)
{
	if (!web.on)
		return;
	InterlockedExchange(&web.stop, 1);
	closesocket(web.listener); /* accept() thoat ngay */
	WaitForSingleObject(web.thread, INFINITE);
	CloseHandle(web.thread);
	web.thread = NULL;
	web.listener = INVALID_SOCKET;
	EnterCriticalSection(&web.lock);
	for (int i = 0; i < WEB_CLIENTS; i++)
		if (web.client[i].busy)
			shutdown(web.client[i].s, SD_BOTH);
	LeaveCriticalSection(&web.lock);
	for (int i = 0; i < WEB_CLIENTS; i++) {
		if (web.client[i].thread) {
			WaitForSingleObject(web.client[i].thread, INFINITE);
			CloseHandle(web.client[i].thread);
			web.client[i].thread = NULL;
		}
	}
	web.on = false;
}

static bool web_start(void)
{
	if (web.on)
		return true;
	if (!*web.key)
		web_new_key();
	SOCKET s = *web.key ? socket(AF_INET, SOCK_STREAM, IPPROTO_TCP) : INVALID_SOCKET;
	if (s == INVALID_SOCKET)
		return false;
	const BOOL only = TRUE;
	setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&only, sizeof(only));
	/* giu cong cu de dien thoai khoi phai quet lai; bi chiem thi thu cong ke */
	const int first = web.port ? web.port : WEB_PORT;
	bool ok = false;
	for (int i = 0; i < 20 && !ok; i++) {
		struct sockaddr_in a = {.sin_family = AF_INET};
		web.port = i == 0 ? first : WEB_PORT + i;
#ifdef AOE_TEST
		a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); /* ban thu khong mo ra mang, khong bat tuong lua hoi */
#endif
		a.sin_port = htons((u_short)web.port);
		ok = bind(s, (struct sockaddr *)&a, sizeof(a)) == 0;
	}
	if (!ok || listen(s, 16) != 0) {
		closesocket(s);
		web.port = 0;
		return false;
	}
	web.stop = 0;
	web.listener = s;
	web.thread = CreateThread(NULL, 0, web_accept_main, NULL, 0, NULL);
	if (!web.thread) {
		closesocket(s);
		web.listener = INVALID_SOCKET;
		return false;
	}
	web.on = true;
	info("điều khiển bằng điện thoại: đang chờ ở cổng %d", web.port);
	return true;
}

static void web_load(void)
{
	WSADATA wsa;
	InitializeCriticalSection(&web.lock);
	for (int i = 0; i < WEB_CLIENTS; i++)
		web.client[i].s = INVALID_SOCKET;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return;
	char *path = web_file();
	obs_data_t *d = path ? obs_data_create_from_json_file(path) : NULL;
	bfree(path);
	const char *key = d ? obs_data_get_string(d, "key") : "";
	const int max = d ? (int)obs_data_get_int(d, "max") : 0;
	web.max = max >= 1 && max <= WEB_MAX ? max : 1;
	if (strlen(key) == WEB_KEY && strspn(key, "0123456789") == WEB_KEY)
		memcpy(web.key, key, WEB_KEY + 1);
	web.port = d ? (int)obs_data_get_int(d, "port") : 0;
	if (web.port < 1024 || web.port > 65535)
		web.port = 0;
	if (d && obs_data_get_bool(d, "on")) {
		const bool fresh = !*web.key; /* ma kieu cu 16 chu: thay bang ma 6 so */
		if (!web_start())
			warn("Không mở được cổng cho điện thoại.");
		else if (fresh)
			web_save();
	}
	obs_data_release(d);
}

static void web_unload(void)
{
	web_stop();
	bfree(web.state);
	web.state = NULL;
	WSACleanup();
	DeleteCriticalSection(&web.lock);
}

static void web_set_max(int max)
{
	if (max < 1 || max > WEB_MAX || max == web.max)
		return;
	EnterCriticalSection(&web.lock);
	web.max = max;
	for (int i = max; i < WEB_MAX; i++)
		web.phone[i].at = 0;
	LeaveCriticalSection(&web.lock);
	web_save();
}

/* Goi moi khung hinh: chi soan trang thai khi co dien thoai dang hoi */
static void web_tick(void)
{
	bool go = false;
	const ULONGLONG now = GetTickCount64();
	EnterCriticalSection(&web.lock);
	if (web.asked && now - web.asked < 4000 && !web.queued && now - web.built > 400)
		go = web.queued = true;
	LeaveCriticalSection(&web.lock);
	if (go)
		obs_queue_task(OBS_TASK_UI, task_web_state, NULL, false);
}

/* Dia chi cua may trong mang noi bo; card mang co cong ra (router) xep truoc */
static int web_addresses(char out[][16], int limit)
{
	ULONG size = 32768;
	IP_ADAPTER_ADDRESSES *all = bmalloc(size);
	int n = 0;
	const ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
			    GAA_FLAG_SKIP_DNS_SERVER;
	if (GetAdaptersAddresses(AF_INET, flags, NULL, all, &size) != ERROR_SUCCESS) {
		bfree(all);
		return 0;
	}
	/* mang ao (WSL, may ao...) khong co cong ra: chi lay khi khong con cai nao khac */
	for (int pass = 0; pass < 2 && (pass == 0 || !n); pass++) {
		for (IP_ADAPTER_ADDRESSES *a = all; a; a = a->Next) {
			const bool good = a->FirstGatewayAddress &&
					  (a->IfType == IF_TYPE_ETHERNET_CSMACD || a->IfType == IF_TYPE_IEEE80211);
			if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || good == (pass == 1))
				continue;
			for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u && n < limit; u = u->Next) {
				const struct sockaddr_in *in = (const struct sockaddr_in *)u->Address.lpSockaddr;
				if (!web_local_peer(in) || ntohl(in->sin_addr.s_addr) >> 16 == 0xA9FE)
					continue;
				inet_ntop(AF_INET, &in->sin_addr, out[n++], 16);
			}
		}
	}
	bfree(all);
	return n;
}
