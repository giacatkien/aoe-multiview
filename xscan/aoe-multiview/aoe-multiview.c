/* AOE Multiview - plugin OBS: thu man game dang xem thanh 1 man chinh + cac man phu + camera.
 *
 * Phan luong:
 *  - Moi quyet dinh (doi che do, cat scene, them item...) chay tren luong giao dien (UI).
 *  - on_tick chay tren luong render, chi tinh va dat vi tri cac o theo `anim`; khi can lam
 *    gi them thi xep viec cho UI, khong bao gio cho UI, nen khong the khoa cheo.
 *  - `lock` bao ve `anim`, `settle`, `plan` va `labels`, nhung thu hai luong dung chung.
 */
#define _CRT_RAND_S
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#define COBJMACROS
#include <initguid.h>
#include <wincodec.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/dstr.h>
#include <sys/stat.h>
#include <util/platform.h>
#include <graphics/vec4.h>
#include "../obs-compat.h"

OBS_DECLARE_MODULE()

#define NAME_LEN 512
#define MAXP 4            /* so nguoi choi toi da */
#define NSLOT (MAXP * 2)  /* 0..3: game cua nguoi choi, 4..7: camera cua nguoi choi */
#define MAX_ITEMS 256
#define NONE_VALUE "-"
#define TAG "aoe_multiview_slot"
#define SETTINGS_ID "aoe_multiview_settings"
#define BACK_ID "aoe_multiview_back"   /* nen mo + tam lot duoi cac o */
#define FRAME_ID "aoe_multiview_frame" /* vien, bang ten, nam tren cac o */
#define DEFAULT_COLOR 0xFF4BB0E3       /* vang dong, thu tu ABGR cua OBS */
#define DEFAULT_SCENE "AOE MULTIVIEW"
#define ASPECT (16.0f / 9.0f)
#define SETTLE_TIME 0.25f

#define info(fmt, ...) blog(LOG_INFO, "[aoe-multiview] " fmt, ##__VA_ARGS__)
#define warn(fmt, ...) blog(LOG_WARNING, "[aoe-multiview] " fmt, ##__VA_ARGS__)

struct box {
	float x, y, w, h;
	float crop[4]; /* trai, tren, phai, duoi */
};

struct config {
	char game[MAXP][NAME_LEN]; /* "" = tu dong, "-" = khong dung */
	char cam[MAXP][NAME_LEN];
	char scene[NAME_LEN];
	char back[NAME_LEN]; /* "" = scene truoc do */
	int count;            /* 0 = tu dong theo so luong dang phat, hoac 1..4 */
	bool audio_focus;     /* chi phat tieng man chinh khi o nhieu man */
	char layout[16], entry[16], easing[16], game_fit[16], cam_fit[16];
	float margin, gap, duration, stagger;
	bool frame, backdrop; /* ve khung; lap cho trong */
	float back_dim;       /* do toi cua hinh nen, 0..0.95 */
	char back_art[16];    /* battle = tranh tran danh, blur = nen mo tu man chinh */
	uint32_t color;       /* mau khung, ABGR */
	char names[16];       /* top, bottom, none */
	bool custom_fixed[2 * MAXP + 1]; /* bo cuc rieng luu tu kieu can bang: camera theo cho cua game */
	/* [so nguoi][vi tri], theo ti le canvas; [MAXP + so nguoi] la cua LIVE TikTok Shop */
	bool has_custom[2 * MAXP + 1][NSLOT];
	struct box custom[2 * MAXP + 1][NSLOT];
};

struct player {
	bool valid;
	char game[NAME_LEN];
	char media[NAME_LEN]; /* nguon hinh chinh ben trong scene cua nguoi choi */
	char cam[NAME_LEN];
	/* Media trong nhu the nao trong scene cua nguoi choi */
	float crop[4];
	bool stretched;            /* bi keo lech ti le goc, vi du 4:3 keo ra 16:9 */
	float aspect, vis_w, vis_h; /* ti le dang thay; kich thuoc goc sau khi cat */
};

enum phase { PHASE_ENTER, PHASE_EXIT };
enum request { REQ_TOGGLE, REQ_LAYOUT, REQ_NEXT, REQ_EVEN, REQ_LEFT, REQ_SHOP, REQ_PHONE, REQ_PICK };

struct track {
	bool used, hide_after;
	struct box from, to, cur;
	float delay;
	char fit[16];
	obs_sceneitem_t *items[2]; /* scene goc va ban sao dang phat (Studio Mode) */
};

struct animation {
	bool active, done, flip; /* flip: giua chung thi dua man phu len tren man chinh */
	uint32_t serial;
	enum phase phase;
	float time, duration;
	char easing[16];
	struct track t[NSLOT];
	char goal[NAME_LEN];
	bool seamless;
};

static CRITICAL_SECTION lock;
static struct animation anim;
static struct {
	bool active, queued, reset;
	float time;
	char transition[NAME_LEN];
} settle;

/* Phan con lai chi dung tren luong UI */
static struct config cfg;
static struct player players[MAXP];
static int order[MAXP], order_count; /* nhung nguoi dang hien; order[0] la man chinh */
static bool cam_on[MAXP];  /* camera nao dang hien; che do 1 nguoi co ca camera cua nguoi khac */
static bool ready, expanded, busy;
static bool inside; /* dang o scene nhieu man */
static char prev_scene[NAME_LEN];
static uint32_t serial;
static obs_source_t *settings_source;
static obs_data_t *settings_data;

#define HOTKEY_NAME "aoe_multiview.toggle"
#define NEXT_HOTKEY_NAME "aoe_multiview.next_main"
static obs_hotkey_id hotkey, next_hotkey;

/* Phim phu: vao thang mot bo cuc, khong doi bo cuc da chon trong bang thiet lap */
#define NKEY 3
static struct layout_key {
	const char *name, *label, *saved, *layout;
	enum request req;
	obs_hotkey_id id;
} layout_keys[NKEY] = {
	{"aoe_multiview.even", "AOE: Bật / tắt nhiều màn, bố cục cân bằng", "hotkey_even", "even", REQ_EVEN, 0},
	{"aoe_multiview.left", "AOE: Bật / tắt nhiều màn, màn phụ bên trái", "hotkey_left", "left", REQ_LEFT, 0},
	{"aoe_multiview.shop", "AOE: Bật / tắt nhiều màn, LIVE TIKTOK SHOP (không camera)", "hotkey_shop", "", REQ_SHOP, 0},
};
static char chosen_layout[16]; /* bo cuc trong bang thiet lap; cfg.layout la bo cuc dang dung */
static char chosen_kind[2][8]; /* kieu da chon cua LIVE thuong [0] va LIVE TikTok Shop [1] */
static char forced_layout[16]; /* bo cuc phim phu dang ep, "" = khong ep */
static bool drawing;     /* dang ve hinh minh hoa bo cuc: coi nhu du camera */

/* Cac nguon da bi plugin tat tieng (theo UUID). Luu cung scene collection de neu OBS bi
 * tat dot ngot thi lan mo sau van bat tieng lai duoc. */
#define MAX_HELD 64
static struct held {
	char uuid[64];
	bool mute;    /* plugin da tat tieng */
	int monitor;  /* kieu nghe thu (Monitor) truoc khi plugin tat, 0 = plugin khong dung toi */
} held[MAX_HELD];
static int held_count;

static void copy_name(char *dst, const char *src)
{
	snprintf(dst, NAME_LEN, "%s", src ? src : "");
}

static bool is(const char *a, const char *b)
{
	return strcmp(a, b) == 0;
}

/* ------------------------------------------------------------------------ */
/* Hinh hoc                                                                  */

static char phone_layout[16]; /* bo cuc chon tren dien thoai ma chua luu, "" = theo thiet lap */

static void force_layout(const char *layout)
{
	snprintf(forced_layout, sizeof(forced_layout), "%s", layout);
	snprintf(cfg.layout, sizeof(cfg.layout), "%s", *layout ? layout : chosen_layout);
}

/* Bo cuc cua LIVE TikTok Shop mang ten "shop:right", "shop:left"...; cua LIVE thuong thi khong co phan dau */
#define SHOP "shop:"
static bool is_shop(const char *layout)
{
	return strncmp(layout, SHOP, sizeof(SHOP) - 1) == 0;
}

static const char *kind_of(const char *layout)
{
	return is_shop(layout) ? layout + sizeof(SHOP) - 1 : layout;
}

static void canvas_size(float *w, float *h)
{
	struct obs_video_info ovi;
	*w = 1920.0f;
	*h = 1080.0f;
	if (obs_get_video_info(&ovi) && ovi.base_width) {
		*w = (float)ovi.base_width;
		*h = (float)ovi.base_height;
	}
}

static struct box make_box(float x, float y, float w, float h)
{
	struct box b = {x, y, w, h, {0, 0, 0, 0}};
	return b;
}

/* LIVE TikTok Shop: chi co man game, camera van duoc chon san nhung khong hien */
static bool no_cams(void)
{
	return is_shop(cfg.layout);
}

/* Cho luu bo cuc rieng cho n nguoi cua che do dang dung */
static int custom_slot(int n)
{
	return no_cams() ? MAXP + n : n;
}

static int cam_total(void)
{
	if (no_cams())
		return 0;
	int n = drawing ? 2 : 0;
	for (int i = 0; i < MAXP && !drawing; i++)
		n += cam_on[i];
	return n;
}

static bool any_camera(void)
{
	if (no_cams())
		return false;
	if (drawing || order_count == 1)
		return cam_total() > 0;
	for (int i = 0; i < MAXP; i++)
		if (players[i].valid && *players[i].cam)
			return true;
	return false;
}

/* Kieu can bang: moi game mot co, camera nho hon game. 2 nguoi: hang game tren, hang camera duoi. 3 va 4 nguoi:
 * game xep 2 x 2, vi mot hang 3, 4 thi game qua nho; 3 nguoi thi goc con lai danh cho camera.
 * [0..n-1] game, [n..2n-1] camera. */
static void even_boxes(int n, struct box *out)
{
	float W, H;
	canvas_size(&W, &H);
	const float m = cfg.margin, g = cfg.gap, inner = W - 2 * m, tall = H - 2 * m;
	const bool cams = any_camera();

	if (n == 4) {
		const float need = cams ? (ASPECT * (tall - 2 * g) + 1.75f * g) / 1.25f : ASPECT * (tall - g) + g;
		const float all = min(inner, need), w = (all - g) / 2, h = w / ASPECT;
		const float cam_w = (all - 3 * g) / 4, cam_h = cam_w / ASPECT;
		const float x = (W - all) / 2, y = (H - 2 * h - g - (cams ? g + cam_h : 0)) / 2;
		for (int i = 0; i < 4; i++) {
			out[i] = make_box(x + (i % 2) * (w + g), y + (i / 2) * (h + g), w, h);
			out[4 + i] = make_box(x + i * (cam_w + g), y + 2 * (h + g), cam_w, cam_h);
		}
		return;
	}
	if (n == 3) {
		const float all = min(inner, ASPECT * (tall - g) + g), w = (all - g) / 2, h = w / ASPECT;
		const float x = (W - all) / 2, y = (H - 2 * h - g) / 2, x2 = x + w + g, y2 = y + h + g;
		out[0] = make_box(x, y, w, h);
		out[1] = make_box(x2, y, w, h);
		out[2] = make_box(cams ? x : (W - w) / 2, y2, w, h);
		/* camera nam lot trong ngan khung cua goc phai duoi, khong cham vien ngan */
		const float pad = 0.0135f * W;
		const float cam_h = min((h - 2 * pad - g) / 2, (w - 2 * pad - g) / 2 / ASPECT), cam_w = cam_h * ASPECT;
		const float cx = x2 + w / 2, cy = y2 + (h - 2 * cam_h - g) / 2;
		out[3] = make_box(cx - g / 2 - cam_w, cy, cam_w, cam_h);
		out[4] = make_box(cx + g / 2, cy, cam_w, cam_h);
		out[5] = make_box(cx - cam_w / 2, cy + cam_h + g, cam_w, cam_h);
		return;
	}
	const float w = (inner - g) / 2, h = w / ASPECT;
	const float free_h = max(tall - g - h, 0), cam_h = min(0.84f * h, max(free_h - 2 * g, 1)), cam_w = cam_h * ASPECT;
	for (int i = 0; i < 2; i++) {
		const float x = m + i * (w + g);
		out[i] = make_box(x, cams ? m : (H - h) / 2, w, h);
		out[2 + i] = make_box(x + (w - cam_w) / 2, H - m - (free_h + cam_h) / 2, cam_w, cam_h);
	}
}

/* Kieu can bang: cac game bang nhau, camera nam theo cho cua game. TAB doi cho ca game lan camera, vi cac o
 * bang nhau ma chi doi tieng thi nhin nhu bam khong an. */
static bool fixed_places(int n)
{
	return n >= 2 && (is(kind_of(cfg.layout), "even") ||
			  (is(kind_of(cfg.layout), "custom") && cfg.custom_fixed[custom_slot(n)]));
}

/* Thu tu dat camera: kieu can bang thi theo thu tu game, cac kieu khac thi theo danh sach nguoi choi */
static void cam_order(int out[MAXP])
{
	int n = 0;
	if (fixed_places(order_count))
		for (int i = 0; i < order_count; i++)
			out[n++] = order[i];
	for (int p = 0; p < MAXP; p++) {
		bool had = false;
		for (int i = 0; i < n; i++)
			had |= out[i] == p;
		if (!had)
			out[n++] = p;
	}
}

/* Nhung cho LIVE TikTok Shop khac LIVE thuong bo camera. Tra ve false: cu xep nhu LIVE thuong khong camera. */
static bool shop_boxes(int n, struct box *out)
{
	float W, H;
	canvas_size(&W, &H);
	const float m = cfg.margin, g = cfg.gap, inner = W - 2 * m, tall = H - 2 * m;
	if (n == 1) { /* chi khi ca bo scene co dung mot nguoi choi */
		const float w = min(inner, tall * ASPECT) * (H > W ? 1.0f : 0.88f), h = w / ASPECT;
		out[0] = make_box((W - w) / 2, (H - h) / 2, w, h);
		return true;
	}
	if (H > W) { /* khung doc 9:16: xep chong tu tren xuong */
		const float h = min(inner / ASPECT, (tall - (n - 1) * g) / n), w = h * ASPECT;
		const float y = (H - n * h - (n - 1) * g) / 2;
		for (int i = 0; i < n; i++)
			out[i] = make_box((W - w) / 2, y + i * (h + g), w, h);
		return true;
	}
	if (n == 2 && !fixed_places(n)) { /* man chinh o goc tren, man phu o goc duoi doi dien, de len man chinh */
		const bool left = is(kind_of(cfg.layout), "left");
		const float w = min(0.74f * inner, tall * ASPECT), h = w / ASPECT, w2 = 0.41f * inner, h2 = w2 / ASPECT;
		out[0] = make_box(left ? W - m - w : m, m, w, h);
		out[1] = make_box(left ? m : W - m - w2, H - m - h2, w2, h2);
		return true;
	}
	return false;
}

/* Khung theo VI TRI cho che do n nguoi: [0] man chinh, [1..n-1] man phu, [n..2n-1] camera.
 * Rieng 1 nguoi: [0] man chinh, [1..2] camera. */
static void layout_boxes(int n, struct box *out)
{
	float W, H;
	canvas_size(&W, &H);
	const float m = cfg.margin, g = cfg.gap, inner = W - 2 * m;
	const bool left = is(kind_of(cfg.layout), "left");
	const int rows = n - 1;

	if (no_cams())
		for (int i = 0; i < max(n * 2, 3); i++)
			out[i] = make_box(0, 0, 0, 0);
	if (no_cams() && shop_boxes(n, out)) {
		/* xong */
	} else if (n == 1) {
		/* man chinh ap mep tren, hai camera 16:9 ben duoi rong vua bang man chinh: ca khoi kin chieu cao */
		const float main_w = min(inner, ((H - 2 * m - g) * ASPECT + g / 2) / 1.5f), main_h = main_w / ASPECT;
		const float cam_w = (main_w - g) / 2, cam_h = cam_w / ASPECT;
		const float x = (W - main_w) / 2, top = any_camera() ? m : (H - main_h) / 2;
		const bool alone = cam_total() < 2;
		out[0] = make_box(x, top, main_w, main_h);
		out[1] = make_box(alone ? (W - cam_w) / 2 : x, top + main_h + g, cam_w, cam_h);
		out[2] = make_box(x + cam_w + g, top + main_h + g, cam_w, cam_h);
	} else if (fixed_places(n)) {
		even_boxes(n, out);
	} else if (n == 2) {
		/* man chinh o goc tren, man phu ben canh, hai camera hang duoi cung va nho hon man phu */
		const float main_w = 0.65f * (inner - g), main_h = main_w / ASPECT;
		/* man phu nam lot trong ngan khung cua no, khong cham vien ngan */
		const float bay_w = inner - g - main_w, pad = 0.0135f * W;
		const float side_w = bay_w - 2 * pad, side_h = side_w / ASPECT;
		const float top = any_camera() ? m : (H - main_h) / 2;
		const float row_y = m + main_h + g, row_h = H - m - row_y;
		const float cam_h = min(0.84f * side_h, row_h - 2 * g), cam_w = cam_h * ASPECT;
		const float space = (inner - 2 * cam_w) / 3;
		out[0] = make_box(left ? m + bay_w + g : m, top, main_w, main_h);
		out[1] = make_box((left ? m : m + main_w + g) + pad, top + (main_h - side_h) / 2, side_w, side_h);
		for (int i = 0; i < 2; i++)
			out[2 + i] = make_box(m + space + i * (cam_w + space), row_y + (row_h - cam_h) / 2, cam_w, cam_h);
	} else {
		/* chieu cao man chinh sao cho man chinh + cot ben canh (deu 16:9) vua khit be ngang */
		float main_h = (inner - g + ASPECT * (rows - 1) * g / rows) / (ASPECT * (1.0f + 1.0f / rows));
		main_h = min(main_h, H - 2 * m - g - 0.12f * H);
		const float main_w = main_h * ASPECT;
		const float side_w = inner - g - main_w;
		const float side_h = (main_h - (rows - 1) * g) / rows;
		const float top = any_camera() ? m : (H - main_h) / 2;
		const float cam_w = (inner - (n - 1) * g) / n, cam_y = m + main_h + g;

		out[0] = make_box(left ? m + side_w + g : m, top, main_w, main_h);
		for (int i = 1; i < n; i++)
			out[i] = make_box(left ? m : m + main_w + g, top + (i - 1) * (side_h + g), side_w, side_h);
		for (int i = 0; i < n; i++)
			out[n + i] = make_box(m + i * (cam_w + g), cam_y, cam_w, H - m - cam_y);
	}

	if (is(kind_of(cfg.layout), "custom")) {
		const int saved = custom_slot(n);
		for (int i = 0; i < max(n * 2, 3); i++) {
			const struct box *c = &cfg.custom[saved][i];
			if (cfg.has_custom[saved][i])
				out[i] = make_box(c->x * W, c->y * H, c->w * W, c->h * H);
		}
	}
}

/* Cho cat giau cua mot o truoc khi bay vao / sau khi bay ra */
static struct box away_box(const struct box *r, bool cam)
{
	float W, H;
	struct box b = *r; /* giu nguyen phan cat */
	canvas_size(&W, &H);
	const float k = is(cfg.entry, "zoom") ? 0.0f : is(cfg.entry, "both") ? 0.35f : 1.0f;
	b.w = r->w * k;
	b.h = r->h * k;
	b.x = r->x + (r->w - b.w) / 2;
	b.y = r->y + (r->h - b.h) / 2;
	if (is(cfg.entry, "zoom"))
		return b;
	if (cam && r->y + r->h / 2 > H * 0.7f)
		b.y = H + 10;
	else
		b.x = r->x + r->w / 2 < W / 2 ? -b.w - 10 : W + 10;
	return b;
}

static float ease(const char *kind, float t)
{
	if (is(kind, "out"))
		return 1 - powf(1 - t, 4);
	if (is(kind, "back"))
		return 1 + 2.15f * powf(t - 1, 3) + 1.15f * powf(t - 1, 2);
	if (is(kind, "linear"))
		return t;
	return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2;
}

