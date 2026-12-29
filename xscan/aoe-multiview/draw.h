/* Hinh nho trong bang thiet lap: ma QR va so do bo cuc. Ve bang GDI len anh 16 mau, dua vao nhan chu cua
 * OBS (Qt hieu HTML) duoi dang <img src="data:image/bmp;base64,...">, nen khong can kem file anh nao.
 *
 * Copyright (C) 2026 giacatkien. GPL-2.0-or-later. */
#pragma once

struct picture {
	HDC dc;
	HBITMAP bmp;
	HGDIOBJ old;
	uint8_t *bits;
	int w, h;
};

enum ink { INK_BACK, INK_PANEL, INK_MAIN, INK_SUB, INK_CAM, INK_GOLD, INK_WHITE, INK_GREY, INK_BLACK, INKS };

static const COLORREF inks[INKS] = {RGB(24, 26, 33),   RGB(44, 48, 60),    RGB(40, 90, 200),  RGB(52, 128, 92),
				    RGB(150, 96, 40),  RGB(227, 176, 75),  RGB(255, 255, 255), RGB(165, 170, 182),
				    RGB(0, 0, 0)};

static bool picture_begin(struct picture *p, int w, int h)
{
	struct {
		BITMAPINFOHEADER head;
		RGBQUAD color[16];
	} bi = {.head = {sizeof(BITMAPINFOHEADER), w, h, 1, 4, BI_RGB, 0, 0, 0, 16, 0}};
	memset(p, 0, sizeof(*p));
	for (int i = 0; i < INKS; i++) {
		bi.color[i].rgbRed = GetRValue(inks[i]);
		bi.color[i].rgbGreen = GetGValue(inks[i]);
		bi.color[i].rgbBlue = GetBValue(inks[i]);
	}
	p->w = w;
	p->h = h;
	p->dc = CreateCompatibleDC(NULL);
	p->bmp = p->dc ? CreateDIBSection(p->dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS, (void **)&p->bits, NULL, 0) : NULL;
	if (!p->bmp) {
		if (p->dc)
			DeleteDC(p->dc);
		return false;
	}
	p->old = SelectObject(p->dc, p->bmp);
	SetBkMode(p->dc, TRANSPARENT);
	return true;
}

static void picture_fill(struct picture *p, int x, int y, int w, int h, enum ink ink)
{
	const RECT r = {x, y, x + w, y + h};
	HBRUSH brush = CreateSolidBrush(inks[ink]);
	FillRect(p->dc, &r, brush);
	DeleteObject(brush);
}