static struct box mix(const struct box *a, const struct box *b, float k)
{
	struct box r = make_box(a->x + (b->x - a->x) * k, a->y + (b->y - a->y) * k, a->w + (b->w - a->w) * k,
				a->h + (b->h - a->h) * k);
	const float c = k < 0 ? 0 : (k > 1 ? 1 : k);
	for (int i = 0; i < 4; i++)
		r.crop[i] = a->crop[i] + (b->crop[i] - a->crop[i]) * c;
	return r;
}

/* ------------------------------------------------------------------------ */
/* Scene item                                                                */

/* Tu tinh khung thay vi doc ma tran cua OBS: ma tran do chi duoc cap nhat khi scene
 * da tung hien thi, nen voi scene chua mo no con bang 0. */
static struct box item_box(obs_sceneitem_t *item)
{
	struct obs_transform_info ti;
	struct obs_sceneitem_crop c;
	obs_sceneitem_get_info2(item, &ti);
	obs_sceneitem_get_crop(item, &c);
	obs_source_t *src = obs_sceneitem_get_source(item);
	const int sw = (int)obs_source_get_width(src), sh = (int)obs_source_get_height(src);
	float w, h;

	if (ti.bounds_type != OBS_BOUNDS_NONE) {
		w = ti.bounds.x;
		h = ti.bounds.y;
	} else if (!sw || !sh) {
		/* luong chua co hinh: coi nhu chiem ca man hinh, bo qua cac manh cat nho */
		if (c.left || c.top || c.right || c.bottom)
			return make_box(0, 0, 0, 0);
		canvas_size(&w, &h);
		return make_box(0, 0, w, h);
	} else {
		w = (sw - c.left - c.right) * fabsf(ti.scale.x);
		h = (sh - c.top - c.bottom) * fabsf(ti.scale.y);
	}
	float x = ti.pos.x, y = ti.pos.y;
	if (ti.alignment & OBS_ALIGN_RIGHT)
		x -= w;
	else if (!(ti.alignment & OBS_ALIGN_LEFT))
		x -= w / 2;
	if (ti.alignment & OBS_ALIGN_BOTTOM)
		y -= h;
	else if (!(ti.alignment & OBS_ALIGN_TOP))
		y -= h / 2;
	struct box b = {x, y, w, h, {(float)c.left, (float)c.top, (float)c.right, (float)c.bottom}};
	return b;
}

/* Phan hinh that su nhin thay: nhu item_box nhung bo vien trong khi nguon nam trong khung gioi han */
static struct box visible_box(obs_sceneitem_t *item)
{
	struct box b = item_box(item);
	struct obs_transform_info ti;
	obs_sceneitem_get_info2(item, &ti);
	obs_source_t *src = obs_sceneitem_get_source(item);
	const float cw = (float)obs_source_get_width(src) - b.crop[0] - b.crop[2];
	const float ch = (float)obs_source_get_height(src) - b.crop[1] - b.crop[3];
	if (cw <= 0 || ch <= 0 || b.w <= 0 || b.h <= 0)
		return b;

	const float kx = b.w / cw, ky = b.h / ch;
	float k;
	switch (ti.bounds_type) {
	case OBS_BOUNDS_SCALE_INNER:
		k = min(kx, ky);
		break;
	case OBS_BOUNDS_SCALE_OUTER:
		k = max(kx, ky);
		break;
	case OBS_BOUNDS_SCALE_TO_WIDTH:
		k = kx;
		break;
	case OBS_BOUNDS_SCALE_TO_HEIGHT:
		k = ky;
		break;
	case OBS_BOUNDS_MAX_ONLY:
		k = min(1.0f, min(kx, ky));
		break;
	default:
		return b;
	}
	const uint32_t al = ti.bounds_alignment;
	const float ax = (al & OBS_ALIGN_LEFT) ? 0.0f : (al & OBS_ALIGN_RIGHT) ? 1.0f : 0.5f;
	const float ay = (al & OBS_ALIGN_TOP) ? 0.0f : (al & OBS_ALIGN_BOTTOM) ? 1.0f : 0.5f;
	const float dx = b.w - cw * k, dy = b.h - ch * k; /* am = hinh tran ra ngoai khung */
	if (dx < 0 && ti.crop_to_bounds) {
		b.crop[0] += -dx * ax / k;
		b.crop[2] += -dx * (1 - ax) / k;
	} else {
		b.x += dx * ax;
		b.w = cw * k;
	}
	if (dy < 0 && ti.crop_to_bounds) {
		b.crop[1] += -dy * ay / k;
		b.crop[3] += -dy * (1 - ay) / k;
	} else {
		b.y += dy * ay;
		b.h = ch * k;
	}
	return b;
}

static void place(obs_sceneitem_t *item, const struct box *r, const char *fit)
{
	struct obs_transform_info ti = {0};
	struct obs_sceneitem_crop c = {(int)(r->crop[0] + 0.5f), (int)(r->crop[1] + 0.5f), (int)(r->crop[2] + 0.5f),
				       (int)(r->crop[3] + 0.5f)};
	const bool tiny = r->w < 2 || r->h < 2;

	if (!obs_sceneitem_get_scene(item))
		return; /* nguoi dung vua xoa item nay */
	vec2_set(&ti.pos, tiny ? -20000.0f : r->x, r->y);
	vec2_set(&ti.scale, 1.0f, 1.0f);
	vec2_set(&ti.bounds, tiny ? 2.0f : r->w, tiny ? 2.0f : r->h);
	ti.alignment = OBS_ALIGN_LEFT | OBS_ALIGN_TOP;
	ti.bounds_alignment = OBS_ALIGN_CENTER;
	ti.crop_to_bounds = is(fit, "fill");
	ti.bounds_type = is(fit, "fill")      ? OBS_BOUNDS_SCALE_OUTER
			 : is(fit, "stretch") ? OBS_BOUNDS_STRETCH
					      : OBS_BOUNDS_SCALE_INNER;

	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_info2(item, &ti);
	obs_sceneitem_set_crop(item, &c);
	obs_sceneitem_defer_update_end(item);
}

struct item_list {
	obs_sceneitem_t *items[MAX_ITEMS]; /* tu duoi len tren */
	int slot[MAX_ITEMS];               /* -1 neu khong phai o cua plugin */
	int count;
	obs_sceneitem_t *map[NSLOT];
	obs_sceneitem_t *back, *front; /* nen va khung cua plugin */
};

static bool collect_item(obs_scene_t *scene, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(scene);
	struct item_list *l = param;
	if (l->count < MAX_ITEMS) {
		l->slot[l->count] = -1;
		l->items[l->count++] = item;
	}
	return true;
}

/* O game chua dung Media, khong chua ca scene nguoi choi: logo, webcam, khung... cua scene do
 * vi vay khong hien o nhieu man, va scene goc khong he bi sua. */
static const char *slot_name(int slot)
{
	const struct player *p = &players[slot % MAXP];
	if (slot >= MAXP)
		return p->cam;
	if (!p->valid)
		return "";
	return *p->media ? p->media : p->game;
}

static int get_tag(obs_sceneitem_t *item)
{
	obs_data_t *ps = obs_sceneitem_get_private_settings(item);
	int tag = (int)obs_data_get_int(ps, TAG);
	obs_data_release(ps);
	return tag;
}

static void set_tag(obs_sceneitem_t *item, int slot)
{
	obs_data_t *ps = obs_sceneitem_get_private_settings(item);
	obs_data_set_int(ps, TAG, slot + 1);
	obs_data_release(ps);
}

static void list_items(obs_scene_t *scene, struct item_list *l)
{
	memset(l, 0, sizeof(*l));
	obs_scene_enum_items(scene, collect_item, l);
	for (int i = 0; i < l->count; i++) {
		const char *id = obs_source_get_unversioned_id(obs_sceneitem_get_source(l->items[i]));
		if (id && is(id, BACK_ID))
			l->back = l->items[i];
		else if (id && is(id, FRAME_ID))
			l->front = l->items[i];
	}
	for (int pass = 0; pass < 2; pass++) {
		for (int s = 0; s < NSLOT; s++) {
			const char *want = slot_name(s);
			for (int i = 0; i < l->count && *want && !l->map[s]; i++) {
				if (l->slot[i] >= 0 || (pass == 0 && get_tag(l->items[i]) != s + 1))
					continue;
				if (is(obs_source_get_name(obs_sceneitem_get_source(l->items[i])), want)) {
					l->map[s] = l->items[i];
					l->slot[i] = s;
				}
			}
		}
	}
}

/* Khoa lai de keo tha cac o trong Preview khong vuong phai khung */
static void sync_frame_item(obs_scene_t *scene, obs_sceneitem_t *item, const char *id, const char *name, bool want)
{
	if (!item && want) {
		obs_source_t *src = obs_source_create(id, name, NULL, NULL);
		item = src ? obs_scene_add(scene, src) : NULL;
		obs_source_release(src);
		if (item && is(id, BACK_ID))
			obs_sceneitem_set_order_position(item, 0);
		if (item)
			obs_sceneitem_set_locked(item, true);
	}
	if (item && obs_sceneitem_visible(item) != want)
		obs_sceneitem_set_visible(item, want);
}

/* Them source con thieu, cat source cu do chinh plugin them ma nay khong con dung. Chi go han
 * scene long (ban 1.1); nguon khac chi an di, vi go item cuoi cung la OBS xoa luon nguon do. */
static void sync_items(obs_scene_t *scene)
{
	struct item_list l;
	list_items(scene, &l);
	for (int i = 0; i < l.count; i++)
		if (l.slot[i] < 0 && get_tag(l.items[i]) > 0) {
			if (obs_scene_from_source(obs_sceneitem_get_source(l.items[i])))
				obs_sceneitem_remove(l.items[i]);
			else
				obs_sceneitem_set_visible(l.items[i], false);
		}
	for (int s = 0; s < NSLOT; s++) {
		if (l.map[s]) {
			set_tag(l.map[s], s);
			continue;
		}
		obs_source_t *src = *slot_name(s) ? obs_get_source_by_name(slot_name(s)) : NULL;
		if (!src)
			continue;
		obs_sceneitem_t *item = obs_scene_add(scene, src);
		if (item) {
			set_tag(item, s);
			obs_sceneitem_set_scale_filter(item, OBS_SCALE_BICUBIC);
		}
		obs_source_release(src);
	}
	sync_frame_item(scene, l.back, BACK_ID, "AOE Nền", cfg.backdrop);
	sync_frame_item(scene, l.front, FRAME_ID, "AOE Khung", cfg.frame);
}

struct stack_job {
	int lead;
	bool lead_over_cams;
	bool lead_under; /* man phu de len man chinh */
};
static struct stack_job stacked; /* thu tu lop dang dung, chi luong UI */

/* Thu tu cac o tu duoi len tren. Phai co du moi slot: o khong hien cung can cho de xep. */
static void stack_rank(const struct stack_job *job, int rank[NSLOT])
{
	bool used[MAXP] = {0};
	int n = 0;
	used[job->lead] = true;
	for (int p = 0; p < MAXP; p++) {
		bool shown = false;
		for (int i = 0; i < order_count; i++)
			shown = shown || order[i] == p;
		if (!shown && !used[p]) {
			used[p] = true;
			rank[n++] = p;
		}
	}
	if (job->lead_under)
		rank[n++] = job->lead;
	for (int p = order_count - 1; p >= 0; p--)
		if (!used[order[p]])
			rank[n++] = order[p];
	for (int pass = 0; pass < 2; pass++) {
		if (pass == job->lead_over_cams) {
			if (!job->lead_under)
				rank[n++] = job->lead;
		} else {
			for (int s = MAXP; s < NSLOT; s++)
				rank[n++] = s;
		}
	}
}

/* Nen luon duoi moi o, khung luon tren moi o. Hinh nguoi dung tu them thi khong dong vao. */
static void restack_frame(obs_scene_t *scene)
{
	struct item_list l;
	int low = -1, high = -1, back = -1, front = -1;
	list_items(scene, &l);
	for (int i = 0; i < l.count; i++) {
		if (l.slot[i] >= 0) {
			low = low < 0 ? i : low;
			high = i;
		}
		if (l.items[i] == l.back)
			back = i;
		if (l.items[i] == l.front)
			front = i;
	}
	if (front >= 0 && front < high)
		obs_sceneitem_set_order_position(l.front, high);
	if (low >= 0 && back > low)
		obs_sceneitem_set_order_position(l.back, low);
}

/* Xep lop cac o cua plugin, giu nguyen vi tri lop cua khung/logo/nen nguoi dung tu them */
static void restack(void *param, obs_scene_t *scene)
{
	const struct stack_job *job = param;
	struct item_list l;
	const int n = NSLOT;
	int rank[NSLOT];
	list_items(scene, &l);
	stack_rank(job, rank);

	int q = 0;
	bool changed = false;
	obs_sceneitem_t *want[MAX_ITEMS];
	for (int i = 0; i < l.count; i++) {
		want[i] = l.items[i];
		if (l.slot[i] < 0)
			continue;
		while (q < n && !l.map[rank[q]])
			q++;
		if (q >= n)
			break;
		want[i] = l.map[rank[q++]];
		changed = changed || want[i] != l.items[i];
	}
	for (int i = 0; changed && i < l.count; i++)
		obs_sceneitem_set_order_position(want[i], i);
	restack_frame(scene);
}

/* ------------------------------------------------------------------------ */
/* Scene dang phat                                                           */

/* O Studio Mode, scene dang phat co the la ban sao rieng cua scene goc */
static obs_source_t *program_source(void)
{
	obs_source_t *out = obs_get_output_source(0);
	if (out && obs_source_get_type(out) == OBS_SOURCE_TYPE_TRANSITION) {
		obs_source_t *active = obs_transition_get_active_source(out);
		obs_source_release(out);
		return active;
	}
	return out;
}

static void program_name(char *name)
{
	obs_source_t *src = program_source();
	copy_name(name, src ? obs_source_get_name(src) : "");
	obs_source_release(src);
}

static bool on_air(void)
{
	char now[NAME_LEN];
	program_name(now);
	return is(now, cfg.scene);
}

/* [0] = scene goc, [1] = ban sao dang phat (neu co). Goi release_targets sau khi dung. */
static bool get_targets(obs_source_t *t[2])
{
	t[0] = obs_get_source_by_name(cfg.scene);
	t[1] = NULL;
	if (!t[0] || !obs_scene_from_source(t[0])) {
		obs_source_release(t[0]);
		t[0] = NULL;
		return false;
	}
	obs_source_t *prog = program_source();
	if (prog && prog != t[0] && is(obs_source_get_name(prog), cfg.scene) && obs_scene_from_source(prog))
		t[1] = prog;
	else
		obs_source_release(prog);
	return true;
}

static void release_targets(obs_source_t *t[2])
{
	obs_source_release(t[0]);
	obs_source_release(t[1]);
}

static bool scene_exists(const char *name)
{
	obs_source_t *src = *name ? obs_get_source_by_name(name) : NULL;
	const bool ok = src && obs_scene_from_source(src) != NULL;
	obs_source_release(src);
	return ok;
}

/* ------------------------------------------------------------------------ */
/* Tu nhan dien nguoi choi va camera                                         */

static bool letter(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (unsigned char)c >= 0x80;
}

/* Vi tri chu CAM / CAMERA / WEBCAM dung rieng thanh mot tu; NULL neu khong co */
static const char *find_cam_word(const char *name, size_t *len)
{
	static const char *const words[] = {"webcam", "camera", "cam"};
	for (size_t w = 0; w < 3; w++) {
		const size_t n = strlen(words[w]);
		for (const char *p = name; *p; p++) {
			if (_strnicmp(p, words[w], n) == 0 && (p == name || !letter(p[-1])) && !letter(p[n])) {
				*len = n;
				return p;
			}
		}
	}
	return NULL;
}

struct media_scan {
	bool captures; /* chap nhan ca capture card, NDI, quay man hinh */
	float best;
	char name[NAME_LEN];
	struct box look;
	float src_w, src_h;
};

static bool is_live_source(obs_source_t *src, bool captures)
{
	const char *id = obs_source_get_unversioned_id(src);
	if (!id)
		return false;
	if (is(id, "ffmpeg_source")) {
		obs_data_t *s = obs_source_get_settings(src);
		/* chua nhap dia chi: scene mau chua dung toi, vi du "Gamer 1" cua XScan Studio */
		const bool live = !obs_data_get_bool(s, "is_local_file") && *obs_data_get_string(s, "input");
		obs_data_release(s);
		return live;
	}
	return captures && (is(id, "ndi_source") || is(id, "dshow_input") || is(id, "decklink-input") ||
			    is(id, "game_capture") || is(id, "window_capture") || is(id, "monitor_capture"));
}

static bool scan_media(obs_scene_t *scene, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(scene);
	struct media_scan *m = param;
	obs_source_t *src = obs_sceneitem_get_source(item);
	size_t len;
	if (!obs_sceneitem_visible(item))
		return true;
	if (obs_sceneitem_is_group(item)) {
		obs_sceneitem_group_enum_items(item, scan_media, m);
	} else if (is_live_source(src, m->captures) && !find_cam_word(obs_source_get_name(src), &len)) {
		const struct box b = item_box(item);
		if (b.w * b.h > m->best) {
			m->best = b.w * b.h;
			m->look = visible_box(item);
			m->src_w = (float)obs_source_get_width(src);
			m->src_h = (float)obs_source_get_height(src);
			copy_name(m->name, obs_source_get_name(src));
		}
	}
	return true;
}

/* Scene cua mot nguoi choi: co mot luong hinh truc tiep chiem it nhat nua man hinh */
static bool player_media(const char *scene_name, bool captures, struct player *out)
{
	float W, H;
	struct media_scan m = {.captures = captures};
	obs_source_t *src = obs_get_source_by_name(scene_name);
	obs_scene_t *scene = src ? obs_scene_from_source(src) : NULL;
	if (scene)
		obs_scene_enum_items(scene, scan_media, &m);
	obs_source_release(src);
	canvas_size(&W, &H);
	copy_name(out->media, m.name);
	memcpy(out->crop, m.look.crop, sizeof(out->crop));
	out->vis_w = m.src_w - m.look.crop[0] - m.look.crop[2];
	out->vis_h = m.src_h - m.look.crop[1] - m.look.crop[3];
	out->stretched = false;
	if (out->vis_w > 0 && out->vis_h > 0 && m.look.w > 0 && m.look.h > 0) {
		out->aspect = m.look.w / m.look.h;
		out->stretched = fabsf(out->aspect * out->vis_h / out->vis_w - 1) > 0.01f;
	}
	return m.best >= W * H * 0.5f;
}

struct cam_search {
	int player;
	wchar_t who[NAME_LEN];
	char result[NAME_LEN];
};

static void to_upper_wide(const char *src, wchar_t *dst)
{
	int n = MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, NAME_LEN);
	if (n > 0)
		CharUpperBuffW(dst, (DWORD)n - 1);
	else
		dst[0] = 0;
}

/* "CAM 2", "Cam Chim Sẻ" -> camera cua nguoi choi tuong ung */
static bool match_cam(void *param, obs_source_t *src)
{
	struct cam_search *cs = param;
	const char *name = obs_source_get_name(src);
	size_t len = 0;
	const char *at = name ? find_cam_word(name, &len) : NULL;
	if (!at || is(name, cfg.scene) || !(obs_source_get_output_flags(src) & OBS_SOURCE_VIDEO))
		return true;

	char rest[NAME_LEN];
	snprintf(rest, sizeof(rest), "%.*s%s", (int)(at - name), name, at + len);
	wchar_t wide[NAME_LEN], *start = wide;
	to_upper_wide(rest, wide);
	while (*start && wcschr(L" -_:.()[]", *start))
		start++;
	size_t n = wcslen(start);
	while (n && wcschr(L" -_:.()[]", start[n - 1]))
		start[--n] = 0;

	/* "cam 1", "CAM1", "Cam 01 - ten": so dung dau, sau no khong dinh lien chu */
	wchar_t *end = start;
	const long number = wcstol(start, &end, 10);
	const bool by_number = iswdigit(start[0]) && !iswalnum(*end) && number == cs->player + 1;
	const bool by_name = n >= 2 && cs->who[0] && (wcsstr(cs->who, start) || wcsstr(start, cs->who));
	if (by_number || by_name) {
		copy_name(cs->result, name);
		return false;
	}
	return true;
}

static bool already_used(const char *game, const char *media, int count)
{
	for (int i = 0; i < count; i++) {
		if (!players[i].valid)
			continue;
		if (is(players[i].game, game) || (*media && is(players[i].media, media)) ||
		    is(players[i].game, media))
			return true;
	}
	return false;
}

/* Dien `players` tu lua chon cua nguoi dung, o nao de "Tu dong" thi lay scene nhan dien duoc */
static void resolve_players(const char *current)
{
	memset(players, 0, sizeof(players));
	for (int i = 0; i < MAXP; i++) {
		obs_source_t *src = NULL;
		if (*cfg.game[i] && !is(cfg.game[i], NONE_VALUE) && !is(cfg.game[i], cfg.scene))
			src = obs_get_source_by_name(cfg.game[i]);
		if (!src)
			continue;
		players[i].valid = true;
		copy_name(players[i].game, cfg.game[i]);
		if (obs_scene_from_source(src))
			player_media(cfg.game[i], true, &players[i]);
		obs_source_release(src);
	}

	char **scenes = obs_frontend_get_scene_names();
	int last_auto = -1;
	for (int pass = 0; pass < 2; pass++) {
		int found = 0;
		for (int i = 0; i < MAXP; i++)
			found += players[i].valid;
		if (pass == 1 && found >= 1)
			break; /* da co luong mang; khong doan them tu webcam, quay man hinh */
		for (char **name = scenes; name && *name; name++) {
			size_t len;
			struct player who = {.valid = true};
			if (is(*name, cfg.scene) || find_cam_word(*name, &len) ||
			    !player_media(*name, pass == 1, &who) || already_used(*name, who.media, MAXP))
				continue;
			int slot = 0;
			while (slot < MAXP && (players[slot].valid || *cfg.game[slot]))
				slot++;
			if (slot >= MAXP) {
				/* nhieu hon 4 scene: luon giu cho cho scene dang xem */
				if (!current || !is(*name, current) || last_auto < 0)
					continue;
				slot = last_auto;
			}
			last_auto = slot;
			copy_name(who.game, *name);
			players[slot] = who;
		}
	}
	bfree(scenes);

	for (int i = 0; i < MAXP; i++) {
		if (is(cfg.cam[i], NONE_VALUE))
			continue;
		if (*cfg.cam[i]) {
			copy_name(players[i].cam, cfg.cam[i]);
			continue;
		}
		struct cam_search cs = {.player = i};
		to_upper_wide(players[i].game, cs.who);
		obs_enum_sources(match_cam, &cs);
		if (!*cs.result)
			obs_enum_scenes(match_cam, &cs);
		copy_name(players[i].cam, cs.result);
	}
}

static int player_count(void)
{
	int n = 0;
	for (int i = 0; i < MAXP; i++)
		n += players[i].valid;
	return n;
}

/* Luong RTMP/SRT cua nguoi choi nay co dang phat hinh khong */
static bool stream_live(const char *name)
{
	bool live = true;
	obs_source_t *src = obs_get_source_by_name(name);
	if (src && is(obs_source_get_unversioned_id(src), "ffmpeg_source")) {
		obs_data_t *s = obs_source_get_settings(src);
		/* hai lua chon nay lam luong chi mo khi len song, nen luc khac khong the biet */
		const bool parked = (obs_data_get_bool(s, "close_when_inactive") ||
				     obs_data_get_bool(s, "restart_on_activate")) &&
				    !obs_source_active(src);
		if (!obs_data_get_bool(s, "is_local_file") && !parked)
			live = obs_source_get_width(src) > 0 &&
			       obs_source_media_get_state(src) == OBS_MEDIA_STATE_PLAYING;
		obs_data_release(s);
	}
	obs_source_release(src);
	return live;
}

static bool player_live(int i)
{
	return stream_live(slot_name(i));
}

struct spare_cam {
	int tier; /* 0: ten co chu CAM va dang phat, 1: ten co chu CAM, 2: webcam / capture card */
	char result[NAME_LEN];
};

static bool find_spare_cam(void *param, obs_source_t *src)
{
	struct spare_cam *sc = param;
	const char *name = obs_source_get_name(src), *id = obs_source_get_unversioned_id(src);
	size_t len;
	if (!name || !id || is(name, cfg.scene) || !(obs_source_get_output_flags(src) & OBS_SOURCE_VIDEO))
		return true;
	if (sc->tier == 2 ? !is(id, "dshow_input") : !find_cam_word(name, &len))
		return true;
	if (sc->tier == 0 && !stream_live(name))
		return true;
	for (int i = 0; i < MAXP; i++)
		if (is(players[i].cam, name) || is(players[i].media, name) || is(players[i].game, name))
			return true;
	copy_name(sc->result, name);
	return false;
}

/* Camera khong trung ten, trung so voi nguoi choi nao (vi du "CAM HỒNG ANH" khi chi co scene BIBI)
 * van dung duoc lam camera thu hai. */
static bool spare_cam_name(int tiers, char *name)
{
	struct spare_cam sc = {0};
	for (; sc.tier < tiers && !*sc.result; sc.tier++) {
		obs_enum_sources(find_spare_cam, &sc);
		if (!*sc.result && sc.tier < 2)
			obs_enum_scenes(find_spare_cam, &sc);
	}
	copy_name(name, sc.result);
	return *name != 0;
}

/* Gan vao cho khong co nguoi choi truoc de o do hien ten cua chinh camera */
static bool take_spare_cam(int main)
{
	int slot = -1;
	for (int pass = 0; pass < 3 && slot < 0; pass++)
		for (int i = 0; i < MAXP && slot < 0; i++)
			if (!cam_on[i] && !*players[i].cam && !is(cfg.cam[i], NONE_VALUE) &&
			    (pass == 0 ? !players[i].valid : pass == 2 || i == main))
				slot = i;
	if (slot < 0 || !spare_cam_name(3, players[slot].cam))
		return false;
	cam_on[slot] = true;
	return true;
}

/* Che do 1 nguoi co hai camera: cua nguoi o man chinh, roi toi camera khac theo thu tu, uu tien cai dang phat */
static void choose_cams(int main)
{
	int n = 0;
	for (int pass = 0; pass < 3; pass++) {
		for (int i = 0; i < MAXP && n < 2; i++) {
			bool ok = *players[i].cam && !cam_on[i];
			for (int k = 0; k < MAXP && ok; k++)
				ok = !cam_on[k] || !is(players[k].cam, players[i].cam);
			if (!ok || (pass == 0 && i != main) || (pass == 1 && !stream_live(players[i].cam)))
				continue;
			cam_on[i] = true;
			n++;
		}
	}
	while (n < 2 && take_spare_cam(main))
		n++;
}

/* Quyet dinh ai duoc hien: man chinh truoc, nhung nguoi con lai giu dung thu tu danh sach.
 * Tu dong: moi nguoi dang phat. Co dinh n nguoi: uu tien nguoi dang phat. */
static void choose_order(int main)
{
	bool take[MAXP] = {0};
	const int count = no_cams() && cfg.count == 1 ? 0 : cfg.count; /* TikTok Shop khong co canh 1 nguoi */
	const int limit = count ? count : MAXP;
	int n = 0;

	if (main < 0 || !players[main].valid) {
		main = -1;
		for (int i = 0; i < MAXP && main < 0; i++)
			if (players[i].valid && player_live(i))
				main = i;
		for (int i = 0; i < MAXP && main < 0; i++)
			if (players[i].valid)
				main = i;
	}
	order_count = 0;
	memset(cam_on, 0, sizeof(cam_on));
	if (main < 0)
		return;
	take[main] = true;
	n = 1;
	for (int i = 0; i < MAXP; i++)
		if (n < limit && !take[i] && players[i].valid && player_live(i))
			take[i] = ++n > 0;
	/* 1 luong thi vao che do 1 nguoi; khong co camera nao thi van chia man, vi chi thu nho mot hinh la vo
	 * nghia. Chua co luong nao
	 * (OBS vua mo, chua kip ket noi) thi coi nhu moi nguoi deu choi. */
	const bool none_live = n == 1 && !player_live(main);
	char spare[NAME_LEN];
	bool has_cam = spare_cam_name(2, spare);
	for (int i = 0; i < MAXP; i++)
		has_cam = has_cam || *players[i].cam;
	has_cam = has_cam && !no_cams();
	for (int i = 0; i < MAXP; i++)
		if (n < limit && (count || (n < 2 && !has_cam) || none_live) && !take[i] && players[i].valid)
			take[i] = ++n > 0;

	order[order_count++] = main;
	for (int i = 0; i < MAXP; i++)
		if (take[i] && i != main)
			order[order_count++] = i;
	if (order_count == 1)
		choose_cams(main);
	else
		memcpy(cam_on, take, sizeof(cam_on));
}

/* ------------------------------------------------------------------------ */
/* Vi tri cac game ben trong mot scene bat ky                                */

struct box_scan {
	float ox, oy, sx, sy;
	int depth;
	bool *have;
	struct box *found;
};

static int slot_showing(const char *name)
{
	for (int s = 0; s < NSLOT; s++)
		if (*slot_name(s) && is(slot_name(s), name))
			return s;
	return -1;
}

static bool scan_boxes(obs_scene_t *scene, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(scene);
	const struct box_scan *bs = param;
	if (!obs_sceneitem_visible(item))
		return true;
	obs_source_t *src = obs_sceneitem_get_source(item);
	struct box b = visible_box(item);
	b.x = bs->ox + b.x * bs->sx;
	b.y = bs->oy + b.y * bs->sy;
	b.w *= bs->sx;
	b.h *= bs->sy;
	if (b.w <= 1 || b.h <= 1)
		return true;

	const int slot = slot_showing(obs_source_get_name(src));
	if (slot >= 0) {
		if (!bs->have[slot] || b.w * b.h > bs->found[slot].w * bs->found[slot].h) {
			bs->have[slot] = true;
			bs->found[slot] = b;
		}
		return true;
	}
	obs_scene_t *inner = obs_group_or_scene_from_source(src);
	const float w = (float)obs_source_get_width(src), h = (float)obs_source_get_height(src);
	if (inner && bs->depth < 3 && w > 0 && h > 0) {
		const float sx = b.w / (w - b.crop[0] - b.crop[2]), sy = b.h / (h - b.crop[1] - b.crop[3]);
		struct box_scan next = {b.x - b.crop[0] * sx, b.y - b.crop[1] * sy, sx, sy,
					bs->depth + 1,        bs->have,             bs->found};
		obs_scene_enum_items(inner, scan_boxes, &next);
	}
	return true;
}

/* Dat game vao mot o ma van trong nhu trong scene cua nguoi choi: cung phan cat, cung ti le */
static struct box dress(int slot, struct box b)
{
	const struct player *p = &players[slot];
	if (slot >= MAXP)
		return b;
	memcpy(b.crop, p->crop, sizeof(b.crop));
	if (!p->stretched || is(cfg.game_fit, "stretch"))
		return b;
	const float a = b.w / b.h;
	if (is(cfg.game_fit, "fill")) {
		const float cx = a < p->aspect ? p->vis_w * (1 - a / p->aspect) / 2 : 0;
		const float cy = a > p->aspect ? p->vis_h * (1 - p->aspect / a) / 2 : 0;
		b.crop[0] += cx;
		b.crop[2] += cx;
		b.crop[1] += cy;
		b.crop[3] += cy;
	} else {
		const float w = min(b.w, b.h * p->aspect), h = min(b.h, b.w / p->aspect);
		b.x += (b.w - w) / 2;
		b.y += (b.h - h) / 2;
		b.w = w;
		b.h = h;
	}
	return b;
}

/* Tra ve nguoi choi hien to nhat trong scene do, -1 neu scene khong co game nao */
static int boxes_in_scene(const char *name, bool have[NSLOT], struct box found[NSLOT])
{
	memset(have, 0, sizeof(bool) * NSLOT);
	obs_source_t *src = *name ? obs_get_source_by_name(name) : NULL;
	obs_scene_t *scene = src ? obs_scene_from_source(src) : NULL;
	if (scene) {
		struct box_scan bs = {0, 0, 1, 1, 0, have, found};
		obs_scene_enum_items(scene, scan_boxes, &bs);
	}
	obs_source_release(src);

	/* Scene cua chinh mot nguoi choi: chi tinh game cua nguoi do */
	for (int p = 0; p < MAXP; p++) {
		if (!players[p].valid || !is(players[p].game, name))
			continue;
		if (!have[p]) {
			float W, H;
			canvas_size(&W, &H);
			found[p] = dress(p, make_box(0, 0, W, H));
		}
		memset(have, 0, sizeof(bool) * NSLOT);
		have[p] = true;
		return p;
	}

	int main = -1;
	for (int p = 0; p < MAXP; p++)
		if (have[p] && (main < 0 || found[p].w * found[p].h > found[main].w * found[main].h))
			main = p;
	return main;
}

/* ------------------------------------------------------------------------ */
/* Trang thai dich                                                           */

/* Khung cuoi cung cua tung slot; shown[s] = false neu slot bi an */
static void home_boxes(bool shown[NSLOT], struct box home[NSLOT])
{
	struct box by_pos[NSLOT];
	const int n = order_count;
	memset(shown, 0, sizeof(bool) * NSLOT);
	if (n < 1)
		return;
	layout_boxes(n, by_pos);
	for (int i = 0; i < n; i++) {
		const int p = order[i];
		shown[p] = true;
		home[p] = dress(p, by_pos[i]);
	}
	int c = n, cams[MAXP];
	cam_order(cams);
	for (int i = 0; i < MAXP; i++) {
		const int p = cams[i];
		if (cam_on[p] && !no_cams()) {
			shown[MAXP + p] = true;
			home[MAXP + p] = by_pos[c++];
		}
	}
}

static void update_view(void);

/* LIVE TikTok Shop: man phu nam de len man chinh thi phai o lop tren */
static bool subs_over_main(void)
{
	struct box b[NSLOT];
	if (!no_cams() || order_count < 2)
		return false;
	layout_boxes(order_count, b);
	for (int i = 1; i < order_count; i++)
		if (b[i].x + 1 < b[0].x + b[0].w && b[0].x + 1 < b[i].x + b[i].w && b[i].y + 1 < b[0].y + b[0].h &&
		    b[0].y + 1 < b[i].y + b[i].h)
			return true;
	return false;
}

static const char *fit_of(int slot)
{
	if (slot >= MAXP)
		return cfg.cam_fit;
	return players[slot].stretched ? "stretch" : cfg.game_fit;
}

/* Dat ngay ve bo cuc, khong hieu ung */
static void snap_home(void)
{
	obs_source_t *t[2];
	bool shown[NSLOT];
	struct box home[NSLOT];
	home_boxes(shown, home);
	if (!order_count || !get_targets(t))
		return;
	struct stack_job job = {order[0], false, subs_over_main()};
	stacked = job;
	for (int k = 0; k < 2; k++) {
		if (!t[k])
			continue;
		struct item_list l;
		obs_scene_atomic_update(obs_scene_from_source(t[k]), restack, &job);
		list_items(obs_scene_from_source(t[k]), &l);
		for (int s = 0; s < NSLOT; s++) {
			if (!l.map[s])
				continue;
			if (shown[s])
				place(l.map[s], &home[s], fit_of(s));
			obs_sceneitem_set_visible(l.map[s], shown[s]);
		}
	}
	release_targets(t);
	update_view();
}

/* ------------------------------------------------------------------------ */
/* Khung, bang ten va nen                                                    */

/* `plan` do luong UI soan, luong render doc duoi `lock`. Moi khung hinh on_tick tinh ra `view`,
 * chi luong render dung, nen luc ve khong can khoa. */
#define MAX_BAYS 2
#define MAX_BLANKS 5
static struct view_plan {
	bool cell[NSLOT];               /* o nay co mat trong bo cuc */
	struct box home[NSLOT];         /* dung khi o khong co nguon, vi du chua gan camera */
	obs_sceneitem_t *item[NSLOT];   /* giu tham chieu */
	int rank[NSLOT];                /* duoi len tren */
	int main;                       /* nguoi o man chinh */
	struct box bay[MAX_BAYS];       /* ngan khung bao quanh cho con trong */
	struct box blank[MAX_BLANKS];   /* cho trong trong ngan, de ve hoa tiet */
	int bays, blanks;
	bool hold;                      /* dang an ten: sap vao, hoac man chinh dang phong to */
	bool names, names_low;
	bool mark;                      /* kieu can bang: to dam ten nguoi dang co tieng */
	bool battle;                    /* lap cho trong bang tranh tran danh */
	float dim;
	bool sub_over;
	struct vec4 color;
	obs_weak_source_t *picture;     /* hinh man chinh, de lam nen mo */
} plan;

static struct {
	bool cell[NSLOT], solid[NSLOT]; /* solid: co nguon that nen che duoc o ben duoi */
	struct box box[NSLOT];
	int rank[NSLOT], main;
	bool names, names_low, mark, battle;
	float dim; /* lop toi phu len hinh nen */
	bool sub_over; /* man phu de len man chinh */
	struct box bay[MAX_BAYS], blank[MAX_BLANKS];
	int bays, blanks;
	struct vec4 color;
	float alpha; /* ten hien dan */
	float open;  /* 1 = bo cuc khong co ngan khung, tranh nen lo ra nhieu nen can sang hon */
	float still; /* thu dung yen mot cho (ngan khung, o khong co nguon): doi man chinh thu gon xong */
	obs_weak_source_t *picture;
} view;

/* Ten nguoi choi da ve san thanh anh xam */
#define NLABEL MAXP
static struct label {
	uint8_t *bits; /* duoi `lock` */
	int w, h;
	uint32_t version;
	char text[NAME_LEN]; /* luong UI */
	int px;
} labels[NLABEL];

/* Chi dung trong ngu canh do hoa */
#define BLUR_STEPS 8
static struct {
	int users;
	gs_effect_t *text;
	gs_texture_t *tex[NLABEL];
	int w[NLABEL], h[NLABEL];
	uint32_t version[NLABEL];
	gs_texrender_t *blur[BLUR_STEPS];
	gs_texture_t *battle;
	bool failed;
} gpu;

static const char *const text_effect =
	"uniform float4x4 ViewProj;\n"
	"uniform texture2d image;\n"
	"uniform float4 tint;\n"
	"sampler_state smooth { Filter = Linear; AddressU = Clamp; AddressV = Clamp; };\n"
	"struct VertData { float4 pos : POSITION; float2 uv : TEXCOORD0; };\n"
	"VertData VSText(VertData v_in) { VertData o; o.pos = mul(float4(v_in.pos.xyz, 1.0), ViewProj);"
	" o.uv = v_in.uv; return o; }\n"
	"float4 PSText(VertData v_in) : TARGET { return float4(tint.rgb, tint.a * image.Sample(smooth, v_in.uv).x); }\n"
	"float4 PSPicture(VertData v_in) : TARGET { return float4(tint.rgb * image.Sample(smooth, v_in.uv).rgb, tint.a); }\n"
	"technique Draw { pass { vertex_shader = VSText(v_in); pixel_shader = PSText(v_in); } }\n"
	"technique Picture { pass { vertex_shader = VSText(v_in); pixel_shader = PSPicture(v_in); } }\n";