static void picture_text(struct picture *p, int x, int y, int w, int h, int px, enum ink ink, const char *text)
{
	RECT r = {x, y, x + w, y + h};
	wchar_t wide[128];
	const int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, 128) - 1;
	HFONT font = CreateFontW(-px, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
				 CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
	HGDIOBJ old = SelectObject(p->dc, font);
	SetTextColor(p->dc, inks[ink]);
	if (n > 0)
		DrawTextW(p->dc, wide, n, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	SelectObject(p->dc, old);
	DeleteObject(font);
}

/* Them <img> vao `out` roi huy anh */
static void picture_end(struct picture *p, struct dstr *out)
{
	static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const uint32_t data = (uint32_t)((p->w * 4 + 31) / 32 * 4 * p->h), start = 14 + 40 + 64;
	const uint32_t size = start + data;
	uint8_t *file = bzalloc(size + 3);
	const BITMAPINFOHEADER head = {40, p->w, p->h, 1, 4, BI_RGB, data, 0, 0, 16, 0};
	GdiFlush();
	memcpy(file, "BM", 2);
	memcpy(file + 2, &size, 4);
	memcpy(file + 10, &start, 4);
	memcpy(file + 14, &head, 40);
	for (int i = 0; i < INKS; i++) {
		file[54 + i * 4] = GetBValue(inks[i]);
		file[55 + i * 4] = GetGValue(inks[i]);
		file[56 + i * 4] = GetRValue(inks[i]);
	}
	memcpy(file + start, p->bits, data);

	char *text = bmalloc((size + 2) / 3 * 4 + 1);
	size_t n = 0;
	for (uint32_t i = 0; i < size; i += 3) {
		const uint32_t v = (uint32_t)file[i] << 16 | (uint32_t)file[i + 1] << 8 | file[i + 2];
		text[n++] = b64[v >> 18];
		text[n++] = b64[v >> 12 & 63];
		text[n++] = i + 1 < size ? b64[v >> 6 & 63] : '=';
		text[n++] = i + 2 < size ? b64[v & 63] : '=';
	}
	text[n] = 0;
	dstr_cat(out, "<img src=\"data:image/bmp;base64,");
	dstr_cat(out, text);
	dstr_cat(out, "\">");
	bfree(text);
	bfree(file);
	SelectObject(p->dc, p->old);
	DeleteObject(p->bmp);
	DeleteDC(p->dc);
}

/* ------------------------------------------------------------------------ */
/* Ma QR phien ban 3 muc L: vua dung mot dia chi toi da 53 ky tu             */

#define QR_SIZE 29
#define QR_DATA 55
#define QR_ECC 15
#define QR_MAX_TEXT 53

struct qr {
	bool dark[QR_SIZE][QR_SIZE], fixed[QR_SIZE][QR_SIZE]; /* [hang][cot] */
};

static uint8_t qr_mul(uint8_t a, uint8_t b)
{
	int z = 0;
	for (int i = 7; i >= 0; i--) {
		z = (z << 1) ^ ((z >> 7) * 0x11D);
		z ^= ((b >> i) & 1) * a;
	}
	return (uint8_t)z;
}

static void qr_set(struct qr *q, int x, int y, bool dark)
{
	if (x < 0 || y < 0 || x >= QR_SIZE || y >= QR_SIZE)
		return;
	q->dark[y][x] = dark;
	q->fixed[y][x] = true;
}

static bool qr_make(struct qr *q, const char *text)
{
	uint8_t code[QR_DATA + QR_ECC] = {0};
	const size_t len = strlen(text);
	memset(q, 0, sizeof(*q));
	if (!len || len > QR_MAX_TEXT)
		return false;

	/* che do byte (0100), do dai 8 bit, du lieu, 4 bit ket thuc: lech nua byte */
	code[0] = (uint8_t)(0x40 | len >> 4);
	code[1] = (uint8_t)(len << 4);
	for (size_t i = 0; i < len; i++) {
		code[1 + i] |= (uint8_t)text[i] >> 4;
		code[2 + i] = (uint8_t)((uint8_t)text[i] << 4);
	}
	for (size_t i = len + 2, k = 0; i < QR_DATA; i++, k++)
		code[i] = k % 2 ? 0x11 : 0xEC;

	uint8_t gen[QR_ECC] = {0}, root = 1;
	gen[QR_ECC - 1] = 1;
	for (int i = 0; i < QR_ECC; i++) {
		for (int j = 0; j < QR_ECC; j++) {
			gen[j] = qr_mul(gen[j], root);
			if (j + 1 < QR_ECC)
				gen[j] ^= gen[j + 1];
		}
		root = qr_mul(root, 2);
	}
	uint8_t *ecc = code + QR_DATA;
	for (int i = 0; i < QR_DATA; i++) {
		const uint8_t f = code[i] ^ ecc[0];
		memmove(ecc, ecc + 1, QR_ECC - 1);
		ecc[QR_ECC - 1] = 0;
		for (int j = 0; j < QR_ECC; j++)
			ecc[j] ^= qr_mul(gen[j], f);
	}

	for (int i = 0; i < QR_SIZE; i++) {
		qr_set(q, 6, i, i % 2 == 0);
		qr_set(q, i, 6, i % 2 == 0);
	}
	static const int corner[3][2] = {{3, 3}, {QR_SIZE - 4, 3}, {3, QR_SIZE - 4}};
	for (int c = 0; c < 3; c++)
		for (int dy = -4; dy <= 4; dy++)
			for (int dx = -4; dx <= 4; dx++) {
				const int d = max(abs(dx), abs(dy));
				qr_set(q, corner[c][0] + dx, corner[c][1] + dy, d != 2 && d != 4);
			}
	for (int dy = -2; dy <= 2; dy++)
		for (int dx = -2; dx <= 2; dx++)
			qr_set(q, 22 + dx, 22 + dy, max(abs(dx), abs(dy)) != 1);

	/* muc L (01), mat na 0 */
	const int kind = 1 << 3;
	int rem = kind;
	for (int i = 0; i < 10; i++)
		rem = (rem << 1) ^ ((rem >> 9) * 0x537);
	const int format = (kind << 10 | rem) ^ 0x5412;
#define FORMAT_BIT(i) ((format >> (i)) & 1)
	for (int i = 0; i <= 5; i++)
		qr_set(q, 8, i, FORMAT_BIT(i));
	qr_set(q, 8, 7, FORMAT_BIT(6));
	qr_set(q, 8, 8, FORMAT_BIT(7));
	qr_set(q, 7, 8, FORMAT_BIT(8));
	for (int i = 9; i < 15; i++)
		qr_set(q, 14 - i, 8, FORMAT_BIT(i));
	for (int i = 0; i < 8; i++)
		qr_set(q, QR_SIZE - 1 - i, 8, FORMAT_BIT(i));
	for (int i = 8; i < 15; i++)
		qr_set(q, 8, QR_SIZE - 15 + i, FORMAT_BIT(i));
	qr_set(q, 8, QR_SIZE - 8, true);
#undef FORMAT_BIT

	int bit = 0;
	for (int right = QR_SIZE - 1; right >= 1; right -= 2) {
		if (right == 6)
			right = 5;
		for (int v = 0; v < QR_SIZE; v++)
			for (int j = 0; j < 2; j++) {
				const int x = right - j, y = ((right + 1) & 2) == 0 ? QR_SIZE - 1 - v : v;
				if (q->fixed[y][x])
					continue;
				bool dark = false;
				if (bit < (int)sizeof(code) * 8)
					dark = code[bit >> 3] >> (7 - (bit & 7)) & 1;
				bit++;
				q->dark[y][x] = dark ^ ((x + y) % 2 == 0);
			}
	}
	return true;
}

static void qr_picture(struct dstr *out, const char *text)
{
	const int dot = 6, edge = 4 * dot, side = QR_SIZE * dot + 2 * edge;
	struct qr q;
	struct picture p;
	if (!qr_make(&q, text) || !picture_begin(&p, side, side))
		return;
	picture_fill(&p, 0, 0, side, side, INK_WHITE);
	for (int y = 0; y < QR_SIZE; y++)
		for (int x = 0; x < QR_SIZE; x++)
			if (q.dark[y][x])
				picture_fill(&p, edge + x * dot, edge + y * dot, dot, dot, INK_BLACK);
	picture_end(&p, out);
}