static void set_label(int i, const char *text, int px)
{
	struct label *l = &labels[i];
	wchar_t wide[NAME_LEN];
	if (l->px == px && is(l->text, text))
		return;
	copy_name(l->text, text);
	l->px = px;

	uint8_t *bits = NULL;
	int w = 0, h = 0;
	const int len = MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, NAME_LEN) - 1;
	HDC dc = len > 0 ? CreateCompatibleDC(NULL) : NULL;
	if (dc) {
		HFONT font = CreateFontW(-px, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
					 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		HGDIOBJ old_font = SelectObject(dc, font);
		SIZE size = {0};
		GetTextExtentPoint32W(dc, wide, len, &size);
		w = min(size.cx + 2, 4096);
		h = size.cy;
		BITMAPINFO bi = {.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0}};
		uint32_t *pixels = NULL;
		HBITMAP bmp = w > 0 && h > 0 ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&pixels, NULL, 0) : NULL;
		if (bmp && pixels) {
			HGDIOBJ old_bmp = SelectObject(dc, bmp);
			SetTextColor(dc, RGB(255, 255, 255));
			SetBkMode(dc, TRANSPARENT);
			TextOutW(dc, 1, 0, wide, len);
			GdiFlush();
			bits = bmalloc((size_t)w * h);
			for (int k = 0; k < w * h; k++)
				bits[k] = (uint8_t)(pixels[k] >> 8);
			SelectObject(dc, old_bmp);
		}
		if (bmp)
			DeleteObject(bmp);
		SelectObject(dc, old_font);
		DeleteObject(font);
		DeleteDC(dc);
	}

	EnterCriticalSection(&lock);
	uint8_t *old = l->bits;
	l->bits = bits;
	l->w = w;
	l->h = h;
	l->version++;
	LeaveCriticalSection(&lock);
	bfree(old);
}

static void free_labels(void)
{
	for (int i = 0; i < NLABEL; i++)
		bfree(labels[i].bits);
	memset(labels, 0, sizeof(labels));
}

/* Cho nao hinh 16:9 khong lap kin man duoc: gom cho con lai vao hai ngan co khung: 2 nguoi
 * thi quanh man phu va quanh hang camera, 1 nguoi thi hai ben man chinh. 3-4 nguoi cac o da kin man nen khong can. */
static void find_bays(struct view_plan *v)
{
	struct box b[NSLOT];
	float W, H;
	if (no_cams() || is(cfg.layout, "custom") || (order_count > 2 && !fixed_places(order_count)))
		return;
	canvas_size(&W, &H);
	const bool even = fixed_places(order_count);
	if (even && !any_camera())
		return;
	if (even && order_count == 3) {
		layout_boxes(3, b);
		/* ngan khung quanh ba camera, trai het goc phai duoi */
		const struct box corner = make_box(b[1].x, b[2].y, b[1].w, b[2].h), *low = &b[5];
		v->bay[v->bays++] = corner;
		v->blank[v->blanks++] = make_box(corner.x, low->y, low->x - corner.x, low->h);
		v->blank[v->blanks++] = make_box(low->x + low->w, low->y, low->x - corner.x, low->h);
		return;
	}
	if (order_count == 1 || (even && order_count == 4)) {
		layout_boxes(order_count, b);
		const struct box *low = &b[order_count];
		const float w = b[0].x - cfg.gap - cfg.margin;
		const float h = any_camera() ? low->y + low->h - b[0].y : b[0].h;
		if (w < 0.04f * W)
			return;
		for (int i = 0; i < 2; i++) {
			const struct box r = make_box(i ? W - cfg.margin - w : cfg.margin, b[0].y, w, h);
			v->bay[v->bays++] = r;
			v->blank[v->blanks++] = r;
		}
		return;
	}
	layout_boxes(2, b);
	const struct box *main = &b[0], *side = &b[1];
	const float pad = (main->h - side->h) / 2;
	const float bay_x = side->x > main->x ? main->x + main->w + cfg.gap : cfg.margin;
	if (!even) {
		v->bay[v->bays++] = make_box(bay_x, main->y, W - 2 * cfg.margin - cfg.gap - main->w, main->h);
		v->blank[v->blanks++] = make_box(side->x, main->y, side->w, pad);
		v->blank[v->blanks++] = make_box(side->x, side->y + side->h, side->w, pad);
	}
	if (!any_camera())
		return;
	const float y = main->y + main->h + cfg.gap, h = H - cfg.margin - y, right = W - cfg.margin;
	v->bay[v->bays++] = make_box(cfg.margin, y, right - cfg.margin, h);
	v->blank[v->blanks++] = make_box(cfg.margin, y, b[2].x - cfg.margin, h);
	v->blank[v->blanks++] = make_box(b[2].x + b[2].w, y, b[3].x - b[2].x - b[2].w, h);
	v->blank[v->blanks++] = make_box(b[3].x + b[3].w, y, right - b[3].x - b[3].w, h);
}

static void swap_plan(const struct view_plan *next)
{
	EnterCriticalSection(&lock);
	const struct view_plan old = plan;
	plan = *next;
	LeaveCriticalSection(&lock);
	for (int s = 0; s < NSLOT; s++)
		obs_sceneitem_release(old.item[s]);
	obs_weak_source_release(old.picture);
}

static void drop_view(void)
{
	const struct view_plan none = {0};
	swap_plan(&none);
}

/* Giau ten truoc khi cat vao, va suot luc man chinh dang chiem ca man hinh */
static void hold_names(bool hold)
{
	EnterCriticalSection(&lock);
	plan.hold = hold;
	LeaveCriticalSection(&lock);
}

/* "CAM XUÂN THỨ" -> "XUÂN THỨ"; "cam 2" chi co so thi khong co ten */
static void name_from_cam(const char *cam, char *who)
{
	size_t len = 0;
	const char *at = find_cam_word(cam, &len);
	char rest[NAME_LEN];
	copy_name(rest, cam);
	if (at)
		snprintf(rest, sizeof(rest), "%.*s%s", (int)(at - cam), cam, at + len);
	const char *start = rest + strspn(rest, " -_:.()[]0123456789");
	copy_name(who, start);
	for (size_t n = strlen(who); n && strchr(" -_:.()[]", who[n - 1]);)
		who[--n] = 0;
}

/* Soan lai `plan` theo nguoi choi, bo cuc va cai dat hien tai */
static void update_view(void)
{
	struct view_plan next = {0};
	bool shown[NSLOT];
	obs_source_t *t[2];
	float W, H;
	home_boxes(shown, next.home);
	if (order_count < 1 || !get_targets(t))
		return;
	canvas_size(&W, &H);

	struct item_list l;
	list_items(obs_scene_from_source(t[1] ? t[1] : t[0]), &l);
	for (int s = 0; s < NSLOT; s++) {
		next.cell[s] = shown[s] && (s < MAXP || any_camera());
		if (next.cell[s] && l.map[s]) {
			obs_sceneitem_addref(l.map[s]);
			next.item[s] = l.map[s];
		}
	}
	release_targets(t);

	stack_rank(&stacked, next.rank);
	next.main = order[0];
	find_bays(&next);
	next.dim = cfg.back_dim;
	next.sub_over = stacked.lead_under;
	next.battle = cfg.backdrop && is(cfg.back_art, "battle");
	if (next.battle && !any_camera()) /* khong co hang camera thi de mot buc lien ca man */
		next.bays = next.blanks = 0;
	next.names = !is(cfg.names, "none");
	next.names_low = is(cfg.names, "bottom");
	struct box b[NSLOT] = {0};
	if (no_cams() && order_count > 1)
		layout_boxes(order_count, b);
	next.mark = cfg.audio_focus && (fixed_places(order_count) || (b[0].w > 0 && fabsf(b[0].w - b[1].w) < 1));
	vec4_from_rgba(&next.color, cfg.color);
	if (*players[order[0]].media && !next.battle) {
		obs_source_t *src = obs_get_source_by_name(players[order[0]].media);
		if (src && !obs_group_or_scene_from_source(src))
			next.picture = obs_source_get_weak_source(src);
		obs_source_release(src);
	}
	for (int i = 0; i < order_count; i++)
		set_label(order[i], players[order[i]].game, (int)(H * 0.022f));
	for (int p = 0; p < MAXP; p++) {
		char who[NAME_LEN];
		if (!cam_on[p] || shown[p])
			continue;
		copy_name(who, players[p].game);
		if (!*who)
			name_from_cam(players[p].cam, who);
		set_label(p, who, (int)(H * 0.022f));
	}

	EnterCriticalSection(&lock);
	next.hold = plan.hold;
	LeaveCriticalSection(&lock);
	swap_plan(&next);
}

static bool overlap(const struct box *a, const struct box *b)
{
	return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}

static float fade(float alpha, bool show, float dt)
{
	alpha += show ? dt / 0.3f : -dt / 0.12f;
	return alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
}

/* Luong render, dang giu `lock`. Tra ve cac item da bi nguoi dung xoa de nha tham chieu. */
static int tick_view(float dt, obs_sceneitem_t *dead[NSLOT])
{
	int count = 0;
	const bool leaving = anim.active && anim.phase == PHASE_EXIT;
	for (int s = 0; s < NSLOT; s++) {
		obs_sceneitem_t *item = plan.item[s];
		if (item && !obs_sceneitem_get_scene(item)) {
			dead[count++] = item;
			plan.item[s] = item = NULL;
			plan.cell[s] = false;
		}
		view.cell[s] = plan.cell[s];
		view.solid[s] = item != NULL;
		if (anim.active && anim.t[s].used)
			view.box[s] = anim.t[s].cur;
		else if (item)
			view.box[s] = item_box(item);
		else
			view.box[s] = plan.home[s];
		if (item && !obs_sceneitem_visible(item))
			view.cell[s] = false;
	}
	memcpy(view.rank, plan.rank, sizeof(view.rank));
	memcpy(view.bay, plan.bay, sizeof(view.bay));
	memcpy(view.blank, plan.blank, sizeof(view.blank));
	view.bays = plan.bays;
	view.blanks = plan.blanks;
	view.main = plan.main;
	view.names = plan.names;
	view.names_low = plan.names_low;
	view.mark = plan.mark;
	view.battle = plan.battle;
	view.dim = plan.dim;
	view.sub_over = plan.sub_over;
	view.color = plan.color;

	const bool show = !plan.hold && !leaving && (!anim.active || anim.time > anim.duration * 0.5f);
	const struct box *main = &view.box[view.main];
	bool clear = true;
	for (int i = 0; i < view.bays; i++)
		if (anim.active && overlap(main, &view.bay[i]))
			clear = false;
	for (int s = 0; s < NSLOT; s++)
		if (anim.active && view.cell[s] && !view.solid[s] && overlap(main, &view.box[s]))
			clear = false;
	if (plan.hold && !anim.active)
		view.alpha = view.still = 0;
	view.alpha = fade(view.alpha, show, dt);
	view.still = fade(view.still, show && clear, dt);
	view.open = fade(view.open, !view.bays, dt);

	if (view.picture != plan.picture) {
		obs_weak_source_release(view.picture);
		view.picture = plan.picture;
		obs_weak_source_addref(view.picture);
	}
	return count;
}

static void fill(float x, float y, float w, float h, const struct vec4 *color, float alpha)
{
	if (w <= 0 || h <= 0 || alpha <= 0)
		return;
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	struct vec4 c = *color;
	c.w = alpha;
	gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &c);
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0);
	gs_matrix_scale3f(w, h, 1);
	while (gs_effect_loop(solid, "Solid"))
		gs_draw_sprite(NULL, 0, 1, 1);
	gs_matrix_pop();
}

/* To mau phan khong bi cac o nam tren (tu vi tri `above` trong rank) che mat */
static void fill_uncovered(struct box r, int above, float grow, const struct vec4 *color, float alpha)
{
	for (; above < NSLOT; above++) {
		const int s = view.rank[above];
		if (!view.cell[s] || !view.solid[s])
			continue;
		const struct box *c = &view.box[s];
		const float l = c->x - grow, t = c->y - grow, rr = c->x + c->w + grow, b = c->y + c->h + grow;
		if (l >= r.x + r.w || rr <= r.x || t >= r.y + r.h || b <= r.y)
			continue;
		const float top = max(t, r.y), bottom = min(b, r.y + r.h);
		if (top > r.y)
			fill_uncovered(make_box(r.x, r.y, r.w, top - r.y), above + 1, grow, color, alpha);
		if (bottom < r.y + r.h)
			fill_uncovered(make_box(r.x, bottom, r.w, r.y + r.h - bottom), above + 1, grow, color, alpha);
		if (l > r.x)
			fill_uncovered(make_box(r.x, top, l - r.x, bottom - top), above + 1, grow, color, alpha);
		if (rr < r.x + r.w)
			fill_uncovered(make_box(rr, top, r.x + r.w - rr, bottom - top), above + 1, grow, color, alpha);
		return;
	}
	fill(r.x, r.y, r.w, r.h, color, alpha);
}

/* Vien rong `a` den `b` tinh tu mep o ra ngoai */
static void ring(const struct box *r, float a, float b, int above, float grow, const struct vec4 *color, float alpha)
{
	const float t = b - a;
	fill_uncovered(make_box(r->x - b, r->y - b, r->w + 2 * b, t), above, grow, color, alpha);
	fill_uncovered(make_box(r->x - b, r->y + r->h + a, r->w + 2 * b, t), above, grow, color, alpha);
	fill_uncovered(make_box(r->x - b, r->y - a, t, r->h + 2 * a), above, grow, color, alpha);
	fill_uncovered(make_box(r->x + r->w + a, r->y - a, t, r->h + 2 * a), above, grow, color, alpha);
}

static void draw_border(const struct box *r, int above, float u, float alpha)
{
	const float line = 2 * u, thick = 5 * u, grow = thick;
	const float arm = min(0.16f * min(r->w, r->h), 44 * u);
	const struct vec4 dark = {.x = 0.02f, .y = 0.03f, .z = 0.05f, .w = 1};
	struct vec4 dim;
	vec4_mulf(&dim, &view.color, 0.72f);
	ring(r, 0, line, above, grow, &dim, alpha);
	ring(r, line, line + u, above, grow, &dark, alpha * 0.8f);
	/* bon goc day va sang hon */
	for (int k = 0; k < 4; k++) {
		const bool right = k & 1, low = k & 2;
		const float x = right ? r->x + r->w : r->x - thick, y = low ? r->y + r->h : r->y - thick;
		fill_uncovered(make_box(right ? x - arm : x, y, arm + thick, thick), above, grow, &view.color, alpha);
		fill_uncovered(make_box(x, low ? y - arm : y + thick, thick, arm), above, grow, &view.color, alpha);
	}
}

/* Chu canh trai, giua theo chieu doc, tu thu nho cho vua khung */
static void draw_label(int i, const struct box *r, float scale, const struct vec4 *color, float alpha)
{
	if (!gpu.tex[i] || !gpu.text || alpha <= 0 || r->w <= 0)
		return;
	scale = min(scale, min(r->w / gpu.w[i], r->h / gpu.h[i]));
	struct vec4 c = *color;
	c.w = alpha;
	gs_effect_set_vec4(gs_effect_get_param_by_name(gpu.text, "tint"), &c);
	gs_effect_set_texture(gs_effect_get_param_by_name(gpu.text, "image"), gpu.tex[i]);
	gs_matrix_push();
	gs_matrix_translate3f(floorf(r->x), floorf(r->y + (r->h - gpu.h[i] * scale) / 2), 0);
	gs_matrix_scale3f(scale, scale, 1);
	while (gs_effect_loop(gpu.text, "Draw"))
		gs_draw_sprite(gpu.tex[i], 0, gpu.w[i], gpu.h[i]);
	gs_matrix_pop();
}

static const struct vec4 night = {.x = 0.035f, .y = 0.05f, .z = 0.085f, .w = 1};
static const struct vec4 white = {.x = 0.96f, .y = 0.96f, .z = 0.94f, .w = 1};

static void draw_tag(int slot, float u, float alpha)
{
	const struct box *b = &view.box[slot];
	const int i = slot % MAXP;
	if (!gpu.tex[i] || b->w < 80 * u)
		return;
	const bool heard = view.mark && slot == view.main;
	const float scale = slot == view.main || view.mark ? 1.0f : 0.86f;
	const float h = gpu.h[i] * scale + 4 * u, pad = 10 * u, bar = 4 * u;
	const float w = min(gpu.w[i] * scale + 2 * pad + bar, b->w);
	const bool low = slot >= MAXP || view.names_low;
	float y = low ? b->y + b->h - h : b->y;
	/* dang bi man khac bay ngang qua che: bang ten cung phai bi che */
	struct box tag = make_box(b->x, y, w, h);
	int k = 0;
	while (k < NSLOT && view.rank[k] != slot)
		k++;
	for (k++; k < NSLOT; k++)
		if (view.cell[view.rank[k]] && view.solid[view.rank[k]] && overlap(&tag, &view.box[view.rank[k]])) {
			if (!view.sub_over || slot != view.main || !low || tag.y == b->y)
				return;
			tag.y = y = b->y; /* man phu de len goc duoi cua man chinh: dua ten len goc tren */
		}
	fill(b->x, y, w, h, heard ? &view.color : &night, (heard ? 1 : 0.8f) * alpha);
	fill(b->x, y, bar, h, &view.color, alpha);
	const struct box in = make_box(b->x + bar + pad, y, w - bar - 2 * pad, h);
	draw_label(i, &in, scale, heard ? &night : &white, alpha);
}

/* Ngan khung nam duoi cac o: chi to phan khong bi o nao che */
static void draw_bay(const struct box *r, float u, float alpha)
{
	if (!view.battle) /* tranh tran danh da nam san o lop nen */
		fill_uncovered(*r, 0, 0, &night, 0.5f * alpha);
	draw_border(r, 0, u, alpha);
}

/* Hoa tiet nho giua cho trong: hinh thoi va hai net manh */
static void draw_ornament(const struct box *r, float u, float alpha)
{
	const float x = r->x + r->w / 2, y = r->y + r->h / 2, d = 11 * u;
	const float len = min(r->w * 0.3f, 150 * u);
	fill(x - 1.4f * d - len, y - u, len, 2 * u, &view.color, 0.45f * alpha);
	fill(x + 1.4f * d, y - u, len, 2 * u, &view.color, 0.45f * alpha);
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0);
	gs_matrix_rotaa4f(0, 0, 1, (float)M_PI / 4);
	fill(-d / 2, -d / 2, d, d, &view.color, 0.85f * alpha);
	gs_matrix_pop();
}

static void prepare_gpu(void)
{
	if (!gpu.text && !gpu.failed) {
		char *error = NULL;
		gpu.text = gs_effect_create(text_effect, "aoe-multiview-text", &error);
		gpu.failed = !gpu.text;
		if (gpu.failed)
			warn("Không vẽ được chữ: %s", error ? error : "?");
		bfree(error);
	}
	EnterCriticalSection(&lock);
	for (int i = 0; i < NLABEL; i++) {
		if (gpu.version[i] == labels[i].version)
			continue;
		const uint8_t *data = labels[i].bits;
		gs_texture_destroy(gpu.tex[i]);
		gpu.tex[i] = data ? gs_texture_create(labels[i].w, labels[i].h, GS_R8, 1, &data, 0) : NULL;
		gpu.w[i] = labels[i].w;
		gpu.h[i] = labels[i].h;
		gpu.version[i] = labels[i].version;
	}
	LeaveCriticalSection(&lock);
}

/* Tranh tran danh: mot buc, moi cho trong cat lay mot goc hop voi hinh dang cua no */
static const unsigned char battle_jpg[] = {
#embed "hinh/tran-danh.jpg"
};

/* Giai nen bang WIC co san trong Windows; goi trong ngu canh do hoa */
static gs_texture_t *load_battle(void)
{
	const bool com = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED));
	IWICImagingFactory *f = NULL;
	IWICStream *stream = NULL;
	IWICBitmapDecoder *decoder = NULL;
	IWICBitmapFrameDecode *frame = NULL;
	IWICFormatConverter *image = NULL;
	gs_texture_t *tex = NULL;
	UINT w = 0, h = 0;
	if (SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory,
				       (void **)&f)) &&
	    SUCCEEDED(IWICImagingFactory_CreateStream(f, &stream)) &&
	    SUCCEEDED(IWICStream_InitializeFromMemory(stream, (BYTE *)battle_jpg, sizeof(battle_jpg))) &&
	    SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(f, (IStream *)stream, NULL,
								 WICDecodeMetadataCacheOnDemand, &decoder)) &&
	    SUCCEEDED(IWICBitmapDecoder_GetFrame(decoder, 0, &frame)) &&
	    SUCCEEDED(IWICImagingFactory_CreateFormatConverter(f, &image)) &&
	    SUCCEEDED(IWICFormatConverter_Initialize(image, (IWICBitmapSource *)frame, &GUID_WICPixelFormat32bppBGRA,
						     WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom)) &&
	    SUCCEEDED(IWICFormatConverter_GetSize(image, &w, &h)) && w && h) {
		uint8_t *bits = bmalloc((size_t)w * h * 4);
		const uint8_t *data = bits;
		if (SUCCEEDED(IWICFormatConverter_CopyPixels(image, NULL, w * 4, w * h * 4, bits)))
			tex = gs_texture_create(w, h, GS_BGRA, 1, &data, 0);
		bfree(bits);
	}
	if (!tex)
		warn("Không mở được tranh nền trận đánh");
	if (image)
		IWICFormatConverter_Release(image);
	if (frame)
		IWICBitmapFrameDecode_Release(frame);
	if (decoder)
		IWICBitmapDecoder_Release(decoder);
	if (stream)
		IWICStream_Release(stream);
	if (f)
		IWICImagingFactory_Release(f);
	if (com)
		CoUninitialize();
	return tex;
}

/* Lap kin khung r bang tranh, giu ti le, lay diem (fx, fy) cua tranh lam tam */
static void draw_battle(const struct box *r, float fx, float fy, float light, float alpha)
{
	if (!gpu.battle || !gpu.text || r->w < 1 || r->h < 1 || alpha <= 0)
		return;
	const float tw = (float)gs_texture_get_width(gpu.battle), th = (float)gs_texture_get_height(gpu.battle);
	const float k = max(r->w / tw, r->h / th);
	const float w = max(floorf(r->w / k), 1), h = max(floorf(r->h / k), 1);
	const float x = min(max(fx * tw - w / 2, 0), tw - w), y = min(max(fy * th - h / 2, 0), th - h);
	struct vec4 c;
	vec4_set(&c, light, light, light, alpha);
	gs_effect_set_vec4(gs_effect_get_param_by_name(gpu.text, "tint"), &c);
	gs_effect_set_texture(gs_effect_get_param_by_name(gpu.text, "image"), gpu.battle);
	gs_matrix_push();
	gs_matrix_translate3f(r->x, r->y, 0);
	gs_matrix_scale3f(r->w / w, r->h / h, 1);
	while (gs_effect_loop(gpu.text, "Picture"))
		gs_draw_sprite_subregion(gpu.battle, 0, (uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h);
	gs_matrix_pop();
}

static void draw_battle_bay(const struct box *r, float W, float alpha)
{
	const float shape = r->w / r->h;
	if (shape < 0.6f && r->x + r->w / 2 < W / 2)
		draw_battle(r, 0.1f, 0.5f, 0.65f, alpha); /* tuong cuoi ngua va co */
	else if (shape < 0.6f)
		draw_battle(r, 0.845f, 0.5f, 0.65f, alpha); /* thap canh cong thanh */
	else if (shape > 3)
		draw_battle(r, 0.5f, 0.52f, 0.65f, alpha); /* toan canh tran danh */
	else
		draw_battle(r, 0.66f, 0.5f, 0.65f, alpha); /* cong thanh, voi chien */
}

static void begin_draw(void)
{
	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
}

static void frame_render(void *data, gs_effect_t *effect)
{
	UNUSED_PARAMETER(data);
	UNUSED_PARAMETER(effect);
	float W, H;
	canvas_size(&W, &H);
	const float u = H / 1080.0f;
	prepare_gpu();
	begin_draw();
	for (int i = 0; i < view.bays; i++)
		draw_bay(&view.bay[i], u, view.still);
	for (int i = 0; i < view.blanks && !view.battle; i++)
		draw_ornament(&view.blank[i], u, view.still);
	for (int i = 0; i < NSLOT; i++) {
		const int s = view.rank[i];
		if (view.cell[s] && view.box[s].w > 4 && view.box[s].h > 4)
			draw_border(&view.box[s], i + 1, u, view.solid[s] ? 1.0f : view.still);
	}
	for (int s = 0; s < NSLOT && view.names; s++)
		if (view.cell[s])
			draw_tag(s, u, view.solid[s] ? view.alpha : view.still);
	gs_blend_state_pop();
}

/* Thu nho dan roi phong to dan hinh man chinh: ra nen mo ma gan nhu khong ton GPU */
static gs_texture_t *blurred_picture(void)
{
	static const int width[BLUR_STEPS] = {960, 480, 240, 120, 60, 30, 60, 120};
	static bool nested;
	obs_source_t *src = nested ? NULL : obs_weak_source_get_source(view.picture);
	const uint32_t cx = obs_source_get_width(src), cy = obs_source_get_height(src);
	gs_texture_t *tex = NULL;
	gs_effect_t *plain = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	if (!src || !cx || !cy) {
		obs_source_release(src);
		return NULL;
	}
	nested = true;
	for (int i = 0; i < BLUR_STEPS; i++) {
		const int w = width[i], h = w * 9 / 16;
		struct vec4 clear = {0};
		if (!gpu.blur[i])
			gpu.blur[i] = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		gs_texrender_reset(gpu.blur[i]);
		gs_blend_state_push();
		gs_enable_blending(false);
		if (gs_texrender_begin(gpu.blur[i], w, h)) {
			gs_clear(GS_CLEAR_COLOR, &clear, 0, 0);
			if (i == 0) {
				gs_ortho(0, (float)cx, 0, (float)cy, -100, 100);
				obs_source_video_render(src);
			} else if (tex) {
				gs_ortho(0, (float)w, 0, (float)h, -100, 100);
				gs_effect_set_texture(gs_effect_get_param_by_name(plain, "image"), tex);
				while (gs_effect_loop(plain, "Draw"))
					gs_draw_sprite(tex, 0, w, h);
			}
			gs_texrender_end(gpu.blur[i]);
			tex = gs_texrender_get_texture(gpu.blur[i]);
		}
		gs_blend_state_pop();
	}
	nested = false;
	obs_source_release(src);
	return tex;
}

static void back_render(void *data, gs_effect_t *effect)
{
	UNUSED_PARAMETER(data);
	UNUSED_PARAMETER(effect);
	float W, H;
	canvas_size(&W, &H);
	gs_texture_t *tex = view.battle ? NULL : blurred_picture();
	prepare_gpu();
	begin_draw();
	fill(0, 0, W, H, &night, 1);
	/* nen phai toi hon hinh game de nguoi xem khong bi choi */
	if (view.battle) {
		const struct box all = make_box(0, 0, W, H);
		draw_battle(&all, 0.6f, 0.5f, 0.3f + 0.35f * view.open, 1);
		for (int i = 0; i < view.bays; i++)
			draw_battle_bay(&view.bay[i], W, view.still);
		fill(0, 0, W, H, &night, view.dim);
	}
	if (tex) {
		gs_effect_t *plain = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_effect_set_texture(gs_effect_get_param_by_name(plain, "image"), tex);
		while (gs_effect_loop(plain, "Draw"))
			gs_draw_sprite(tex, 0, (uint32_t)W, (uint32_t)H);
		fill(0, 0, W, H, &night, view.dim);
	}
	for (int s = 0; s < NSLOT; s++) /* o chua co hinh van ra mot o, khong phai lo thung */
		if (view.cell[s])
			fill(view.box[s].x, view.box[s].y, view.box[s].w, view.box[s].h, &night,
			     view.solid[s] ? 0.9f : 0.9f * view.still);
	gs_blend_state_pop();
}

static const char *back_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "AOE Multiview: nền";
}

static const char *frame_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "AOE Multiview: khung";
}

static void *frame_create(obs_data_t *s, obs_source_t *source)
{
	UNUSED_PARAMETER(s);
	obs_enter_graphics();
	if (!gpu.users++)
		gpu.battle = load_battle();
	obs_leave_graphics();
	return source;
}

static void frame_destroy(void *data)
{
	UNUSED_PARAMETER(data);
	obs_enter_graphics();
	if (--gpu.users == 0) {
		gs_effect_destroy(gpu.text);
		gs_texture_destroy(gpu.battle);
		for (int i = 0; i < NLABEL; i++)
			gs_texture_destroy(gpu.tex[i]);
		for (int i = 0; i < BLUR_STEPS; i++)
			gs_texrender_destroy(gpu.blur[i]);
		memset(&gpu, 0, sizeof(gpu));
	}
	obs_leave_graphics();
}

static uint32_t frame_width(void *data)
{
	UNUSED_PARAMETER(data);
	float W, H;
	canvas_size(&W, &H);
	return (uint32_t)W;
}

static uint32_t frame_height(void *data)
{
	UNUSED_PARAMETER(data);
	float W, H;
	canvas_size(&W, &H);
	return (uint32_t)H;
}

static void register_frame_sources(void)
{
	static struct obs_source_info si = {
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_DO_NOT_DUPLICATE |
				OBS_SOURCE_CAP_DISABLED,
		.create = frame_create,
		.destroy = frame_destroy,
		.get_width = frame_width,
		.get_height = frame_height,
	};
	si.id = BACK_ID;
	si.get_name = back_name;
	si.video_render = back_render;
	obs_register_source(&si);
	si.id = FRAME_ID;
	si.get_name = frame_name;
	si.video_render = frame_render;
	obs_register_source(&si);
}

/* ------------------------------------------------------------------------ */
/* Hieu ung                                                                  */

static void clear_anim(void)
{
	obs_sceneitem_t *old[NSLOT * 2];
	int n = 0;
	EnterCriticalSection(&lock);
	for (int s = 0; s < NSLOT; s++)
		for (int k = 0; k < 2; k++)
			if (anim.t[s].items[k])
				old[n++] = anim.t[s].items[k];
	memset(&anim, 0, sizeof(anim));
	LeaveCriticalSection(&lock);
	while (n)
		obs_sceneitem_release(old[--n]);
}

static bool anim_running(enum phase *phase)
{
	EnterCriticalSection(&lock);
	const bool active = anim.active;
	if (phase)
		*phase = anim.phase;
	LeaveCriticalSection(&lock);
	return active;
}

/* Khung dang hien thi cua tung slot, ke ca khi hieu ung dang chay do */
static void current_boxes(bool have[NSLOT], struct box now[NSLOT])
{
	memset(have, 0, sizeof(bool) * NSLOT);
	EnterCriticalSection(&lock);
	const bool active = anim.active;
	for (int s = 0; active && s < NSLOT; s++) {
		have[s] = anim.t[s].used;
		now[s] = anim.t[s].cur;
	}
	LeaveCriticalSection(&lock);
	obs_source_t *t[2];
	if (active || !get_targets(t))
		return;
	struct item_list l;
	list_items(obs_scene_from_source(t[0]), &l);
	for (int s = 0; s < NSLOT; s++) {
		if (l.map[s] && obs_sceneitem_visible(l.map[s])) {
			have[s] = true;
			now[s] = item_box(l.map[s]);
		}
	}
	release_targets(t);
}

/* from/to: khung dau va cuoi. Slot co from ma khong co to se bay ra roi an di, va nguoc lai. */
static void start_anim(enum phase phase, const bool has_from[NSLOT], const struct box from[NSLOT],
		       const bool has_to[NSLOT], const struct box to[NSLOT], int lead, const char *goal, bool seamless)
{
	struct animation next = {.active = true, .phase = phase, .serial = ++serial, .seamless = seamless};
	struct item_list l[2] = {0};
	obs_source_t *t[2];
	if (!get_targets(t))
		return;
	for (int k = 0; k < 2; k++)
		if (t[k])
			list_items(obs_scene_from_source(t[k]), &l[k]);

	next.duration = cfg.duration;
	copy_name(next.goal, goal);
	snprintf(next.easing, sizeof(next.easing), "%s", cfg.easing);

	for (int s = 0; s < NSLOT; s++) {
		struct track *tr = &next.t[s];
		if ((!has_from[s] && !has_to[s]) || (!l[0].map[s] && !l[1].map[s]))
			continue;
		tr->used = true;
		snprintf(tr->fit, sizeof(tr->fit), "%s", fit_of(s));
		tr->hide_after = !has_to[s];
		tr->to = has_to[s] ? to[s] : away_box(&from[s], s >= MAXP);
		tr->from = has_from[s] ? from[s] : away_box(&to[s], s >= MAXP);
		tr->cur = tr->from;
		if (s != lead) {
			int step = s >= MAXP ? s - MAXP + 1 : 0;
			for (int p = 0; s < MAXP && p < order_count; p++)
				if (order[p] == s)
					step = p;
			tr->delay = step * cfg.stagger;
		}
		for (int k = 0; k < 2; k++) {
			obs_sceneitem_t *item = l[k].map[s];
			if (!item)
				continue;
			obs_sceneitem_addref(item);
			tr->items[k] = item;
			place(item, &tr->from, fit_of(s)); /* dat truoc roi moi cho hien */
			obs_sceneitem_set_visible(item, true);
		}
	}
	release_targets(t);

	clear_anim();
	EnterCriticalSection(&lock);
	anim = next;
	plan.hold = false;
	LeaveCriticalSection(&lock);
	update_view();
}

static bool anim_is(uint32_t id)
{
	EnterCriticalSection(&lock);
	const bool same = anim.active && anim.serial == id;
	LeaveCriticalSection(&lock);
	return same;
}

static void restack_targets(int lead, bool over_cams, bool under)
{
	obs_source_t *t[2];
	struct stack_job job = {lead, over_cams, under};
	stacked = job;
	if (!get_targets(t))
		return;
	for (int k = 0; k < 2; k++)
		if (t[k])
			obs_scene_atomic_update(obs_scene_from_source(t[k]), restack, &job);
	release_targets(t);
}

/* ------------------------------------------------------------------------ */
/* Cat scene                                                                 */

static void set_transition(const char *name, bool want_cut)
{
	struct obs_frontend_source_list list = {0};
	obs_frontend_get_transitions(&list);
	for (size_t i = 0; i < list.sources.num; i++) {
		obs_source_t *t = list.sources.array[i];
		if (want_cut ? is(obs_source_get_unversioned_id(t), "cut_transition")
			     : is(obs_source_get_name(t), name)) {
			obs_frontend_set_current_transition(t);
			break;
		}
	}
	obs_frontend_source_list_free(&list);
}

static void schedule_settle(float wait, bool reset, const char *transition)
{
	EnterCriticalSection(&lock);
	settle.active = true;
	settle.queued = false;
	settle.reset = reset;
	settle.time = wait;
	copy_name(settle.transition, transition);
	LeaveCriticalSection(&lock);
}

/* seamless: hai scene dang hien cung mot game o cung vi tri nen cat thang la lien mach.
 * Neu khong (vi du tu scene TVC) thi dung transition nguoi dung dang chon. */
static bool cut_to(const char *name, bool seamless, bool reset)
{
	char restore[NAME_LEN];
	float wait = SETTLE_TIME;
	obs_source_t *src = obs_get_source_by_name(name);
	if (!src)
		return false;

	EnterCriticalSection(&lock);
	copy_name(restore, settle.active ? settle.transition : "");
	settle.active = false;
	LeaveCriticalSection(&lock);

	if (!seamless) {
		if (*restore)
			set_transition(restore, false);
		*restore = 0;
		wait += obs_frontend_get_transition_duration() / 1000.0f;
	} else {
		obs_source_t *now = obs_frontend_get_current_transition();
		if (now && !is(obs_source_get_unversioned_id(now), "cut_transition")) {
			copy_name(restore, obs_source_get_name(now));
			set_transition(NULL, true);
		}
		obs_source_release(now);
	}
	obs_frontend_set_current_scene(src);
	obs_source_release(src);

	schedule_settle(wait, reset, restore);
	return true;
}

static void release_audio(void);

static void finish_settle(void)
{
	char restore[NAME_LEN];
	EnterCriticalSection(&lock);
	const bool due = settle.active && settle.time <= 0;
	const bool reset = settle.reset;
	copy_name(restore, settle.transition);
	if (due)
		settle.active = false;
	settle.queued = false;
	LeaveCriticalSection(&lock);
	if (!due)
		return;
	if (*restore)
		set_transition(restore, false);
	if (reset && !on_air()) {
		release_audio(); /* doi den luc nay de tieng cac man khac khong lot vao luc dang chuyen */
		force_layout("");
		snap_home();     /* lan sau bam thang vao scene van thay dung bo cuc */
	}
}

static void task_settle(void *param)
{
	UNUSED_PARAMETER(param);
	if (ready)
		finish_settle();
}

/* ------------------------------------------------------------------------ */
/* Am thanh                                                                  */

struct audio_set {
	obs_source_t *src[MAX_HELD]; /* giu tham chieu */
	int count;
	int depth;
};

static bool audio_has(const struct audio_set *a, const char *uuid)
{
	for (int i = 0; i < a->count; i++)
		if (is(obs_source_get_uuid(a->src[i]), uuid))
			return true;
	return false;
}

static void collect_audio(struct audio_set *a, obs_source_t *src);

static bool collect_item_audio(obs_scene_t *scene, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(scene);
	if (obs_sceneitem_visible(item))
		collect_audio(param, obs_sceneitem_get_source(item));
	return true;
}

/* Moi nguon co tieng ben trong src, ke ca trong scene / group long nhau */
static void collect_audio(struct audio_set *a, obs_source_t *src)
{
	obs_scene_t *inner = obs_group_or_scene_from_source(src);
	if (inner) {
		if (a->depth < 4) {
			a->depth++;
			obs_scene_enum_items(inner, collect_item_audio, a);
			a->depth--;
		}
	} else if ((obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) && a->count < MAX_HELD &&
		   !audio_has(a, obs_source_get_uuid(src))) {
		a->src[a->count++] = obs_source_get_ref(src);
	}
}

static void collect_named(struct audio_set *a, const char *name)
{
	obs_source_t *src = *name ? obs_get_source_by_name(name) : NULL;
	if (src)
		collect_audio(a, src);
	obs_source_release(src);
}

static void free_audio(struct audio_set *a)
{
	while (a->count)
		obs_source_release(a->src[--a->count]);
}

/* Camera co dang nam trong scene cua nguoi choi (tuc binh thuong van nghe thay) khong.
 * Neu khong thi nhieu man cung khong phat no: luong camera hay kem tieng game, nghe se bi lap. */
static bool cam_heard(int cam_slot, int player)
{
	struct audio_set scene = {0}, cam = {0};
	bool heard = false;
	collect_named(&scene, players[player].game);
	collect_named(&cam, players[cam_slot].cam);
	for (int i = 0; i < cam.count; i++)
		heard = heard || audio_has(&scene, obs_source_get_uuid(cam.src[i]));
	free_audio(&scene);
	free_audio(&cam);
	return heard;
}

/* OBS van dua tieng ra tai nghe (Monitor) ke ca khi nguon da tat tieng, mien la no dang hien.
 * Vi vay phai tat ca hai, neu khong nguoi dang live se nghe nhieu game chong len nhau. */
static void hold_source(obs_source_t *src)
{
	const char *uuid = obs_source_get_uuid(src);
	const bool mute = !obs_source_muted(src);
	const int monitor = monitor_kind(src);
	int i = 0;
	if (!mute && !monitor)
		return;
	while (i < held_count && !is(held[i].uuid, uuid))
		i++;
	if (i >= MAX_HELD)
		return;
	if (i == held_count) {
		memset(&held[i], 0, sizeof(held[i]));
		snprintf(held[i].uuid, sizeof(held[i].uuid), "%s", uuid);
		held_count++;
	}
	if (mute) {
		held[i].mute = true;
		obs_source_set_muted(src, true);
	}
	if (monitor) {
		held[i].monitor = monitor;
		set_monitor_kind(src, 0);
	}
}

static void restore_held(const struct held *h)
{
	obs_source_t *src = obs_get_source_by_uuid(h->uuid);
	/* Monitor truoc: nguon "chi nghe" cua OBS 32 khong duoc lot ra phan phat */
	if (src && h->monitor)
		set_monitor_kind(src, h->monitor);
	if (src && h->mute)
		obs_source_set_muted(src, false);
	obs_source_release(src);
}

static void set_media_muted(int player, bool muted)
{
	const struct player *p = &players[player];
	obs_source_t *src = obs_get_source_by_name(*p->media ? p->media : p->game);
	if (src && !obs_scene_from_source(src) && obs_source_muted(src) != muted)
		obs_source_set_muted(src, muted);
	obs_source_release(src);
}

/* Chi de tieng cua mot nguoi choi, tat tieng (game va camera) cua nhung nguoi khac.
 * Nguon dung chung voi man chinh (mic, nhac nen...) khong bi dung toi. */
static void focus_audio(int player)
{
	if (!cfg.audio_focus || player < 0)
		return;
	struct audio_set keep = {0}, others = {0};
	collect_named(&keep, slot_name(player));
	collect_named(cam_heard(player, player) ? &keep : &others, slot_name(player + MAXP));
	for (int i = 0; i < order_count; i++) {
		if (order[i] == player)
			continue;
		collect_named(&others, slot_name(order[i]));
		collect_named(&others, slot_name(order[i] + MAXP));
	}
	for (int i = 0; i < MAXP && order_count == 1; i++)
		if (cam_on[i] && i != player)
			collect_named(cam_heard(i, player) ? &keep : &others, slot_name(i + MAXP));

	for (int i = held_count - 1; i >= 0; i--) {
		if (audio_has(&others, held[i].uuid) && !audio_has(&keep, held[i].uuid))
			continue;
		restore_held(&held[i]);
		held[i] = held[--held_count];
	}
	for (int i = 0; i < others.count; i++)
		if (!audio_has(&keep, obs_source_get_uuid(others.src[i])))
			hold_source(others.src[i]);
	set_media_muted(player, false);
	free_audio(&keep);
	free_audio(&others);
}

static void release_held(void)
{
	while (held_count)
		restore_held(&held[--held_count]);
}

/* Ve lai binh thuong: bat tieng game cua moi nguoi choi de chuyen sang scene nao cung co tieng.
 * Camera va nguon khac thi chi bat lai cai nao do chinh plugin tat. */
static void release_audio(void)
{
	release_held();
	for (int i = 0; cfg.audio_focus && i < MAXP; i++)
		if (players[i].valid)
			set_media_muted(i, false);
}

/* ------------------------------------------------------------------------ */
/* Dieu khien                                                                */

static void enter(const char *from_scene)
{
	bool has_from[NSLOT], shown[NSLOT];
	struct box from[NSLOT], home[NSLOT];

	const int before = order_count ? order[0] : -1;
	resolve_players(from_scene);
	if (player_count() < 1) {
		warn("Chưa nhận diện được người chơi nào. Mở Tools > AOE Multiview để chọn.");
		return;
	}
	obs_source_t *src = obs_get_source_by_name(cfg.scene);
	obs_scene_t *created = src ? NULL : obs_scene_create(cfg.scene);
	obs_scene_t *scene = src ? obs_scene_from_source(src) : created;
	const int seen = boxes_in_scene(from_scene, has_from, from);
	choose_order(seen >= 0 ? seen : before);
	if (scene)
		sync_items(scene); /* sau choose_order: camera thu hai cua che do 1 nguoi chi biet tu day */
	else
		warn("Tên \"%s\" đang được một nguồn khác dùng.", cfg.scene);
	obs_source_release(src);
	obs_scene_release(created);
	if (!scene)
		return;

	home_boxes(shown, home);
	for (int s = 0; s < NSLOT; s++)
		has_from[s] = has_from[s] && (shown[s] || s == seen);

	clear_anim();
	expanded = false;
	restack_targets(order[0], false, subs_over_main());

	/* Xep san khung xuat phat luc scene chua len song, roi moi cat sang */
	obs_source_t *t[2];
	if (!get_targets(t))
		return;
	struct item_list l;
	list_items(obs_scene_from_source(t[0]), &l);
	for (int s = 0; s < NSLOT; s++) {
		if (!l.map[s])
			continue;
		if (has_from[s] || shown[s]) {
			struct box b = has_from[s] ? from[s] : away_box(&home[s], s >= MAXP);
			place(l.map[s], &b, fit_of(s));
		}
		obs_sceneitem_set_visible(l.map[s], has_from[s] || shown[s]);
	}
	release_targets(t);

	focus_audio(order[0]);
	hold_names(true);
	if (cut_to(cfg.scene, seen >= 0, false)) {
		copy_name(prev_scene, from_scene);
		inside = true;
		start_anim(PHASE_ENTER, has_from, from, shown, home, order[0], "", false);
	}
}

/* Dang o scene nhieu man: chay ve bo cuc hien tai tu bat ky trang thai nao */
/* swap: vua doi man chinh. Hai man dang de nhau phai doi ca lop: doi luc chung ngang co, o giua duong bay,
 * chu doi ngay tu dau thi man dang nho bien mat sau man to. */
static void go_home_as(bool swap)
{
	bool has_from[NSLOT], shown[NSLOT];
	struct box from[NSLOT], home[NSLOT];
	current_boxes(has_from, from);
	home_boxes(shown, home);
	expanded = false;
	const bool under = subs_over_main();
	restack_targets(order[0], false, under && !swap);
	start_anim(PHASE_ENTER, has_from, from, shown, home, order[0], "", false);
	EnterCriticalSection(&lock);
	anim.flip = under && swap;
	LeaveCriticalSection(&lock);
}

static void go_home(void)
{
	go_home_as(false);
}

static void task_flip(void *param)
{
	if (!ready || !anim_is((uint32_t)(uintptr_t)param) || order_count < 1)
		return;
	restack_targets(order[0], false, subs_over_main());
	update_view();
}

static void leave(void)
{
	char goal[NAME_LEN] = "";
	if (scene_exists(cfg.back))
		copy_name(goal, cfg.back);
	else if (scene_exists(prev_scene))
		copy_name(goal, prev_scene);
	else if (scene_exists(players[order[0]].game)) /* OBS vua mo lai ngay o nhieu man */
		copy_name(goal, players[order[0]].game);
	if (is(goal, cfg.scene))
		*goal = 0;

	bool has_from[NSLOT], has_to[NSLOT];
	struct box from[NSLOT], to[NSLOT];
	current_boxes(has_from, from);
	int lead = boxes_in_scene(goal, has_to, to);
	const bool seamless = lead >= 0;
	if (lead < 0) {
		float W, H;
		canvas_size(&W, &H);
		lead = order[0];
		has_to[lead] = true;
		to[lead] = dress(lead, make_box(0, 0, W, H));
	}
	restack_targets(lead, true, lead == order[0] && subs_over_main());
	start_anim(PHASE_EXIT, has_from, from, has_to, to, lead, goal, seamless);
}

/* Dua mot nguoi len man chinh: doi cho voi nguoi dang o do. Nguoi chua hien thi thay han cho. */
static void set_main(int p)
{
	int k = 0;
	const int old = order[0];
	while (k < order_count && order[k] != p)
		k++;
	if (k < order_count)
		order[k] = old;
	order[0] = p;
	if (order_count == 1) {
		memset(cam_on, 0, sizeof(cam_on));
		choose_cams(p);
	} else if (k == order_count) {
		cam_on[old] = false;
		cam_on[p] = true;
	}
	if (k == order_count) {
		obs_source_t *src = obs_get_source_by_name(cfg.scene);
		if (src && obs_scene_from_source(src))
			sync_items(obs_scene_from_source(src));
		obs_source_release(src);
	}
	go_home_as(k < order_count);
	focus_audio(p);
	if (scene_exists(players[p].game))
		copy_name(prev_scene, players[p].game); /* bam thu ve thi ve dung nguoi dang xem */
}

/* Nguoi ke tiep theo thu tu danh sach. 1 nguoi thi lan luot qua nhung nguoi dang phat. */
static int next_main(void)
{
	for (int step = 1; step < MAXP; step++) {
		const int p = (order[0] + step) % MAXP;
		if (order_count == 1 && players[p].valid && player_live(p))
			return p;
		for (int k = 1; k < order_count; k++)
			if (order[k] == p)
				return p;
	}
	return -1;
}

static void hide_leftovers(void)
{
	bool shown[NSLOT];
	struct box home[NSLOT];
	obs_source_t *t[2];
	home_boxes(shown, home);
	if (!get_targets(t))
		return;
	for (int k = 0; k < 2; k++) {
		struct item_list l;
		if (!t[k])
			continue;
		list_items(obs_scene_from_source(t[k]), &l);
		for (int s = 0; s < NSLOT; s++)
			if (l.map[s] && !shown[s])
				obs_sceneitem_set_visible(l.map[s], false);
	}
	release_targets(t);
}

static void finish_leaving(const char *goal, bool seamless)
{
	bool have[NSLOT];
	struct box found[NSLOT];
	focus_audio(boxes_in_scene(goal, have, found)); /* scene sap hien phai co tieng ngay */
	expanded = !cut_to(goal, seamless, true);
	inside = expanded;
}

static void task_anim_done(void *param)
{
	char goal[NAME_LEN];
	EnterCriticalSection(&lock);
	const bool current = anim.active && anim.done && anim.serial == (uint32_t)(uintptr_t)param;
	const enum phase phase = anim.phase;
	const bool seamless = anim.seamless;
	copy_name(goal, anim.goal);
	LeaveCriticalSection(&lock);
	if (!ready || !current || busy)
		return;

	busy = true;
	clear_anim();
	if (phase != PHASE_EXIT)
		hide_leftovers();
	else if (!on_air())
		snap_home(); /* nguoi dung da tu chuyen scene giua chung */
	else if (*goal && scene_exists(goal))
		finish_leaving(goal, seamless);
	else
		expanded = true;
	if (phase == PHASE_EXIT)
		hold_names(true);
	busy = false;
}

/* Nguoi dung bam thang vao scene nhieu man, khong qua phim tat */
static void adopt_scene(void)
{
	resolve_players(NULL);
	choose_order(order_count ? order[0] : -1); /* so luong co the da doi tu lan truoc */
	inside = true;
	expanded = false;
	if (order_count >= 1) {
		obs_source_t *src = obs_get_source_by_name(cfg.scene);
		if (src && obs_scene_from_source(src))
			sync_items(obs_scene_from_source(src));
		obs_source_release(src);
		hold_names(false);
		snap_home();
		focus_audio(order[0]);
	}
}

static const char *shop_layout(void)
{
	static char text[16];
	snprintf(text, sizeof(text), SHOP "%s", chosen_kind[1]);
	return text;
}

/* Doi bo cuc ngay luc dang o nhieu man; doi ca che do LIVE thi chon lai nguoi, vi hai che do tinh so nguoi khac nhau */
static void change_layout(const char *layout)
{
	const bool was = no_cams();
	force_layout(layout);
	if (was != no_cams()) {
		choose_order(order[0]);
		obs_source_t *src = obs_get_source_by_name(cfg.scene);
		if (src && obs_scene_from_source(src))
			sync_items(obs_scene_from_source(src));
		obs_source_release(src);
	}
	go_home();
	focus_audio(order[0]);
}

static void handle_request(enum request req)
{
	char now[NAME_LEN];
	enum phase phase;
	program_name(now);
	const bool running = anim_running(&phase);

	if (req == REQ_LAYOUT) {
		if (!running && !expanded && is(now, cfg.scene))
			adopt_scene(); /* so nguoi, bo cuc vua doi ngay luc dang len song */
		else if (!running && !expanded)
			snap_home();
	} else if (req == REQ_NEXT) {
		if (!is(now, cfg.scene) || !inside || order_count < 1 || expanded || (running && phase == PHASE_EXIT))
			return;
		const int p = next_main();
		if (p >= 0 && players[p].valid)
			set_main(p);
	} else if (req == REQ_PICK) {
		/* dien thoai chon bo cuc: dang o nhieu man thi doi ngay, khong thi lan vao sau moi dung */
		if (!is(now, cfg.scene) || (running && phase == PHASE_EXIT))
			return;
		if (!inside || order_count < 1)
			adopt_scene();
		if (order_count < 1 || is(phone_layout, cfg.layout))
			return;
		change_layout(phone_layout);
	} else if (*now) {
		/* phim can bang, ben trai: giu nguyen che do LIVE; phim TikTok Shop: kieu da chon cua che do do */
		const bool here = is(now, cfg.scene);
		const char *kind = req == REQ_EVEN ? "even" : req == REQ_LEFT ? "left" : "";
		char layout[16] = "";
		if (*kind)
			snprintf(layout, sizeof(layout), "%s%s", is_shop(here ? cfg.layout : chosen_layout) ? SHOP : "", kind);
		else if (req == REQ_SHOP)
			snprintf(layout, sizeof(layout), "%s", here && no_cams() ? cfg.layout : shop_layout());
		if (!here) {
			force_layout(req == REQ_PHONE ? phone_layout : layout);
			enter(now);
			return;
		}
		if (!inside || order_count < 1)
			adopt_scene();
		if (order_count < 1)
			return;
		/* dang o nhieu man ma bam phim cua bo cuc khac: doi bo cuc chu khong thu ve. LIVE thuong 1 nguoi chi co mot kieu. */
		const bool change = *layout && !is(layout, cfg.layout) &&
				    (order_count > 1 || is_shop(layout) != no_cams());
		if (change)
			change_layout(layout);
		else if (expanded || (running && phase == PHASE_EXIT))
			go_home();
		else
			leave();
	}
}

static void request(enum request req)
{
	if (!ready || busy)
		return;
	busy = true;
	handle_request(req);
	busy = false;
}

/* Nguoi dung tu chuyen scene bang chuot, Stream Deck... : tieng phai theo kip */
static void on_scene_changed(void)
{
	char now[NAME_LEN];
	if (!ready || busy)
		return;
	program_name(now);
	if (!*now)
		return;
	busy = true;
	if (is(now, cfg.scene)) {
		if (!inside)
			adopt_scene();
	} else {
		copy_name(prev_scene, now);
		if (inside) {
			char restore[NAME_LEN];
			bool have[NSLOT];
			struct box found[NSLOT];
			inside = false;
			expanded = false;
			focus_audio(boxes_in_scene(now, have, found));
			EnterCriticalSection(&lock);
			copy_name(restore, settle.active ? settle.transition : "");
			LeaveCriticalSection(&lock);
			schedule_settle(SETTLE_TIME + obs_frontend_get_transition_duration() / 1000.0f, true, restore);
		}
	}
	busy = false;
}

#include "draw.h"
#include "phone.h"

/* ------------------------------------------------------------------------ */
/* Luong render                                                              */

static void on_tick(void *param, float seconds)
{
	UNUSED_PARAMETER(param);
	bool settle_due = false, finished = false, flip = false;
	uint32_t id = 0;
	const float dt = seconds > 0.05f ? 0.05f : seconds; /* may khung thi khong nhay coc */

	EnterCriticalSection(&lock);
	if (settle.active && !settle.queued) {
		settle.time -= seconds;
		settle_due = settle.queued = settle.time <= 0;
	}
	if (anim.active && !anim.done) {
		bool done = true;
		for (int s = 0; s < NSLOT; s++) {
			struct track *tr = &anim.t[s];
			if (!tr->used)
				continue;
			float t = (anim.time - tr->delay) / anim.duration;
			if (t < 1)
				done = false;
			t = t < 0 ? 0 : (t > 1 ? 1 : t);
			tr->cur = t >= 1 ? tr->to : mix(&tr->from, &tr->to, ease(anim.easing, t));
			for (int k = 0; k < 2; k++)
				if (tr->items[k])
					place(tr->items[k], &tr->cur, tr->fit);
		}
		anim.time += dt;
		anim.done = finished = done;
		if (anim.flip && (done || anim.time >= anim.duration * 0.5f)) {
			anim.flip = false;
			flip = true;
		}
		id = anim.serial;
	}
	obs_sceneitem_t *dead[NSLOT];
	const int dead_count = tick_view(dt, dead);
	LeaveCriticalSection(&lock);

	for (int i = 0; i < dead_count; i++)
		obs_sceneitem_release(dead[i]);
	web_tick();
	if (settle_due)
		obs_queue_task(OBS_TASK_UI, task_settle, NULL, false);
	if (flip)
		obs_queue_task(OBS_TASK_UI, task_flip, (void *)(uintptr_t)id, false);
	if (finished)
		obs_queue_task(OBS_TASK_UI, task_anim_done, (void *)(uintptr_t)id, false);
}

/* ------------------------------------------------------------------------ */
/* Cai dat                                                                   */

static void parse_custom(const char *text, int n)
{
	const int slots = n > MAXP ? n - MAXP : max(n * 2, 3);
	int pos;
	struct box b = {0};
	while (text && sscanf(text, "%d:%f,%f,%f,%f", &pos, &b.x, &b.y, &b.w, &b.h) == 5) {
		if (pos >= 0 && pos < slots) {
			cfg.custom[n][pos] = b;
			cfg.has_custom[n][pos] = true;
		}
		text = strchr(text, ';');
		if (text)
			text++;
	}
}

/* Hai che do, moi che do nho kieu bo cuc rieng cua no */
static const char *layout_in(obs_data_t *s)
{
	static char text[16];
	const bool shop = is(obs_data_get_string(s, "mode"), "shop");
	snprintf(text, sizeof(text), "%s%s", shop ? SHOP : "", obs_data_get_string(s, shop ? "shop_kind" : "layout"));
	return text;
}

/* Ban thu 1.1 dau tien de TikTok Shop chung voi cac bo cuc khac */
static void upgrade_settings(obs_data_t *s)
{
	char key[32], to[32];
	bool shop = is(obs_data_get_string(s, "layout"), "shop");
	for (int n = 1; n <= MAXP; n++) {
		snprintf(key, sizeof(key), "custom_bare%d", n);
		const bool bare = obs_data_get_bool(s, key);
		obs_data_erase(s, key);
		if (!bare)
			continue;
		snprintf(key, sizeof(key), "custom_layout%d", n);
		snprintf(to, sizeof(to), "shop_layout%d", n);
		obs_data_set_string(s, to, obs_data_get_string(s, key));
		obs_data_erase(s, key);
		obs_data_set_string(s, "shop_kind", "custom");
		shop = shop || is(obs_data_get_string(s, "layout"), "custom");
	}
	if (shop) {
		obs_data_set_string(s, "mode", "shop");
		obs_data_set_string(s, "layout", "right");
	}
}

static void read_config(obs_data_t *s)
{
	char key[32];
	memset(&cfg, 0, sizeof(cfg));
	for (int i = 0; i < MAXP; i++) {
		snprintf(key, sizeof(key), "game%d", i + 1);
		copy_name(cfg.game[i], obs_data_get_string(s, key));
		snprintf(key, sizeof(key), "cam%d", i + 1);
		copy_name(cfg.cam[i], obs_data_get_string(s, key));
	}
	copy_name(cfg.scene, obs_data_get_string(s, "scene"));
	if (!*cfg.scene)
		copy_name(cfg.scene, DEFAULT_SCENE);
	copy_name(cfg.back, obs_data_get_string(s, "return_scene"));
	cfg.count = (int)obs_data_get_int(s, "count");
	if (cfg.count < 1 || cfg.count > MAXP)
		cfg.count = 0;
	cfg.audio_focus = obs_data_get_bool(s, "audio_focus");
	cfg.frame = obs_data_get_bool(s, "frame");
	cfg.backdrop = obs_data_get_bool(s, "backdrop");
	cfg.back_dim = (float)min(max(obs_data_get_int(s, "back_dim"), 0), 95) / 100;
	snprintf(cfg.back_art, sizeof(cfg.back_art), "%s", obs_data_get_string(s, "back_art"));
	cfg.color = (uint32_t)obs_data_get_int(s, "frame_color") | 0xFF000000;
	snprintf(cfg.names, sizeof(cfg.names), "%s", obs_data_get_string(s, "names"));
	snprintf(chosen_kind[0], sizeof(chosen_kind[0]), "%s", obs_data_get_string(s, "layout"));
	snprintf(chosen_kind[1], sizeof(chosen_kind[1]), "%s", obs_data_get_string(s, "shop_kind"));
	snprintf(chosen_layout, sizeof(chosen_layout), "%s", layout_in(s));
	snprintf(cfg.layout, sizeof(cfg.layout), "%s", *forced_layout ? forced_layout : chosen_layout);
	snprintf(cfg.entry, sizeof(cfg.entry), "%s", obs_data_get_string(s, "entry"));
	snprintf(cfg.easing, sizeof(cfg.easing), "%s", obs_data_get_string(s, "easing"));
	snprintf(cfg.game_fit, sizeof(cfg.game_fit), "%s", obs_data_get_string(s, "game_fit"));
	snprintf(cfg.cam_fit, sizeof(cfg.cam_fit), "%s", obs_data_get_string(s, "cam_fit"));
	cfg.margin = (float)obs_data_get_int(s, "margin");
	cfg.gap = (float)obs_data_get_int(s, "gap");
	cfg.duration = (float)obs_data_get_int(s, "duration") / 1000.0f;
	if (cfg.duration < 0.05f)
		cfg.duration = 0.05f;
	cfg.stagger = (float)obs_data_get_int(s, "stagger") / 1000.0f;
	for (int n = 1; n <= MAXP; n++) {
		snprintf(key, sizeof(key), "custom_layout%d", n);
		parse_custom(obs_data_get_string(s, key), n);
		snprintf(key, sizeof(key), "custom_fixed%d", n);
		cfg.custom_fixed[n] = obs_data_get_bool(s, key);
		snprintf(key, sizeof(key), "shop_layout%d", n);
		parse_custom(obs_data_get_string(s, key), MAXP + n);
		snprintf(key, sizeof(key), "shop_fixed%d", n);
		cfg.custom_fixed[MAXP + n] = obs_data_get_bool(s, key);
	}
}

/* Doi cai dat ngay luc dang o nhieu man thi thay lien, khong phai ra vao lai */
static void apply_config(void)
{
	static struct config applied;
	const bool changed = memcmp(&applied, &cfg, sizeof(cfg)) != 0;
	applied = cfg;
	if (ready && changed && on_air())
		request(REQ_LAYOUT);
}

static const char *settings_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return "AOE Multiview";
}

static void *settings_create(obs_data_t *s, obs_source_t *source)
{
	read_config(s);
	return source;
}

static void settings_destroy(void *data)
{
	UNUSED_PARAMETER(data);
}

static void settings_update(void *data, obs_data_t *s)
{
	UNUSED_PARAMETER(data);
	read_config(s);
	apply_config();
}

static void settings_defaults(obs_data_t *s)
{
	obs_data_set_default_string(s, "scene", DEFAULT_SCENE);
	obs_data_set_default_int(s, "count", 0);
	obs_data_set_default_bool(s, "audio_focus", true);
	obs_data_set_default_bool(s, "frame", true);
	obs_data_set_default_bool(s, "backdrop", true);
	obs_data_set_default_string(s, "back_art", "battle");
	obs_data_set_default_int(s, "back_dim", 50);
	obs_data_set_default_int(s, "frame_color", DEFAULT_COLOR);
	obs_data_set_default_string(s, "names", "top");
	obs_data_set_default_string(s, "mode", "normal");
	obs_data_set_default_string(s, "shop_kind", "right");
	obs_data_set_default_string(s, "layout", "right");
	obs_data_set_default_string(s, "entry", "slide");
	obs_data_set_default_string(s, "easing", "smooth");
	obs_data_set_default_string(s, "game_fit", "fit");
	obs_data_set_default_string(s, "cam_fit", "fill");
	obs_data_set_default_int(s, "margin", 12);
	obs_data_set_default_int(s, "gap", 12);
	obs_data_set_default_int(s, "duration", 800);
	obs_data_set_default_int(s, "stagger", 60);
}

static void add_line(struct dstr *out, const char *fmt, ...)
{
	va_list args;
	if (out->len)
		dstr_cat(out, "\n");
	va_start(args, fmt);
	dstr_vcatf(out, fmt, args);
	va_end(args);
}

/* Nhac tat hai lua chon lam hinh den vai giay moi lan len song */
static void describe_stream(struct dstr *out, const char *name)
{
	obs_source_t *src = *name ? obs_get_source_by_name(name) : NULL;
	if (src && is(obs_source_get_unversioned_id(src), "ffmpeg_source")) {
		obs_data_t *s = obs_source_get_settings(src);
		const bool closes = obs_data_get_bool(s, "close_when_inactive");
		if (!obs_data_get_bool(s, "is_local_file") &&
		    (closes || obs_data_get_bool(s, "restart_on_activate")))
			add_line(out, "   \"%s\": hãy bỏ chọn \"%s\", nếu không hình sẽ đen vài giây khi bấm phím.",
				 name, closes ? "Close file when inactive" : "Restart playback when source becomes active");
		obs_data_release(s);
	}
	obs_source_release(src);
}

static void stream_address(const char *name, char *out)
{
	*out = 0;
	obs_source_t *src = *name ? obs_get_source_by_name(name) : NULL;
	if (src && is(obs_source_get_unversioned_id(src), "ffmpeg_source")) {
		obs_data_t *s = obs_source_get_settings(src);
		if (!obs_data_get_bool(s, "is_local_file"))
			copy_name(out, obs_data_get_string(s, "input"));
		obs_data_release(s);
	}
	obs_source_release(src);
}

/* Hai nguon chung mot dia chi thi ra cung mot hinh: de nham la plugin chia sai man */
static void describe_same_stream(struct dstr *out)
{
	static char address[NSLOT][NAME_LEN];
	for (int s = 0; s < NSLOT; s++) {
		stream_address(slot_name(s), address[s]);
		for (int k = 0; k < s && *address[s]; k++) {
			if (is(address[s], address[k]) && !is(slot_name(s), slot_name(k))) {
				add_line(out, "   \"%s\" đang nhập cùng địa chỉ với \"%s\" nên hai ô sẽ ra cùng một hình.",
					 slot_name(s), slot_name(k));
				break;
			}
		}
	}
}

/* Bao cao nhan dien duoc gi va con thieu gi */
static void describe_players(struct dstr *out)
{
	for (int i = 0; i < MAXP; i++) {
		const struct player *p = &players[i];
		if (!p->valid) {
			add_line(out, "Người chơi %d: chưa có%s%s", i + 1, *p->cam ? "  |  camera: " : "", p->cam);
			continue;
		}
		add_line(out, "Người chơi %d: %s (%s)  |  camera: %s%s", i + 1, p->game,
			 player_live(i) ? "đang có hình" : "CHƯA CÓ HÌNH", *p->cam ? p->cam : "chưa có",
			 !*p->cam ? "" : stream_live(p->cam) ? " (đang có hình)" : " (CHƯA CÓ HÌNH)");
		describe_stream(out, slot_name(i));
		describe_stream(out, p->cam);
	}
	describe_same_stream(out);
	if (order_count >= 1)
		add_line(out, "Bấm phím bây giờ sẽ vào chế độ %d người.", order_count);
	else
		add_line(out, "Chưa nhận diện được người chơi nào.");
}

static void show_status(obs_properties_t *props, const char *head)
{
	struct dstr text = {0};
	if (head)
		dstr_copy(&text, head);
	describe_players(&text);
	obs_property_set_description(obs_properties_get(props, "status"), text.array);
	dstr_free(&text);
}

static void refresh_players(void)
{
	/* khong dong vao trang thai khi scene nhieu man dang len song */
	if (!inside && !on_air() && !anim_running(NULL)) {
		const int main = order_count ? order[0] : -1;
		resolve_players(NULL);
		choose_order(main);
	}
}

static void show_layouts(obs_properties_t *props);

static bool on_layout_changed(void *priv, obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(priv);
	UNUSED_PARAMETER(p);
	if (!is(layout_in(s), chosen_layout))
		*phone_layout = 0, force_layout(""); /* nguoi dung vua chon bo cuc khac thi theo lua chon do */
	read_config(s);
	show_layouts(props);
	return true;
}

static bool on_player_changed(void *priv, obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(priv);
	UNUSED_PARAMETER(p);
	read_config(s);
	refresh_players();
	show_status(props, NULL);
	return true;
}

static bool on_build(obs_properties_t *props, obs_property_t *p, void *data)
{
	UNUSED_PARAMETER(p);
	UNUSED_PARAMETER(data);
	if (!ready || busy)
		return false;
	refresh_players();
	obs_source_t *src = obs_get_source_by_name(cfg.scene);
	obs_scene_t *created = src ? NULL : obs_scene_create(cfg.scene);
	obs_scene_t *scene = src ? obs_scene_from_source(src) : created;
	if (scene) {
		sync_items(scene);
		request(REQ_LAYOUT);
	}
	obs_source_release(src);
	obs_scene_release(created);
	show_status(props, scene ? "Đã tạo / cập nhật scene nhiều màn."
				 : "Không tạo được: tên scene đang được một nguồn khác dùng.");
	return true;
}

static bool on_save_layout(obs_properties_t *props, obs_property_t *p, void *data)
{
	UNUSED_PARAMETER(p);
	UNUSED_PARAMETER(data);
	struct dstr text = {0};
	char key[32], head[128];
	bool shown[NSLOT];
	struct box home[NSLOT];
	float W, H;
	obs_source_t *t[2];
	int saved = 0;
	const int n = order_count;

	canvas_size(&W, &H);
	home_boxes(shown, home);
	if (n >= 1 && !anim_running(NULL) && !expanded && get_targets(t)) {
		struct item_list l;
		list_items(obs_scene_from_source(t[0]), &l);
		int cam_pos = n, cams[MAXP];
		cam_order(cams);
		for (int i = 0; i < n + MAXP; i++) {
			const int slot = i < n ? order[i] : MAXP + cams[i - n];
			if (!shown[slot])
				continue;
			const int pos = i < n ? i : cam_pos++;
			if (!l.map[slot])
				continue;
			const struct box b = item_box(l.map[slot]);
			dstr_catf(&text, "%d:%.6f,%.6f,%.6f,%.6f;", pos, b.x / W, b.y / H, b.w / W, b.h / H);
			saved++;
		}
		release_targets(t);
	}
	if (saved) {
		const bool shop = no_cams();
		snprintf(key, sizeof(key), shop ? "shop_layout%d" : "custom_layout%d", n);
		obs_data_t *s = obs_source_get_settings(settings_source);
		obs_data_set_string(s, key, text.array);
		const bool fixed = fixed_places(n);
		snprintf(key, sizeof(key), shop ? "shop_fixed%d" : "custom_fixed%d", n);
		obs_data_set_bool(s, key, fixed);
		obs_data_set_string(s, shop ? "shop_kind" : "layout", "custom");
		obs_data_set_string(s, "mode", shop ? "shop" : "normal");
		*phone_layout = 0;
		force_layout("");
		read_config(s);
		obs_data_release(s);
		snprintf(head, sizeof(head), "Đã lưu bố cục riêng cho chế độ %d người (%d ô).", n, saved);
	} else {
		snprintf(head, sizeof(head), "Chưa lưu được: hãy bấm phím để vào scene nhiều màn rồi thử lại.");
	}
	dstr_free(&text);
	show_layouts(props);
	show_status(props, head);
	return true;
}

/* So do cac bo cuc cho 2, 3, 4 nguoi, ve bang chinh ham xep o that. Hang dang chon co vien vang. */
static void show_layouts(obs_properties_t *props)
{
	const bool shop = is_shop(chosen_layout);
	obs_property_set_visible(obs_properties_get(props, "layout"), !shop);
	obs_property_set_visible(obs_properties_get(props, "shop_kind"), shop);
	obs_property_list_item_disable(obs_properties_get(props, "count"), 1, shop); /* TikTok Shop khong co canh 1 nguoi */
	static const char *const kinds[] = {"right", "left", "even"};
	static const char *const titles[] = {"Phụ bên phải", "Phụ bên trái", "Cân bằng"};
	const struct config keep = cfg;
	struct dstr text = {0};
	struct picture p;
	float W, H;
	const int left = 104, top = 26, cw = 128, ch = 72, gap = 10;
	canvas_size(&W, &H);
	if (!picture_begin(&p, left + 3 * (cw + gap), top + 3 * (ch + gap)))
		return;
	const float k = min(cw / W, ch / H);
	picture_fill(&p, 0, 0, p.w, p.h, INK_BACK);
	drawing = true;
	cfg.margin = W / 60;
	cfg.gap = W / 90;
	for (int row = 0; row < 3; row++) {
		const int y = top + row * (ch + gap);
		const bool on = is(kind_of(chosen_layout), kinds[row]);
		snprintf(cfg.layout, sizeof(cfg.layout), "%s%s", shop ? SHOP : "", kinds[row]);
		picture_text(&p, 0, y, left, ch, 14, on ? INK_GOLD : INK_GREY, titles[row]);
		for (int n = 2; n <= MAXP; n++) {
			struct box b[NSLOT];
			char label[24];
			const int x = left + (n - 2) * (cw + gap);
			snprintf(label, sizeof(label), "%d người", n);
			if (row == 0)
				picture_text(&p, x, 0, cw, top, 14, INK_GREY, label);
			if (on)
				picture_fill(&p, x - 3, y - 3, cw + 6, ch + 6, INK_GOLD);
			picture_fill(&p, x, y, cw, ch, INK_PANEL);
			layout_boxes(n, b);
			for (int i = 0; i < (shop ? n : n * 2); i++) {
				const int bx = (int)(b[i].x * k + 0.5f), by = (int)(b[i].y * k + 0.5f);
				const int bw = (int)((b[i].x + b[i].w) * k + 0.5f) - bx;
				const int bh = (int)((b[i].y + b[i].h) * k + 0.5f) - by;
				const bool cam = i >= n, main = i == 0 || (!cam && row == 2);
				snprintf(label, sizeof(label), "%d", i % n + 1);
				if (shop && i > 0) /* vien toi de thay ro man phu de len man chinh */
					picture_fill(&p, x + bx - 1, y + by - 1, bw + 1, bh + 1, INK_PANEL);
				picture_fill(&p, x + bx, y + by, bw, bh, cam ? INK_CAM : main ? INK_MAIN : INK_SUB);
				if (bh >= 12)
					picture_text(&p, x + bx, y + by, bw, bh, min(bh - 2, 14), INK_WHITE, label);
			}
		}
	}
	drawing = false;
	cfg = keep;
	picture_end(&p, &text);
	dstr_cat(&text, shop ? "<br>LIVE TIKTOK SHOP, không camera. Xanh dương: màn chính, xanh lá: màn phụ."
			     : "<br>Xanh dương: màn chính, xanh lá: màn phụ, cam: camera.");
	obs_property_set_description(obs_properties_get(props, "layout_picture"), text.array);
	dstr_free(&text);
}

static void show_phone(obs_properties_t *props)
{
	struct dstr text = {0};
	char ip[4][16], url[80];
	const int n = web.on ? web_addresses(ip, 4) : 0;
	if (!web.on) {
		dstr_copy(&text, "Biến điện thoại thành bàn phím: vào / ra nhiều màn, đổi màn chính, chọn và lưu bố cục.<br>Điện thoại và máy này phải chung một mạng Wi-Fi.");
	} else if (!n) {
		dstr_copy(&text, "Đã bật nhưng máy này chưa nối vào mạng nội bộ nào.");
	} else {
		snprintf(url, sizeof(url), "http://%s:%d/%s", ip[0], web.port, web.key);
		qr_picture(&text, url);
		dstr_catf(&text, "<br>Mở camera điện thoại, quét mã này. Hoặc gõ http://%s:%d rồi nhập mã:"
				 "<br><span style=\"font-size:22pt;font-weight:bold\">%.3s %s</span>",
			  ip[0], web.port, web.key, web.key + 3);
		for (int i = 1; i < n; i++)
			dstr_catf(&text, "<br>Nếu không vào được, thử: http://%s:%d", ip[i], web.port);
		dstr_cat(&text, "<br>Windows hỏi tường lửa thì bấm Cho phép (Allow). Ai có mã này đều điều khiển được, "
				"đừng để lộ khi đang live.");
		struct web_seen last = {0};
		EnterCriticalSection(&web.lock);
		for (int i = 0; i < 8; i++)
			if (web.seen[i].at > last.at)
				last = web.seen[i];
		LeaveCriticalSection(&web.lock);
		dstr_catf(&text, "<br>Đang nối: %d / %d điện thoại.", web_phones(), (int)web.max);
		if (last.at)
			dstr_catf(&text, "<br>Lần gọi gần nhất: máy %s, %s, %d phút trước.", last.ip, last.what,
				  (int)((GetTickCount64() - last.at) / 60000));
		else
			dstr_cat(&text, "<br>Chưa có điện thoại nào gọi tới máy này.");
	}
	obs_property_set_description(obs_properties_get(props, "phone_info"), text.array);
	obs_property_set_description(obs_properties_get(props, "phone_switch"),
				     web.on ? "Tắt điều khiển bằng điện thoại" : "Bật điều khiển bằng điện thoại");
	obs_property_set_visible(obs_properties_get(props, "phone_key"), web.on);
	dstr_free(&text);
}

/* Nam trong phone.json chu khong theo bo scene, vi ma va cong cung vay */
static bool on_phone_max(void *priv, obs_properties_t *props, obs_property_t *p, obs_data_t *s)
{
	UNUSED_PARAMETER(priv);
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(p);
	web_set_max((int)obs_data_get_int(s, "phone_max"));
	return false;
}

static bool on_phone_switch(obs_properties_t *props, obs_property_t *p, void *data)
{
	UNUSED_PARAMETER(p);
	UNUSED_PARAMETER(data);
	if (web.on)
		web_stop();
	else if (!web_start())
		warn("Không mở được cổng cho điện thoại.");
	web_save();
	show_phone(props);
	return true;
}

/* Doi ma: dien thoai cu bi cat ngay */
static bool on_phone_key(obs_properties_t *props, obs_property_t *p, void *data)
{
	UNUSED_PARAMETER(p);
	UNUSED_PARAMETER(data);
	web_stop();
	web_new_key();
	web_start();
	web_save();
	show_phone(props);
	return true;
}

static bool have_custom(bool shop)
{
	const int n = on_air() ? order_count : 0, first = shop ? MAXP : 0;
	for (int c = n ? n : 1; c <= (n ? n : MAXP); c++)
		for (int i = 0; i < NSLOT; i++)
			if (cfg.has_custom[first + c][i])
				return true;
	return false;
}

/* Bo cuc dang hien tren dien thoai */
static const char *shown_layout(void)
{
	return on_air() ? cfg.layout : *phone_layout ? phone_layout : chosen_layout;
}

static void pick_layout(const char *v)
{
	const char *kind = kind_of(v);
	if (!is(kind, "right") && !is(kind, "left") && !is(kind, "even") && !(is(kind, "custom") && have_custom(is_shop(v))))
		return;
	snprintf(phone_layout, sizeof(phone_layout), "%s", v);
	request(REQ_PICK);
}

/* Bo cuc dang hien thanh mac dinh cua phim chinh, giong nhu chon trong bang thiet lap */
static void save_layout(void)
{
	char v[16];
	snprintf(v, sizeof(v), "%s", shown_layout());
	obs_data_t *s = obs_source_get_settings(settings_source);
	obs_data_set_string(s, "mode", is_shop(v) ? "shop" : "normal");
	obs_data_set_string(s, is_shop(v) ? "shop_kind" : "layout", kind_of(v));
	read_config(s);
	obs_data_release(s);
	*phone_layout = 0;
	force_layout("");
	obs_frontend_save();
}

/* May chu chi nhan dung cac lenh cua cac nut */
static void web_do(obs_data_t *d)
{
	const char *a = obs_data_get_string(d, "a");
	if (is(a, "toggle"))
		request(REQ_PHONE);
	else if (is(a, "next"))
		request(REQ_NEXT);
	else if (is(a, "layout"))
		pick_layout(obs_data_get_string(d, "v"));
	else if (is(a, "mode"))
		pick_layout(is(obs_data_get_string(d, "v"), "shop") ? shop_layout() : chosen_kind[0]);
	else if (is(a, "save"))
		save_layout();
}

static void task_web_do(void *param)
{
	obs_data_t *d = ready && settings_source ? obs_data_create_from_json(param) : NULL;
	bfree(param);
	if (d)
		web_do(d);
	obs_data_release(d);
}

static void task_web_state(void *param)
{
	UNUSED_PARAMETER(param);
	char *text = NULL;
	if (ready && settings_source) {
		obs_data_t *d = obs_data_create();
		obs_data_set_bool(d, "ready", true);
		obs_data_set_bool(d, "inside", on_air());
		obs_data_set_bool(d, "custom", have_custom(false));
		obs_data_set_bool(d, "shop_custom", have_custom(true));
		obs_data_set_string(d, "layout", shown_layout());
		obs_data_set_string(d, "saved", chosen_layout);
		text = bstrdup(obs_data_get_json(d));
		obs_data_release(d);
	}
	EnterCriticalSection(&web.lock);
	char *old = web.state;
	web.state = text;
	web.built = GetTickCount64();
	web.queued = false;
	LeaveCriticalSection(&web.lock);
	bfree(old);
}

static bool on_try(obs_properties_t *props, obs_property_t *p, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(p);
	UNUSED_PARAMETER(data);
	request(REQ_TOGGLE);
	return false;
}

static bool add_video_source(void *param, obs_source_t *src)
{
	obs_property_t **lists = param;
	const char *name = obs_source_get_name(src), *id = obs_source_get_unversioned_id(src);
	if ((obs_source_get_output_flags(src) & OBS_SOURCE_VIDEO) && !is(id, BACK_ID) && !is(id, FRAME_ID))
		for (int i = 0; i < NSLOT; i++)
			obs_property_list_add_string(lists[i], name, name);
	return true;
}

static obs_property_t *add_choice(obs_properties_t *props, const char *key, const char *label,
				  const char *const (*options)[2], size_t count)
{
	obs_property_t *p =
		obs_properties_add_list(props, key, label, OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	for (size_t i = 0; i < count; i++)
		obs_property_list_add_string(p, options[i][0], options[i][1]);
	return p;
}
#define CHOICE(props, key, label, options) add_choice(props, key, label, options, sizeof(options) / sizeof(options[0]))

static obs_properties_t *settings_properties(void *data)
{
	UNUSED_PARAMETER(data);
	static const char *const layouts[][2] = {{"Màn phụ bên phải", "right"},
						 {"Màn phụ bên trái", "left"},
						 {"Cân bằng: các màn game to bằng nhau", "even"},
						 {"Bố cục riêng đã lưu", "custom"}};
	static const char *const modes[][2] = {{"LIVE THƯỜNG", "normal"}, {"LIVE TIKTOK SHOP", "shop"}};
	static const char *const entries[][2] = {{"Trượt từ cạnh màn hình", "slide"},
						 {"Phóng to từ giữa ô", "zoom"},
						 {"Vừa trượt vừa phóng", "both"}};
	static const char *const easings[][2] = {{"Mượt (chậm - nhanh - chậm)", "smooth"},
						 {"Nhanh rồi hãm dần", "out"},
						 {"Nảy nhẹ ở cuối", "back"},
						 {"Đều", "linear"}};
	static const char *const arts[][2] = {{"Bối cảnh trận đánh AOE", "battle"}, {"Nền mờ của màn chính", "blur"}};
	static const char *const fits[][2] = {{"Vừa khung, giữ tỉ lệ", "fit"},
					      {"Lấp đầy, cắt phần thừa", "fill"},
					      {"Kéo giãn đầy khung", "stretch"}};
	static const char *const names[][2] = {{"Góc trên trái", "top"},
					       {"Góc dưới trái", "bottom"},
					       {"Không hiện", "none"}};
	static const char *const returns[][2] = {{"Scene vừa xem trước đó", ""}};
	obs_properties_t *props = obs_properties_create();
	obs_properties_t *people = obs_properties_create();
	obs_properties_t *look = obs_properties_create();
	obs_property_t *lists[NSLOT];
	char key[32], label[64];
	char **scenes = obs_frontend_get_scene_names();

	obs_properties_add_text(props, "status", "", OBS_TEXT_INFO);
	obs_property_set_modified_callback2(CHOICE(props, "mode", "Chế độ", modes), on_layout_changed, NULL);
	obs_properties_add_button2(props, "build", "Tạo / cập nhật scene nhiều màn", on_build, NULL);
	obs_properties_add_button2(props, "try", "Chạy thử (giống bấm phím tắt)", on_try, NULL);
	obs_property_t *count = obs_properties_add_list(props, "count", "Số người hiện", OBS_COMBO_TYPE_LIST,
							OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(count, "Tự động theo số luồng RTMP / SRT đang phát", 0);
	obs_property_list_add_int(count, "Luôn 1 người, 2 camera", 1);
	obs_property_list_add_int(count, "Luôn 2 người", 2);
	obs_property_list_add_int(count, "Luôn 3 người", 3);
	obs_property_list_add_int(count, "Luôn 4 người", 4);
	obs_property_set_modified_callback2(count, on_player_changed, NULL);
	obs_properties_add_bool(props, "audio_focus", "Chỉ phát và nghe tiếng màn chính khi ở nhiều màn");

	for (int i = 0; i < NSLOT; i++) {
		const bool cam = i >= MAXP;
		snprintf(key, sizeof(key), cam ? "cam%d" : "game%d", i % MAXP + 1);
		snprintf(label, sizeof(label), cam ? "Camera %d" : "Người chơi %d", i % MAXP + 1);
		lists[i] = obs_properties_add_list(people, key, label, OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
		obs_property_list_add_string(lists[i], "Tự động nhận diện", "");
		obs_property_list_add_string(lists[i], "Không dùng", NONE_VALUE);
		for (char **name = scenes; name && *name; name++) {
			char text[NAME_LEN + 16];
			if (is(*name, cfg.scene))
				continue;
			snprintf(text, sizeof(text), "[Scene] %s", *name);
			obs_property_list_add_string(lists[i], text, *name);
		}
		obs_property_set_modified_callback2(lists[i], on_player_changed, NULL);
	}
	obs_enum_sources(add_video_source, lists);
	obs_properties_add_group(props, "people", "Người chơi và camera", OBS_GROUP_NORMAL, people);

	obs_property_t *back = CHOICE(look, "return_scene", "Khi thu về thì quay lại", returns);
	for (char **name = scenes; name && *name; name++)
		if (!is(*name, cfg.scene))
			obs_property_list_add_string(back, *name, *name);
	obs_property_set_modified_callback2(CHOICE(look, "layout", "Bố cục", layouts), on_layout_changed, NULL);
	obs_property_set_modified_callback2(CHOICE(look, "shop_kind", "Bố cục", layouts), on_layout_changed, NULL);
	obs_properties_add_text(look, "layout_picture", "", OBS_TEXT_INFO);
	obs_properties_add_button2(look, "save_layout", "Lưu vị trí các ô hiện tại làm bố cục riêng", on_save_layout, NULL);
	obs_properties_add_bool(look, "frame", "Vẽ khung quanh các ô");
	obs_properties_add_color(look, "frame_color", "Màu khung");
	CHOICE(look, "names", "Tên người chơi trên game", names);
	obs_properties_add_bool(look, "backdrop", "Lấp chỗ trống bằng hình nền");
	CHOICE(look, "back_art", "Hình nền", arts);
	obs_properties_add_int_slider(look, "back_dim", "Độ tối hình nền (%)", 0, 95, 5);
	obs_properties_add_int_slider(look, "margin", "Lề ngoài (px)", 0, 80, 1);
	obs_properties_add_int_slider(look, "gap", "Khoảng cách giữa các ô (px)", 0, 60, 1);
	CHOICE(look, "entry", "Kiểu xuất hiện", entries);
	CHOICE(look, "easing", "Chuyển động", easings);
	obs_properties_add_int_slider(look, "duration", "Thời gian (ms)", 200, 3000, 50);
	obs_properties_add_int_slider(look, "stagger", "Độ trễ giữa các ô (ms)", 0, 300, 10);
	CHOICE(look, "game_fit", "Hình game trong ô", fits);
	CHOICE(look, "cam_fit", "Camera trong ô", fits);
	obs_properties_add_text(look, "scene", "Tên scene nhiều màn", OBS_TEXT_DEFAULT);
	obs_properties_add_group(props, "look", "Bố cục và hiệu ứng", OBS_GROUP_NORMAL, look);
	bfree(scenes);

	obs_properties_t *phone = obs_properties_create();
	obs_properties_add_text(phone, "phone_info", "", OBS_TEXT_INFO);
	obs_property_t *most = obs_properties_add_int(phone, "phone_max", "Số điện thoại được phép nối", 1, WEB_MAX, 1);
	obs_data_t *mine = obs_source_get_settings(settings_source);
	obs_data_set_int(mine, "phone_max", web.max);
	obs_data_release(mine);
	obs_property_set_modified_callback2(most, on_phone_max, NULL);
	obs_properties_add_button2(phone, "phone_switch", "Bật điều khiển bằng điện thoại", on_phone_switch, NULL);
	obs_properties_add_button2(phone, "phone_key", "Đổi mã (ngắt các điện thoại đã kết nối)", on_phone_key, NULL);
	obs_properties_add_group(props, "phone", "Điều khiển bằng điện thoại", OBS_GROUP_NORMAL, phone);

	if (ready)
		refresh_players();
	show_status(props, NULL);
	show_layouts(props);
	show_phone(props);
	return props;
}

/* ------------------------------------------------------------------------ */
/* Noi voi OBS                                                               */

static void task_hotkey(void *param)
{
	UNUSED_PARAMETER(param);
	request(REQ_TOGGLE);
}

/* OBS thuong goi ham nay tren luong UI (khi do task chay ngay), nhung khong bao dam */
static void on_hotkey(void *data, obs_hotkey_id id, obs_hotkey_t *key, bool pressed)
{
	UNUSED_PARAMETER(data);
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(key);
	if (pressed)
		obs_queue_task(OBS_TASK_UI, task_hotkey, NULL, false);
}

static void task_next(void *param)
{
	UNUSED_PARAMETER(param);
	request(REQ_NEXT);
}

static void on_next_hotkey(void *data, obs_hotkey_id id, obs_hotkey_t *key, bool pressed)
{
	UNUSED_PARAMETER(data);
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(key);
	/* Alt+Tab, Ctrl+Tab la chuyen cua so, khong phai muon doi man */
	const bool switching = (GetAsyncKeyState(VK_TAB) & 0x8000) &&
			       ((GetAsyncKeyState(VK_MENU) | GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_LWIN)) & 0x8000);
	if (pressed && !switching)
		obs_queue_task(OBS_TASK_UI, task_next, NULL, false);
}

static void task_layout_key(void *param)
{
	request(((struct layout_key *)param)->req);
}

static void on_layout_hotkey(void *data, obs_hotkey_id id, obs_hotkey_t *key, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(key);
	if (pressed)
		obs_queue_task(OBS_TASK_UI, task_layout_key, data, false);
}

static bool uses_tab(obs_hotkey_id id)
{
	bool found = false;
	obs_data_array_t *keys = obs_hotkey_save(id);
	for (size_t i = 0; i < obs_data_array_count(keys); i++) {
		obs_data_t *one = obs_data_array_item(keys, i);
		found = found || is(obs_data_get_string(one, "key"), "OBS_KEY_TAB");
		obs_data_release(one);
	}
	obs_data_array_release(keys);
	return found;
}

/* Mac dinh la TAB, tru khi nguoi dung da lay TAB lam phim bat / tat nhieu man */
static void default_next_key(void)
{
	obs_data_array_t *keys = obs_data_array_create();
	bool taken = uses_tab(hotkey);
	for (int i = 0; i < NKEY; i++)
		taken = taken || uses_tab(layout_keys[i].id);
	if (!taken) {
		obs_data_t *one = obs_data_create();
		obs_data_set_string(one, "key", "OBS_KEY_TAB");
		obs_data_array_push_back(keys, one);
		obs_data_release(one);
	}
	obs_hotkey_load(next_hotkey, keys);
	obs_data_array_release(keys);
}

static void on_menu(void *unused)
{
	UNUSED_PARAMETER(unused);
	if (settings_source)
		obs_frontend_open_source_properties(settings_source);
}

#ifdef AOE_TEST
static void task_test_key(void *data)
{
	if (!data) {
		on_menu(NULL);
		return;
	}
	if (data >= (void *)3) {
		obs_data_t *d = obs_data_create();
		obs_data_set_int(d, "count", (intptr_t)data == 6 ? 1 : (intptr_t)data - 1);
		obs_source_update(settings_source, d);
		obs_data_release(d);
		return;
	}
	obs_properties_t *props = settings_properties(NULL);
	(data == (void *)1 ? on_build : on_save_layout)(props, NULL, NULL);
	info("TEST %s", obs_property_description(obs_properties_get(props, "status")));
	obs_properties_destroy(props);
}

static void on_test_key(void *data, obs_hotkey_id id, obs_hotkey_t *key, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(key);
	if (pressed)
		obs_queue_task(OBS_TASK_UI, task_test_key, data, false);
}
#endif

static void on_save(obs_data_t *save, bool saving, void *unused)
{
	UNUSED_PARAMETER(unused);
	if (saving) {
		obs_data_t *mine = obs_data_create();
		obs_data_t *copy = obs_data_create();
		obs_data_array_t *keys = obs_hotkey_save(hotkey), *next = obs_hotkey_save(next_hotkey);
		obs_data_array_t *muted = obs_data_array_create();
		obs_data_apply(copy, settings_data);
		for (int i = 0; i < held_count; i++) {
			obs_data_t *one = obs_data_create();
			obs_data_set_string(one, "uuid", held[i].uuid);
			obs_data_set_bool(one, "mute", held[i].mute);
			obs_data_set_bool(one, "monitor", held[i].monitor != 0);
			obs_data_set_int(one, "monitor_kind", held[i].monitor);
			obs_data_array_push_back(muted, one);
			obs_data_release(one);
		}
		obs_data_set_obj(mine, "settings", copy);
		obs_data_set_array(mine, "hotkey", keys);
		obs_data_set_array(mine, "hotkey_next", next);
		obs_data_array_release(next);
		for (int i = 0; i < NKEY; i++) {
			obs_data_array_t *more = obs_hotkey_save(layout_keys[i].id);
			obs_data_set_array(mine, layout_keys[i].saved, more);
			obs_data_array_release(more);
		}
		obs_data_set_array(mine, "muted", muted);
		obs_data_set_obj(save, "aoe-multiview", mine);
		obs_data_array_release(muted);
		obs_data_array_release(keys);
		obs_data_release(copy);
		obs_data_release(mine);
		return;
	}

	obs_data_t *mine = obs_data_get_obj(save, "aoe-multiview");
	obs_data_t *stored = mine ? obs_data_get_obj(mine, "settings") : NULL;
	obs_data_array_t *keys = mine ? obs_data_get_array(mine, "hotkey") : NULL;
	obs_data_array_t *muted = mine ? obs_data_get_array(mine, "muted") : NULL;
	obs_data_t *empty = obs_data_create();
	if (stored)
		upgrade_settings(stored);
	if (settings_source)
		obs_source_reset_settings(settings_source, stored ? stored : empty);
	/* Scene collection chua tung dung plugin: giu phim tat dang gan */
	if (keys)
		obs_hotkey_load(hotkey, keys);
	for (int i = 0; mine && i < NKEY; i++) {
		obs_data_array_t *more = obs_data_get_array(mine, layout_keys[i].saved);
		if (more)
			obs_hotkey_load(layout_keys[i].id, more);
		obs_data_array_release(more);
	}
	obs_data_array_t *next = mine ? obs_data_get_array(mine, "hotkey_next") : NULL;
	if (next)
		obs_hotkey_load(next_hotkey, next);
	else if (mine)
		default_next_key();
	obs_data_array_release(next);
	/* con sot lai tu lan OBS bi tat giua chung; duoc bat tieng khi nap xong */
	held_count = 0;
	for (size_t i = 0; i < obs_data_array_count(muted) && held_count < MAX_HELD; i++) {
		obs_data_t *one = obs_data_array_item(muted, i);
		struct held *h = &held[held_count++];
		obs_data_set_default_bool(one, "mute", true); /* ban truoc 1.2.1 chi luu uuid */
		snprintf(h->uuid, sizeof(h->uuid), "%s", obs_data_get_string(one, "uuid"));
		h->mute = obs_data_get_bool(one, "mute");
		obs_data_set_default_int(one, "monitor_kind", MONITOR_DEFAULT); /* ban truoc 1.7 chi luu bat / tat */
		h->monitor = obs_data_get_bool(one, "monitor") ? (int)obs_data_get_int(one, "monitor_kind") : 0;
		obs_data_release(one);
	}
	obs_data_release(empty);
	obs_data_array_release(keys);
	obs_data_array_release(muted);
	obs_data_release(stored);
	obs_data_release(mine);
}

static void stop_everything(void)
{
	ready = false;
	clear_anim();
	drop_view();
	if (inside || held_count)
		release_audio();
	inside = false;
	EnterCriticalSection(&lock);
	const bool restore = settle.active && *settle.transition;
	char name[NAME_LEN];
	copy_name(name, settle.transition);
	settle.active = false;
	LeaveCriticalSection(&lock);
	if (restore)
		set_transition(name, false);
	memset(players, 0, sizeof(players));
	order_count = 0;
	expanded = false;
	*phone_layout = 0;
	force_layout("");
	*prev_scene = 0;
}

static void on_event(enum obs_frontend_event event, void *unused)
{
	UNUSED_PARAMETER(unused);
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		/* luc OBS mo, ca hai su kien nay cung den: lam lai tu dau moi lan */
		ready = true;
		inside = false;
		release_held();
		on_scene_changed();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		on_scene_changed();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		if (ready)
			stop_everything();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		web_stop();
		if (ready)
			stop_everything();
		obs_source_release(settings_source);
		settings_source = NULL;
		break;
	default:
		break;
	}
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return "AOE Multiview";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Thu màn game đang xem thành nhiều màn 1, 2, 3, 4 người kèm camera, có hiệu ứng kiểu vMix";
}

bool obs_module_load(void)
{
	static struct obs_source_info si = {
		.id = SETTINGS_ID,
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_CAP_DISABLED, /* an khoi menu Add Source */
		.get_name = settings_name,
		.create = settings_create,
		.destroy = settings_destroy,
		.update = settings_update,
		.get_defaults = settings_defaults,
		.get_properties = settings_properties,
	};
	if (!compat_load())
		return false;
	InitializeCriticalSection(&lock);
	obs_register_source(&si);
	register_frame_sources();

	settings_source = obs_source_create_private(SETTINGS_ID, "AOE Multiview", NULL);
	settings_data = obs_source_get_settings(settings_source);
	hotkey = obs_hotkey_register_frontend(HOTKEY_NAME, "AOE: Bật / tắt nhiều màn", on_hotkey, NULL);
	next_hotkey = obs_hotkey_register_frontend(NEXT_HOTKEY_NAME, "AOE: Đổi màn phụ thành màn chính", on_next_hotkey,
						   NULL);
	for (int i = 0; i < NKEY; i++)
		layout_keys[i].id = obs_hotkey_register_frontend(layout_keys[i].name, layout_keys[i].label, on_layout_hotkey,
								 &layout_keys[i]);
	default_next_key();
#ifdef AOE_TEST
	for (size_t i = 0; i < 7; i++)
		obs_hotkey_register_frontend("aoe_test", "aoe_test", on_test_key, (void *)i);
#endif
	obs_frontend_add_tools_menu_item("AOE Multiview", on_menu, NULL);
	obs_frontend_add_save_callback(on_save, NULL);
	obs_frontend_add_event_callback(on_event, NULL);
	obs_add_tick_callback(on_tick, NULL);
	web_load();
	info("phiên bản %s", AOE_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_remove_tick_callback(on_tick, NULL);
	web_unload();
	obs_frontend_remove_event_callback(on_event, NULL);
	obs_frontend_remove_save_callback(on_save, NULL);
	clear_anim();
	drop_view();
	obs_weak_source_release(view.picture);
	free_labels();
	obs_source_release(settings_source);
	obs_data_release(settings_data);
	settings_source = NULL;
	settings_data = NULL;
	DeleteCriticalSection(&lock);
}
