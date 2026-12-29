/* Man Doc 9:16 - plugin OBS: them mot man hinh doc canh man chinh, lay nguon tu man chinh sang,
 * ghi hinh va dua ra camera ao rieng.
 *
 * Man doc la mot "canvas" phu cua OBS (co tu OBS 32) voi dung mot scene. OBS tu luu canvas, scene
 * va vi tri nguon theo bo scene; plugin chi luu thiet lap va phim tat cua minh.
 *
 * Phan luong: moi viec chay tren luong giao dien (UI), rieng draw_preview() chay tren luong
 * do hoa. `lock` bao ve `shared`, thu duy nhat hai luong dung chung. Khi giu `lock`, luong UI
 * khong goi ham nao cua OBS co the phai cho luong do hoa.
 */
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <util/dstr.h>
#include <graphics/matrix4.h>
#include "qt.h"
#include "../obs-compat.h"

OBS_DECLARE_MODULE()

#define TITLE "Màn dọc 9:16"
#define DOCK_ID "man-doc-916"
#define SCENE_NAME "Màn dọc"
#define MAIN_ID "man_doc_man_chinh"      /* nguon: hinh dang phat cua man chinh */
#define MAIN_NAME "Cả màn chính (đang phát)"
#define SETTINGS_ID "man_doc_thiet_lap"
#define CW 1080.0f
#define CH 1920.0f
#define MIN_SIZE 40.0f
#define MAX_ROWS 256
#define MAX_DARK 64
#define MB (1024ull * 1024ull)

#define info(fmt, ...) blog(LOG_INFO, "[man-doc] " fmt, ##__VA_ARGS__)
#define warn(fmt, ...) blog(LOG_WARNING, "[man-doc] " fmt, ##__VA_ARGS__)

static inline float fclamp(float v, float lo, float hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

/* ---------------------------------------------------------------- trang thai chung */

struct overlay {
	bool shown;         /* co nguon dang chon */
	bool straight;      /* khong xoay: ve va keo duoc cac nut goc, canh */
	struct vec2 quad[4]; /* bon goc theo toa do man doc: tren trai, tren phai, duoi phai, duoi trai */
	float guide_x, guide_y; /* duong giong, < 0 la khong co */
};

static CRITICAL_SECTION lock;
static struct {
	obs_canvas_t *canvas; /* muon cua `canvas` ben duoi */
	struct overlay over;
	float dpi;
	obs_source_t *look; /* nguon dang xem truoc trong hop thoai Them nguon, muon cua `pick` */
	bool look_main;     /* xem truoc ca man chinh */
	char dark[MAX_DARK][256]; /* ten cac scene ma nguon "ca man chinh" phai an */
	int n_dark;
	obs_source_t *hold; /* scene duoc giu lai thay cho scene bi an, muon cua `hold` */
} shared;

static bool ready, qt_ok;
static obs_canvas_t *canvas;
static obs_scene_t *scene;
static struct obs_video_info applied; /* thong so hinh da dat cho canvas */
static int64_t selected;              /* id nguon dang chon trong scene, 0 = khong */
static ULONGLONG save_at;             /* luc can luu lai, 0 = khong can */

static struct {
	QObj *box, *view, *add, *more, *up, *down, *del, *list, *rec, *cam, *setup, *status;
} ui;
static HWND child;
static obs_display_t *display;
static int child_w, child_h;
static UINT_PTR timer;

static obs_source_t *settings_source;
static obs_hotkey_id key_rec = OBS_INVALID_HOTKEY_ID, key_cam = OBS_INVALID_HOTKEY_ID;

static struct {
	int width; /* 1080 hoac 720 */
	char encoder[64], quality[16], format[16], folder[1024];
} cfg;

static struct {
	obs_output_t *out;
	obs_encoder_t *video, *audio;
	char path[1200];
	ULONGLONG started, checked;
	bool stopping;
} rec;
static obs_output_t *vcam;
static volatile LONG rec_code; /* ma ket thuc cua lan ghi gan nhat */
static volatile LONG rec_done; /* OBS da bao dung han */
static char notice[1400];      /* thong bao hien o dong trang thai */

static void say(const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vsnprintf(notice, sizeof(notice), fmt, args);
	va_end(args);
	info("%s", notice);
}

static void changed(void)
{
	save_at = GetTickCount64() + 1500;
}

/* ---------------------------------------------------------------- nguon "ca man chinh" */

static const char *main_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return MAIN_NAME;
}

static void *main_create(obs_data_t *s, obs_source_t *source)
{
	UNUSED_PARAMETER(s);
	return source;
}

static void main_destroy(void *data)
{
	UNUSED_PARAMETER(data);
}

static uint32_t main_width(void *data)
{
	UNUSED_PARAMETER(data);
	struct obs_video_info ovi;
	return obs_get_video_info(&ovi) ? ovi.base_width : 0;
}

static uint32_t main_height(void *data)
{
	UNUSED_PARAMETER(data);
	struct obs_video_info ovi;
	return obs_get_video_info(&ovi) ? ovi.base_height : 0;
}

/* Man chinh dang phat scene nam trong danh sach an? Xem o tung khung hinh, tren luong do hoa, vi plugin chi
 * biet scene da doi sau vai chuc ms, du de scene can an lot ra mot hai khung */
static bool main_dark(void)
{
	bool dark = false;
	obs_source_t *out = obs_get_output_source(0);
	if (out && obs_source_get_type(out) == OBS_SOURCE_TYPE_TRANSITION) {
		for (int side = 0; side < 2; side++) {
			obs_source_t *src = obs_transition_get_source(
				out, side ? OBS_TRANSITION_SOURCE_B : OBS_TRANSITION_SOURCE_A);
			const char *name = src ? obs_source_get_name(src) : NULL;
			EnterCriticalSection(&lock);
			for (int i = 0; name && i < shared.n_dark; i++)
				dark |= strcmp(shared.dark[i], name) == 0;
			LeaveCriticalSection(&lock);
			obs_source_release(src);
		}
	}
	obs_source_release(out);
	return dark;
}

static obs_source_t *held_scene(void)
{
	EnterCriticalSection(&lock);
	obs_source_t *src = shared.hold ? obs_source_get_ref(shared.hold) : NULL;
	LeaveCriticalSection(&lock);
	return src;
}

static void fill(gs_effect_t *solid, float x, float y, float w, float h, uint32_t abgr);

static void main_render(void *data, gs_effect_t *effect)
{
	UNUSED_PARAMETER(effect);
	if (!main_dark()) {
		obs_render_main_texture_src_color_only();
		return;
	}
	obs_source_t *src = held_scene();
	if (src) {
		/* nen den, de cho trong trong scene khong lo ra nguon o lop duoi */
		fill(obs_get_base_effect(OBS_EFFECT_SOLID), 0, 0, (float)main_width(data), (float)main_height(data),
		     0xFF000000);
		obs_source_video_render(src);
	}
	obs_source_release(src);
}

/* scene dang giu la con cua nguon nay, nen van chay va van duoc tinh la dang dung */
static void main_children(void *data, obs_source_enum_proc_t each, void *param)
{
	obs_source_t *src = held_scene();
	if (src)
		each(data, src, param);
	obs_source_release(src);
}

/* ---------------------------------------------------------------- tieng Monitor */

/* OBS phat tieng Monitor cua moi nguon dang hien, ke ca khi chi hien o man doc: nguoi dung se nghe
 * hai tieng chong nhau. Vi vay nguon chi co o man doc bi tat Monitor, den khi man chinh dung no. */
#define MAX_QUIET 128
static struct quiet {
	char uuid[40];
	int kind;     /* kieu Monitor truoc khi tat */
	bool allowed; /* nguoi dung tu bat lai Monitor: ton trong, khong tat nua */
} quiet[MAX_QUIET];
static int quiet_count;

struct sources {
	obs_source_t *s[512];
	int n;
	bool multiview; /* co AOE Multiview dang phat: plugin do tu lo tieng, dung bat lai giua chung */
};

static bool in_set(const struct sources *set, const obs_source_t *src)
{
	for (int i = 0; i < set->n; i++)
		if (set->s[i] == src)
			return true;
	return false;
}

static void collect_active(obs_source_t *parent, obs_source_t *src, void *param)
{
	UNUSED_PARAMETER(parent);
	struct sources *set = param;
	const char *id = obs_source_get_unversioned_id(src);
	if (id && strcmp(id, "aoe_multiview_frame") == 0)
		set->multiview = true;
	if (set->n < 512 && (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) && !in_set(set, src) &&
	    (src = obs_source_get_ref(src)) != NULL)
		set->s[set->n++] = src;
}

static void free_set(struct sources *set)
{
	for (int i = 0; i < set->n; i++)
		obs_source_release(set->s[i]);
	free(set);
}

static void set_monitor(const char *uuid, int kind)
{
	obs_source_t *src = obs_get_source_by_uuid(uuid);
	if (src)
		set_monitor_kind(src, kind);
	obs_source_release(src);
}

static void restore_monitor(void)
{
	while (quiet_count)
		if (!quiet[--quiet_count].allowed)
			set_monitor(quiet[quiet_count].uuid, quiet[quiet_count].kind);
}

static void watch_monitor(void)
{
	struct sources *on_main = calloc(1, sizeof(*on_main)), *here = calloc(1, sizeof(*here));
	for (uint32_t i = 0; i < MAX_CHANNELS; i++) {
		obs_source_t *out = obs_get_output_source(i);
		if (out) {
			collect_active(NULL, out, on_main);
			obs_source_enum_active_tree(out, collect_active, on_main);
		}
		obs_source_release(out);
	}
	obs_source_enum_active_tree(obs_scene_get_source(scene), collect_active, here);

	for (int i = quiet_count - 1; i >= 0; i--) {
		obs_source_t *src = obs_get_source_by_uuid(quiet[i].uuid);
		const bool main_has = src && in_set(on_main, src);
		if (src && !main_has && in_set(here, src)) {
			if (monitor_kind(src))
				quiet[i].allowed = true;
		} else if (!main_has || !on_main->multiview) {
			if (src && !quiet[i].allowed)
				set_monitor_kind(src, quiet[i].kind);
			quiet[i] = quiet[--quiet_count];
		}
		obs_source_release(src);
	}
	for (int i = 0; i < here->n; i++) {
		obs_source_t *src = here->s[i];
		const char *uuid = obs_source_get_uuid(src);
		if (in_set(on_main, src) || !monitor_kind(src) || quiet_count >= MAX_QUIET)
			continue;
		bool known = false;
		for (int k = 0; k < quiet_count; k++)
			known |= strcmp(quiet[k].uuid, uuid) == 0;
		if (known)
			continue;
		snprintf(quiet[quiet_count].uuid, sizeof(quiet[0].uuid), "%s", uuid);
		quiet[quiet_count].kind = monitor_kind(src);
		quiet[quiet_count++].allowed = false;
		set_monitor_kind(src, 0);
	}
	free_set(on_main);
	free_set(here);
}

/* ---------------------------------------------------------------- canvas doc */

static bool recording(void)
{
	return rec.out && obs_output_active(rec.out);
}

static bool vcam_on(void)
{
	return vcam && obs_output_active(vcam);
}

/* Thong so hinh cua man doc: theo man chinh, tru kich thuoc luon la 9:16 */
static bool wanted_video(struct obs_video_info *ovi)
{
	if (!obs_get_video_info(ovi))
		return false;
	ovi->base_width = (uint32_t)CW;
	ovi->base_height = (uint32_t)CH;
	ovi->output_width = cfg.width == 720 ? 720 : 1080;
	ovi->output_height = cfg.width == 720 ? 1280 : 1920;
	ovi->output_format = VIDEO_FORMAT_NV12; /* H.264 va camera ao deu can dang nay */
	if (ovi->colorspace == VIDEO_CS_2100_PQ || ovi->colorspace == VIDEO_CS_2100_HLG)
		ovi->colorspace = VIDEO_CS_709;
	return true;
}

static void watch_scenes(bool force);
static void remember_scene(const char *uuid);
static void set_hold(obs_source_t *parent, obs_source_t *child);
static void forget_scenes(void);
static bool find_main_picture(obs_scene_t *s, obs_sceneitem_t *item, void *param);

static bool refresh_item(obs_scene_t *s, obs_sceneitem_t *item, void *unused)
{
	UNUSED_PARAMETER(s);
	UNUSED_PARAMETER(unused);
	obs_sceneitem_force_update_transform(item);
	return true;
}

/* OBS 32 khong cho dat lai khung hinh cua canvas khi bat ky thu gi dang phat hay ghi, ke ca o man chinh.
 * Tao canvas moi thi duoc, nen chep scene sang do roi bo canvas cu. Khong dung obs_canvas_move_scene():
 * scene van tro toi khoa cua canvas cu, den luc bi huy thi OBS sap */
static bool swap_canvas(struct obs_video_info *want)
{
	obs_canvas_t *next = obs_frontend_add_canvas(TITLE " (moi)", want, ACTIVATE | SCENE_REF);
	if (!next)
		return false;
	if (!obs_canvas_has_video(next)) {
		obs_frontend_remove_canvas(next);
		obs_canvas_release(next);
		return false;
	}
	/* canvas chua co kich thuoc thi du lieu luc nap van con nguyen, luu lai chi lam hong vi tri */
	obs_source_t *from = obs_scene_get_source(scene);
	if (obs_canvas_has_video(canvas))
		obs_source_save(from);
	obs_data_t *d = obs_source_get_settings(from);
	obs_data_t *copy = obs_data_create_from_json(obs_data_get_json(d));
	obs_data_release(d);
	obs_scene_t *fresh_scene = copy ? obs_canvas_scene_create(next, SCENE_NAME) : NULL;
	if (!fresh_scene) {
		obs_data_release(copy);
		obs_frontend_remove_canvas(next);
		obs_canvas_release(next);
		return false;
	}
	obs_source_update(obs_scene_get_source(fresh_scene), copy);
	obs_source_load(obs_scene_get_source(fresh_scene));
	obs_data_release(copy);

	obs_canvas_t *old = canvas;
	obs_scene_t *old_scene = scene;
	EnterCriticalSection(&lock);
	if (shared.canvas)
		shared.canvas = next;
	LeaveCriticalSection(&lock);
	obs_canvas_set_channel(next, 0, obs_scene_get_source(fresh_scene));
	obs_canvas_set_channel(old, 0, NULL);
	canvas = next;
	scene = fresh_scene;
	obs_canvas_scene_remove(old_scene);
	obs_scene_release(old_scene);
	obs_wait_for_destroy_queue(); /* scene cu phai huy xong khi canvas cu con song */
	obs_frontend_remove_canvas(old);
	obs_canvas_release(old);
	obs_canvas_set_name(next, TITLE);
	return true;
}

static void heal_positions(void);

/* Dat lai khi vua mo bo scene, doi do phan giai xuat, hoac nguoi dung doi FPS cua OBS */
static void apply_video(void)
{
	struct obs_video_info want;
	if (!canvas || !wanted_video(&want))
		return;
	if (obs_canvas_has_video(canvas) && want.fps_num == applied.fps_num && want.fps_den == applied.fps_den &&
	    want.output_width == applied.output_width && want.colorspace == applied.colorspace &&
	    want.range == applied.range && want.scale_type == applied.scale_type)
		return;
	if (recording() || vcam_on())
		return; /* thu lai o nhip sau, khi da dung */
	static bool failed;
	if (!obs_canvas_reset_video(canvas, &want) && !swap_canvas(&want)) {
		if (!failed)
			warn("khong dat duoc thong so hinh cho man doc");
		failed = true; /* nhip sau thu lai, khong ghi log nua */
		return;
	}
	failed = false;
	applied = want;
	heal_positions();
	obs_scene_enum_items(scene, refresh_item, NULL);
	info("man doc %ux%u, %.2f fps", want.output_width, want.output_height,
	     (double)want.fps_num / (double)want.fps_den);
}

/* OBS nap bo scene truoc khi man doc co kich thuoc. Bo scene kieu cu (toa do diem anh) ma OBS doi sang
 * kieu moi (toa do ti le) luc do thi moi vi tri bi chia cho 0. Khi ay nap lai scene tu du lieu goc, luc nay
 * kich thuoc da co. Du lieu tung bi luu trong tinh trang hong thi dat nguon ve vi tri mac dinh. */
struct item_sources {
	obs_source_t *s[256];
	int n;
	bool broken;
};

static bool check_item(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct item_sources *all = param;
	struct vec2 pos, scale, bounds;
	obs_sceneitem_get_pos(item, &pos);
	obs_sceneitem_get_scale(item, &scale);
	obs_sceneitem_get_bounds(item, &bounds);
	if (!isfinite(pos.x + pos.y) || !isfinite(scale.x + scale.y) || !isfinite(bounds.x + bounds.y))
		all->broken = true;
	/* ban 1.3.0 mo lai lan nua thi luu co thanh 0: nguon van con ma khong bao gio thay */
	if (scale.x == 0 || scale.y == 0 ||
	    (obs_sceneitem_get_bounds_type(item) != OBS_BOUNDS_NONE && (bounds.x <= 0 || bounds.y <= 0)))
		all->broken = true;
	if (all->n < 256)
		all->s[all->n++] = obs_source_get_ref(obs_sceneitem_get_source(item));
	return true;
}

static bool has_point(obs_data_t *item, const char *key, bool is_size)
{
	obs_data_t *v = obs_data_get_obj(item, key);
	const bool ok = v && obs_data_has_user_value(v, "x") && obs_data_has_user_value(v, "y") &&
			isfinite(obs_data_get_double(v, "x")) && isfinite(obs_data_get_double(v, "y")) &&
			(!is_size || (obs_data_get_double(v, "x") != 0 && obs_data_get_double(v, "y") != 0));
	obs_data_release(v);
	return ok;
}

static void put_point(obs_data_t *item, const char *key, double x, double y)
{
	obs_data_t *v = obs_data_create();
	obs_data_set_double(v, "x", x);
	obs_data_set_double(v, "y", y);
	obs_data_set_obj(item, key, v);
	obs_data_release(v);
}

static void heal_positions(void)
{
	static const char *const relative[] = {"pos_rel", "scale_rel", "bounds_rel", "scale_ref"};
	struct item_sources all = {.n = 0};
	obs_scene_enum_items(scene, check_item, &all);
	if (all.broken && obs_canvas_has_video(canvas)) {
		obs_source_t *src = obs_scene_get_source(scene);
		obs_data_t *d = obs_source_get_settings(src);
		obs_data_array_t *items = obs_data_get_array(d, "items");
		for (size_t i = 0; i < obs_data_array_count(items); i++) {
			obs_data_t *one = obs_data_array_item(items, i);
			for (int k = 0; k < 4; k++)
				obs_data_erase(one, relative[k]);
			const bool boxed = obs_data_get_int(one, "bounds_type") != OBS_BOUNDS_NONE;
			if (!has_point(one, "pos", false) || !has_point(one, "scale", true) ||
			    !has_point(one, "bounds", boxed)) {
				put_point(one, "pos", 0, 0);
				put_point(one, "scale", 1, 1);
				put_point(one, "bounds", CW, CW * 9 / 16);
			}
			obs_data_release(one);
		}
		obs_data_array_release(items);
		obs_data_release(d);
		obs_source_load(src); /* `all` giu cac nguon song trong luc OBS go item cu, tao item moi */
		info("nap lai vi tri %d nguon", all.n);
	}
	for (int i = 0; i < all.n; i++)
		obs_source_release(all.s[i]);
}

static void attach(void)
{
	if (canvas)
		return;
	canvas = obs_get_canvas_by_name(TITLE);
	if (canvas && obs_canvas_removed(canvas)) {
		obs_canvas_release(canvas);
		canvas = NULL;
	}
	if (!canvas) {
		struct obs_video_info ovi;
		if (!wanted_video(&ovi))
			return;
		canvas = obs_frontend_add_canvas(TITLE, &ovi, ACTIVATE | SCENE_REF);
		if (!canvas) {
			warn("OBS khong tao duoc canvas");
			return;
		}
		applied = ovi;
	}
	scene = obs_canvas_get_scene_by_name(canvas, SCENE_NAME);
	if (!scene)
		scene = obs_canvas_scene_create(canvas, SCENE_NAME);
	apply_video();
	heal_positions();
	restore_monitor(); /* con lai trong bo scene tu lan truoc; nhip toi se xet lai */
	obs_canvas_set_channel(canvas, 0, obs_scene_get_source(scene));
	watch_monitor();
	obs_source_t *whole = NULL;
	obs_scene_enum_items(scene, find_main_picture, &whole);
	if (whole) {
		obs_data_t *d = obs_source_get_settings(whole);
		remember_scene(obs_data_get_string(d, "gan_nhat"));
		obs_data_release(d);
	}
	watch_scenes(true);
	EnterCriticalSection(&lock);
	shared.canvas = canvas;
	LeaveCriticalSection(&lock);
}

static void finish_record(bool now);

/* Dung ghi, tat camera ao va cho xong han: canvas sap bien mat cung bo scene */
static void stop_outputs(void)
{
	if (recording())
		obs_output_stop(rec.out);
	if (vcam_on())
		obs_output_stop(vcam);
	for (int i = 0; i < 500 && (recording() || vcam_on()); i++)
		Sleep(10);
	if (recording())
		obs_output_force_stop(rec.out);
	if (vcam_on())
		obs_output_force_stop(vcam);
	finish_record(true);
	obs_output_release(vcam);
	vcam = NULL;
}

static void detach(void)
{
	stop_outputs();
	restore_monitor();
	forget_scenes();
	EnterCriticalSection(&lock);
	shared.canvas = NULL;
	memset(&shared.over, 0, sizeof(shared.over));
	LeaveCriticalSection(&lock);
	obs_scene_release(scene);
	obs_canvas_release(canvas);
	scene = NULL;
	canvas = NULL;
	selected = 0;
	memset(&applied, 0, sizeof(applied));
}

/* ---------------------------------------------------------------- khung cua tung nguon */

struct rect {
	float x, y, w, h;
};

static obs_sceneitem_t *item_by_id(int64_t id)
{
	return scene && id ? obs_scene_find_sceneitem_by_id(scene, id) : NULL;
}

/* bon goc cua nguon; tra ve true neu khong xoay, khong lat, khi do `r` dung duoc */
static bool item_rect(obs_sceneitem_t *item, struct rect *r, struct vec2 quad[4])
{
	struct matrix4 m;
	obs_sceneitem_get_box_transform(item, &m);
	if (quad) {
		static const float px[4] = {0, 1, 1, 0}, py[4] = {0, 0, 1, 1};
		for (int i = 0; i < 4; i++)
			vec2_set(&quad[i], m.t.x + px[i] * m.x.x + py[i] * m.y.x,
				 m.t.y + px[i] * m.x.y + py[i] * m.y.y);
	}
	r->x = m.t.x;
	r->y = m.t.y;
	r->w = m.x.x;
	r->h = m.y.y;
	return fabsf(m.x.y) < 0.01f && fabsf(m.y.x) < 0.01f && r->w > 0 && r->h > 0;
}

static void set_rect(obs_sceneitem_t *item, const struct rect *r)
{
	struct vec2 pos, size, one;
	vec2_set(&pos, r->x, r->y);
	vec2_set(&size, r->w, r->h);
	vec2_set(&one, 1, 1);
	obs_sceneitem_defer_update_begin(item);
	if (obs_sceneitem_get_bounds_type(item) == OBS_BOUNDS_NONE) {
		obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
		obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
		obs_sceneitem_set_scale(item, &one);
	}
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_set_bounds(item, &size);
	obs_sceneitem_defer_update_end(item);
	obs_sceneitem_force_update_transform(item);
}

static void set_mode(obs_sceneitem_t *item, enum obs_bounds_type type, const struct rect *r)
{
	obs_sceneitem_set_bounds_type(item, type);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
	obs_sceneitem_set_bounds_crop(item, type == OBS_BOUNDS_SCALE_OUTER);
	obs_sceneitem_set_rot(item, 0);
	set_rect(item, r);
}

/* kich thuoc hinh sau khi cat; false neu luong chua ket noi nen chua biet */
static bool picture_size(obs_sceneitem_t *item, float *w, float *h)
{
	struct obs_sceneitem_crop c;
	obs_source_t *src = obs_sceneitem_get_source(item);
	obs_sceneitem_get_crop(item, &c);
	*w = (float)obs_source_get_width(src) - (float)(c.left + c.right);
	*h = (float)obs_source_get_height(src) - (float)(c.top + c.bottom);
	return *w >= 2 && *h >= 2;
}

/* Dua ve dang "khung om sat hinh, phan bi cat ghi ro bang so diem anh", de keo canh la cat hinh.
 * sx, sy: mot diem anh cua nguon bang bao nhieu diem tren man doc */
static bool normalize(obs_sceneitem_t *item, struct rect *r, float *sx, float *sy)
{
	float w, h;
	if (!item_rect(item, r, NULL) || !picture_size(item, &w, &h))
		return false;
	*sx = r->w / w;
	*sy = r->h / h;
	const enum obs_bounds_type type = obs_sceneitem_get_bounds_type(item);
	if (type == OBS_BOUNDS_NONE || type == OBS_BOUNDS_STRETCH)
		return true;
	if (type == OBS_BOUNDS_SCALE_OUTER && obs_sceneitem_get_bounds_crop(item)) {
		struct obs_sceneitem_crop c;
		const float s = fmaxf(*sx, *sy);
		const int cut_x = (int)lroundf((w - r->w / s) / 2), cut_y = (int)lroundf((h - r->h / s) / 2);
		obs_sceneitem_get_crop(item, &c);
		c.left += cut_x;
		c.right += cut_x;
		c.top += cut_y;
		c.bottom += cut_y;
		obs_sceneitem_set_crop(item, &c);
		*sx = *sy = s;
	} else {
		const float s = fminf(*sx, *sy);
		r->x += (r->w - w * s) / 2;
		r->y += (r->h - h * s) / 2;
		r->w = w * s;
		r->h = h * s;
		*sx = *sy = s;
	}
	set_mode(item, OBS_BOUNDS_SCALE_INNER, r);
	return true;
}

static void fit_item(obs_sceneitem_t *item, bool cover)
{
	const struct rect all = {0, 0, CW, CH};
	const struct obs_sceneitem_crop none = {0, 0, 0, 0};
	obs_sceneitem_set_crop(item, &none);
	if (cover) {
		set_mode(item, OBS_BOUNDS_SCALE_OUTER, &all);
	} else {
		float w, h;
		struct rect r = all;
		if (picture_size(item, &w, &h)) {
			const float s = fminf(CW / w, CH / h);
			r = (struct rect){(CW - w * s) / 2, (CH - h * s) / 2, w * s, h * s};
		}
		set_mode(item, OBS_BOUNDS_SCALE_INNER, &r);
	}
	changed();
}

struct bottom {
	obs_sceneitem_t *skip;
	float y;
};

static bool find_bottom(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct bottom *b = param;
	struct rect r;
	if (item != b->skip && obs_sceneitem_visible(item) && item_rect(item, &r, NULL) && r.y + r.h > b->y)
		b->y = r.y + r.h;
	return true;
}

/* Nguon vua them: hinh co the chua co, hoac doi kich thuoc khi nguoi dung con dang chinh thuoc tinh.
 * Trong vai phut dau, con chua ai dung toi vi tri thi dat lai cho vua hinh that */
static struct {
	int64_t id;
	float w, h;
	bool text, placed;
	struct vec2 pos, box;
	ULONGLONG until;
} fresh;

/* Nguon moi rong het man, xep ngay duoi cac nguon da co; het cho thi dat giua.
 * Rieng chu giu co chu that, neu keo rong ra thi vai chu cung to bang ca man */
static void place(obs_sceneitem_t *item)
{
	float w, h;
	const bool known = picture_size(item, &w, &h);
	const float aspect = known ? w / h : 16.0f / 9.0f; /* chua co hinh: doan 16:9 */
	struct rect r = {0, 0, CW, CW / aspect};
	if (fresh.text) {
		const float k = known ? fminf(1, fminf(CW / w, CH / h)) : 1;
		r.w = known ? w * k : 0;
		r.h = known ? h * k : 0;
		r.x = (CW - r.w) / 2;
	} else if (r.h > CH) {
		r.h = CH;
		r.w = CH * aspect;
		r.x = (CW - r.w) / 2;
	}
	struct bottom b = {item, 0};
	obs_scene_enum_items(scene, find_bottom, &b);
	r.y = b.y + r.h <= CH + 1 ? b.y : (CH - r.h) / 2;
	if (fresh.text) {
		struct vec2 pos, scale;
		vec2_set(&pos, r.x, r.y);
		vec2_set(&scale, known ? r.w / w : 1, known ? r.h / h : 1);
		obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		obs_sceneitem_set_pos(item, &pos);
		obs_sceneitem_set_scale(item, &scale);
		obs_sceneitem_force_update_transform(item);
	} else {
		set_mode(item, OBS_BOUNDS_SCALE_INNER, &r);
	}
	fresh.placed = known;
	fresh.w = w;
	fresh.h = h;
	obs_sceneitem_get_pos(item, &fresh.pos);
	obs_sceneitem_get_bounds(item, &fresh.box);
}

static void settle_fresh(void)
{
	float w, h;
	struct vec2 pos, box;
	obs_sceneitem_t *item = item_by_id(fresh.id);
	if (!item || GetTickCount64() > fresh.until) {
		fresh.id = 0;
		return;
	}
	if (!picture_size(item, &w, &h) || (fresh.placed && w == fresh.w && h == fresh.h))
		return;
	struct obs_sceneitem_crop c;
	obs_sceneitem_get_pos(item, &pos);
	obs_sceneitem_get_bounds(item, &box);
	obs_sceneitem_get_crop(item, &c);
	const enum obs_bounds_type want = fresh.text ? OBS_BOUNDS_NONE : OBS_BOUNDS_SCALE_INNER;
	if (!vec2_close(&pos, &fresh.pos, 0.5f) || !vec2_close(&box, &fresh.box, 0.5f) || c.left || c.top ||
	    c.right || c.bottom || obs_sceneitem_get_bounds_type(item) != want) {
		fresh.id = 0; /* nguoi dung da tu dat */
		return;
	}
	place(item);
	changed();
}

static void add_source(obs_source_t *src, bool visible)
{
	if (!scene || !src)
		return;
	obs_sceneitem_t *item = obs_scene_add(scene, src);
	if (!item) {
		say("Không thêm được nguồn \"%s\".", obs_source_get_name(src));
		return;
	}
	selected = obs_sceneitem_get_id(item);
	memset(&fresh, 0, sizeof(fresh));
	fresh.id = selected;
	fresh.text = obs_source_get_icon_type(obs_source_get_id(src)) == OBS_ICON_TYPE_TEXT;
	fresh.until = GetTickCount64() + 5 * 60 * 1000;
	place(item);
	obs_sceneitem_set_visible(item, visible);
	watch_scenes(true);
	*notice = 0;
	watch_monitor();
	changed();
}

static void add_main_picture(bool visible)
{
	obs_source_t *src = obs_get_source_by_name(MAIN_NAME);
	if (src && strcmp(obs_source_get_unversioned_id(src), MAIN_ID) != 0) {
		obs_source_release(src);
		src = NULL;
	}
	if (!src)
		src = obs_source_create(MAIN_ID, MAIN_NAME, NULL, NULL);
	add_source(src, visible);
	obs_source_release(src);
}

/* ---------------------------------------------------------------- an theo scene cua man chinh */

/* Rieng nguon "ca man chinh" thi khong an ma giu lai scene gan nhat truoc do, xem update_hold().
 *
 * Moi nguon o man doc co the kem danh sach scene: khi man chinh dang phat mot trong cac scene do thi
 * nguon tu an, roi di thi tu hien. Danh sach nam trong private settings cua nguon nen OBS tu luu.
 * AUTO_HIDDEN phan biet "plugin da an" voi "nguoi dung tu an", de chi hien lai cai minh da an. */
#define HIDE_LIST "man_doc_an_theo_scene"
#define AUTO_HIDDEN "man_doc_da_tu_an"

static char on_air[3][256]; /* ten scene dang phat; khi dang chuyen canh thi gom ca hai scene */

/* so sanh theo ten, vi Studio Mode phat ban sao cua scene: khac uuid nhung cung ten */
static bool airing(const char *uuid)
{
	obs_source_t *src = obs_get_source_by_uuid(uuid);
	const char *name = src ? obs_source_get_name(src) : NULL;
	bool yes = false;
	for (int i = 0; name && i < 3; i++)
		yes |= *on_air[i] && strcmp(on_air[i], name) == 0;
	obs_source_release(src);
	return yes;
}

static int hide_count(obs_sceneitem_t *item)
{
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_array_t *list = obs_data_get_array(d, HIDE_LIST);
	int n = 0;
	for (size_t i = 0; i < obs_data_array_count(list); i++) {
		obs_data_t *one = obs_data_array_item(list, i);
		obs_source_t *src = obs_get_source_by_uuid(obs_data_get_string(one, "uuid"));
		n += src != NULL; /* scene da bi xoa thi khong tinh */
		obs_source_release(src);
		obs_data_release(one);
	}
	obs_data_array_release(list);
	obs_data_release(d);
	return n;
}

static bool is_main_picture(obs_sceneitem_t *item)
{
	const char *kind = obs_source_get_unversioned_id(obs_sceneitem_get_source(item));
	return kind && strcmp(kind, MAIN_ID) == 0;
}

static bool apply_hide(obs_scene_t *s, obs_sceneitem_t *item, void *unused)
{
	UNUSED_PARAMETER(s);
	UNUSED_PARAMETER(unused);
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_array_t *list = obs_data_get_array(d, HIDE_LIST);
	bool hide = false;
	const bool whole = is_main_picture(item);
	for (size_t i = 0; i < obs_data_array_count(list) && !hide && !whole; i++) {
		obs_data_t *one = obs_data_array_item(list, i);
		hide = airing(obs_data_get_string(one, "uuid"));
		obs_data_release(one);
	}
	if (hide && obs_sceneitem_visible(item)) {
		obs_data_set_bool(d, AUTO_HIDDEN, true);
		obs_sceneitem_set_visible(item, false);
	} else if (!hide && obs_data_get_bool(d, AUTO_HIDDEN)) {
		obs_data_set_bool(d, AUTO_HIDDEN, false);
		obs_sceneitem_set_visible(item, true);
	}
	obs_data_array_release(list);
	obs_data_release(d);
	return true;
}

static bool collect_dark(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	char(*names)[256] = param;
	if (!is_main_picture(item))
		return true;
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_array_t *list = obs_data_get_array(d, HIDE_LIST);
	int n = 0;
	while (n < MAX_DARK && *names[n])
		n++;
	for (size_t i = 0; i < obs_data_array_count(list) && n < MAX_DARK; i++) {
		obs_data_t *one = obs_data_array_item(list, i);
		obs_source_t *src = obs_get_source_by_uuid(obs_data_get_string(one, "uuid"));
		if (src)
			snprintf(names[n++], 256, "%s", obs_source_get_name(src));
		obs_source_release(src);
		obs_data_release(one);
	}
	obs_data_array_release(list);
	obs_data_release(d);
	return true;
}

static struct {
	obs_source_t *parent, *child; /* nguon "ca man chinh" va scene dang giu cho no, deu giu tham chieu */
	char past[16][40];            /* uuid cac scene da phat, moi nhat dung dau */
} hold;

static void set_hold(obs_source_t *parent, obs_source_t *child)
{
	if (!parent || !child)
		parent = child = NULL;
	if (parent == hold.parent && child == hold.child)
		return;
	obs_source_t *old_parent = hold.parent, *old = hold.child;
	if (child && !obs_source_add_active_child(parent, child)) /* them truoc, bo sau: scene khong bi ngat */
		parent = child = NULL;
	hold.parent = obs_source_get_ref(parent);
	hold.child = obs_source_get_ref(child);
	EnterCriticalSection(&lock);
	shared.hold = hold.child;
	LeaveCriticalSection(&lock);
	if (old)
		obs_source_remove_active_child(old_parent, old);
	obs_source_release(old);
	obs_source_release(old_parent);
}

static void forget_scenes(void)
{
	set_hold(NULL, NULL);
	memset(hold.past, 0, sizeof(hold.past));
	memset(on_air, 0, sizeof(on_air));
}

static void remember_scene(const char *uuid)
{
	int i = 0;
	if (!uuid || !*uuid)
		return;
	while (i < 15 && strcmp(hold.past[i], uuid) != 0)
		i++;
	memmove(hold.past[1], hold.past[0], sizeof(hold.past[0]) * (size_t)i);
	snprintf(hold.past[0], sizeof(hold.past[0]), "%s", uuid);
}

static bool find_main_picture(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	if (is_main_picture(item))
		*(obs_source_t **)param = obs_sceneitem_get_source(item);
	return true;
}

/* Scene gan nhat khong bi an luon duoc giu san, ke ca luc no dang phat o man chinh, de khi man chinh roi di
 * thi no chay tiep lien mach chu khong bi tat roi bat lai */
static void update_hold(char dark[][256], int n_dark)
{
	obs_source_t *parent = NULL, *pick_src = NULL;
	obs_scene_enum_items(scene, find_main_picture, &parent);
	for (int i = 0; parent && n_dark && i < 16 && !pick_src; i++) {
		obs_source_t *src = *hold.past[i] ? obs_get_source_by_uuid(hold.past[i]) : NULL;
		bool ok = src && !obs_source_removed(src) && obs_scene_from_source(src);
		for (int k = 0; ok && k < n_dark; k++)
			ok = strcmp(dark[k], obs_source_get_name(src)) != 0;
		if (ok)
			pick_src = src;
		else
			obs_source_release(src);
	}
	set_hold(parent, pick_src);
	if (pick_src) {
		/* OBS luu kem bo scene, de mo lai dung luc dang o scene bi an van co hinh */
		obs_data_t *d = obs_source_get_settings(parent);
		obs_data_set_string(d, "gan_nhat", obs_source_get_uuid(pick_src));
		obs_data_release(d);
	}
	obs_source_release(pick_src);
}

/* khong goi changed(): luu xuong dia sau moi lan chuyen scene se lam khung giao dien khung lai. Lan luu
 * nao cua OBS cung ghi du ca hai trang thai, va attach() xet lai tu dau khi mo */
/* chi xet lai khi scene dang phat thay doi, nen nguoi dung van bat tat tay duoc giua chung */
static void watch_scenes(bool force)
{
	char now[3][256] = {{0}};
	obs_source_t *out = obs_get_output_source(0), *src[3] = {obs_frontend_get_current_scene(), NULL, NULL};
	if (out && obs_source_get_type(out) == OBS_SOURCE_TYPE_TRANSITION) {
		src[1] = obs_transition_get_source(out, OBS_TRANSITION_SOURCE_A);
		src[2] = obs_transition_get_source(out, OBS_TRANSITION_SOURCE_B);
	}
	for (int i = 0; i < 3; i++) {
		if (src[i])
			snprintf(now[i], sizeof(now[i]), "%s", obs_source_get_name(src[i]));
		if (i == 0 && src[0] && strcmp(hold.past[0], obs_source_get_uuid(src[0])) != 0)
			remember_scene(obs_source_get_uuid(src[0]));
		obs_source_release(src[i]);
	}
	obs_source_release(out);
	if (hold.child && obs_source_removed(hold.child))
		force = true;
	if (!force && memcmp(now, on_air, sizeof(now)) == 0)
		return;
	memcpy(on_air, now, sizeof(now));
	if (!scene)
		return;
	obs_scene_enum_items(scene, apply_hide, NULL);
	static char names[MAX_DARK][256];
	memset(names, 0, sizeof(names));
	obs_scene_enum_items(scene, collect_dark, names);
	EnterCriticalSection(&lock);
	memcpy(shared.dark, names, sizeof(names));
	for (shared.n_dark = 0; shared.n_dark < MAX_DARK && *names[shared.n_dark];)
		shared.n_dark++;
	const int n_dark = shared.n_dark;
	LeaveCriticalSection(&lock);
	update_hold(names, n_dark);
}

/* nguoi dung tu bam an, hien: quen viec plugin da an */
static void set_visible_by_user(obs_sceneitem_t *item, bool on)
{
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_set_bool(d, AUTO_HIDDEN, false);
	obs_data_release(d);
	obs_sceneitem_set_visible(item, on);
	changed();
}

static void remove_item(int64_t id)
{
	obs_sceneitem_t *item = item_by_id(id);
	if (!item)
		return;
	obs_sceneitem_remove(item);
	if (selected == id)
		selected = 0;
	watch_scenes(true);
	changed();
}

static void move_order(enum obs_order_movement how)
{
	obs_sceneitem_t *item = item_by_id(selected);
	if (!item)
		return;
	obs_sceneitem_set_order(item, how);
	changed();
}

/* ---------------------------------------------------------------- ghi hinh */

static bool has_encoder(const char *id)
{
	const char *have;
	for (size_t i = 0; obs_enum_encoder_types(i, &have); i++)
		if (strcmp(have, id) == 0)
			return true;
	return false;
}

static const char *const encoders[][2] = {
	{"obs_nvenc_h264_tex", "Card NVIDIA (NVENC)"},
	{"h264_texture_amf", "Card AMD"},
	{"obs_qsv11_v2", "Intel QuickSync"},
	{"obs_x264", "CPU (x264, nặng máy hơn)"},
};
#define N_ENC (sizeof(encoders) / sizeof(encoders[0]))

static obs_data_t *encoder_settings(const char *id)
{
	const int level = strcmp(cfg.quality, "high") == 0 ? 18 : strcmp(cfg.quality, "small") == 0 ? 27 : 22;
	obs_data_t *s = obs_data_create();
	if (strcmp(id, "obs_x264") == 0) {
		obs_data_set_string(s, "rate_control", "CRF");
		obs_data_set_int(s, "crf", level);
		obs_data_set_string(s, "preset", "veryfast");
	} else {
		obs_data_set_string(s, "rate_control", "CQP");
		obs_data_set_int(s, "cqp", level);
	}
	obs_data_set_string(s, "profile", "high");
	obs_data_set_int(s, "keyint_sec", 2);
	return s;
}

static ULONGLONG free_bytes(const char *folder)
{
	wchar_t *w = NULL;
	ULARGE_INTEGER left = {.QuadPart = ~0ull};
	os_utf8_to_wcs_ptr(folder, 0, &w);
	if (w && !GetDiskFreeSpaceExW(w, &left, NULL, NULL))
		left.QuadPart = ~0ull;
	bfree(w);
	return left.QuadPart;
}

static bool record_folder(char *out, size_t size)
{
	snprintf(out, size, "%s", cfg.folder);
	if (!*out) {
		char *obs_path = obs_frontend_get_current_record_output_path();
		snprintf(out, size, "%s", obs_path ? obs_path : "");
		bfree(obs_path);
	}
	for (char *c = out; *c; c++)
		if (*c == '\\')
			*c = '/';
	size_t n = strlen(out);
	if (n > 3 && out[n - 1] == '/')
		out[n - 1] = 0;
	return *out && os_mkdirs(out) != MKDIR_ERROR;
}

static void on_rec_stop(void *unused, calldata_t *cd)
{
	UNUSED_PARAMETER(unused);
	InterlockedExchange(&rec_code, (LONG)calldata_int(cd, "code"));
	InterlockedExchange(&rec_done, 1);
}

static void drop_record(void)
{
	obs_output_release(rec.out);
	obs_encoder_release(rec.video);
	obs_encoder_release(rec.audio);
	rec.out = NULL;
	rec.video = rec.audio = NULL;
}

static bool try_record(const char *id)
{
	const bool mkv = strcmp(cfg.format, "mkv") == 0;
	obs_data_t *s = encoder_settings(id);
	obs_data_t *as = obs_data_create();
	obs_data_t *os = obs_data_create();
	obs_data_set_int(as, "bitrate", 192);
	obs_data_set_string(os, "path", rec.path);
	rec.video = obs_video_encoder_create(id, "Màn dọc: hình", s, NULL);
	rec.audio = obs_audio_encoder_create("ffmpeg_aac", "Màn dọc: tiếng", as, 0, NULL);
	rec.out = obs_output_create(mkv ? "ffmpeg_muxer" : "mp4_output", "Màn dọc: ghi hình", os, NULL);
	obs_data_release(s);
	obs_data_release(as);
	obs_data_release(os);
	bool ok = rec.video && rec.audio && rec.out;
	if (ok) {
		obs_encoder_set_video(rec.video, obs_canvas_get_video(canvas));
		obs_encoder_set_audio(rec.audio, obs_get_audio());
		obs_output_set_video_encoder(rec.out, rec.video);
		obs_output_set_audio_encoder(rec.out, rec.audio, 0);
		signal_handler_connect(obs_output_get_signal_handler(rec.out), "stop", on_rec_stop, NULL);
		InterlockedExchange(&rec_code, OBS_OUTPUT_SUCCESS);
		InterlockedExchange(&rec_done, 0);
		ok = obs_output_start(rec.out);
	}
	if (!ok) {
		const char *why = rec.out ? obs_output_get_last_error(rec.out) : NULL;
		warn("khong ghi duoc bang %s: %s", id, why ? why : "khong ro");
		drop_record();
	}
	return ok;
}

static void start_record(void)
{
	if (rec.out || !canvas || !scene)
		return;
	char folder[1024];
	apply_video();
	if (!record_folder(folder, sizeof(folder))) {
		say("Không mở được thư mục lưu video. Hãy chọn thư mục khác trong Thiết lập (nút bánh răng).");
		return;
	}
	if (free_bytes(folder) < 500 * MB) {
		say("Ổ đĩa lưu video chỉ còn %llu MB, không ghi được. Hãy dọn bớt hoặc chọn thư mục khác trong Thiết lập.",
		    free_bytes(folder) / MB);
		return;
	}
	const time_t now = time(NULL);
	char stamp[64];
	strftime(stamp, sizeof(stamp), "%Y-%m-%d %H-%M-%S", localtime(&now));
	const char *ext = strcmp(cfg.format, "mkv") == 0 ? "mkv" : "mp4";
	snprintf(rec.path, sizeof(rec.path), "%s/Màn dọc %s.%s", folder, stamp, ext);
	for (int i = 2; os_file_exists(rec.path) && i < 100; i++)
		snprintf(rec.path, sizeof(rec.path), "%s/Màn dọc %s (%d).%s", folder, stamp, i, ext);

	bool ok = *cfg.encoder && has_encoder(cfg.encoder) && try_record(cfg.encoder);
	for (size_t i = 0; !ok && i < N_ENC; i++)
		if (strcmp(cfg.encoder, encoders[i][0]) != 0 && has_encoder(encoders[i][0]))
			ok = try_record(encoders[i][0]);
	if (!ok) {
		say("Không bắt đầu ghi được. Hãy chọn bộ mã hóa khác trong Thiết lập.");
		return;
	}
	rec.started = rec.checked = GetTickCount64();
	rec.stopping = false;
	*notice = 0;
	info("ghi vao %s bang %s", rec.path, obs_encoder_get_id(rec.video));
}

static void stop_record(void)
{
	if (recording() && !rec.stopping) {
		rec.stopping = true;
		obs_output_stop(rec.out);
	}
}

/* goi moi nhip: don dep khi viec ghi da dung han; `now`: khong cho OBS bao nua */
static void finish_record(bool now)
{
	if (!rec.out || (!now && (!InterlockedCompareExchange(&rec_done, 0, 0) || obs_output_active(rec.out))))
		return;
	const long code = InterlockedCompareExchange(&rec_code, 0, 0);
	const char *why = obs_output_get_last_error(rec.out);
	if (code == OBS_OUTPUT_SUCCESS)
		say("Đã lưu: %s", rec.path);
	else if (code == OBS_OUTPUT_NO_SPACE)
		say("Ổ đĩa đầy nên đã dừng ghi. Phần đã ghi: %s", rec.path);
	else
		say("Việc ghi bị dừng do lỗi %ld%s%s. Phần đã ghi: %s", code, why ? ": " : "", why ? why : "", rec.path);
	drop_record();
}

static void toggle_record(void)
{
	if (rec.out)
		stop_record();
	else
		start_record();
}

/* ---------------------------------------------------------------- camera ao */

static void toggle_vcam(void)
{
	if (vcam_on()) {
		obs_output_stop(vcam);
		return;
	}
	if (!canvas)
		return;
	if (obs_frontend_virtualcam_active()) {
		say("Camera ảo của OBS đang phát màn chính. Windows chỉ có một camera ảo OBS: bấm Stop Virtual Camera ở màn chính trước, rồi bật lại ở đây.");
		return;
	}
	apply_video();
	if (!vcam)
		vcam = obs_output_create("virtualcam_output", "Màn dọc: camera ảo", NULL, NULL);
	if (!vcam) {
		say("Máy chưa có camera ảo của OBS. Hãy chạy lại bộ cài OBS và giữ mục Virtual Camera.");
		return;
	}
	obs_output_set_media(vcam, obs_canvas_get_video(canvas), obs_get_audio());
	if (!obs_output_start(vcam)) {
		say("Không bật được camera ảo. Có thể một cửa sổ OBS khác đang dùng nó.");
		return;
	}
	*notice = 0;
	info("camera ao dang phat man doc");
}

/* ---------------------------------------------------------------- khung xem: toa do */

static float dpi_scale(void)
{
	const UINT dpi = child ? GetDpiForWindow(child) : 96;
	return dpi ? (float)dpi / 96.0f : 1.0f;
}

struct map {
	float s, x, y; /* diem man hinh = toa do man doc * s + (x, y) */
};

static struct map map_view(float w, float h, float dpi)
{
	const float pad = 10 * dpi;
	struct map m;
	m.s = fmaxf(fminf((w - 2 * pad) / CW, (h - 2 * pad) / CH), 0.01f);
	m.x = floorf((w - CW * m.s) / 2);
	m.y = floorf((h - CH * m.s) / 2);
	return m;
}

static struct vec2 to_canvas(int px, int py)
{
	const struct map m = map_view((float)child_w, (float)child_h, dpi_scale());
	struct vec2 v;
	vec2_set(&v, ((float)px - m.x) / m.s, ((float)py - m.y) / m.s);
	return v;
}

static float per_pixel(void)
{
	return dpi_scale() / map_view((float)child_w, (float)child_h, dpi_scale()).s;
}

static void publish_overlay(float guide_x, float guide_y)
{
	struct overlay o = {.guide_x = guide_x, .guide_y = guide_y};
	struct rect r;
	obs_sceneitem_t *item = item_by_id(selected);
	if (item) {
		o.straight = item_rect(item, &r, o.quad);
		o.shown = true;
	}
	const float dpi = dpi_scale();
	EnterCriticalSection(&lock);
	shared.over = o;
	shared.dpi = dpi;
	LeaveCriticalSection(&lock);
}

/* ---------------------------------------------------------------- khung xem: ve (luong do hoa) */

static void fill(gs_effect_t *solid, float x, float y, float w, float h, uint32_t abgr)
{
	struct vec4 color;
	vec4_from_rgba(&color, abgr);
	gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &color);
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0);
	while (gs_effect_loop(solid, "Solid"))
		gs_draw_sprite(NULL, 0, (uint32_t)fmaxf(w, 1), (uint32_t)fmaxf(h, 1));
	gs_matrix_pop();
}

static void frame(gs_effect_t *solid, float x, float y, float w, float h, float t, uint32_t abgr)
{
	fill(solid, x, y, w, t, abgr);
	fill(solid, x, y + h - t, w, t, abgr);
	fill(solid, x, y, t, h, abgr);
	fill(solid, x + w - t, y, t, h, abgr);
}

static void draw_preview(void *unused, uint32_t cx, uint32_t cy)
{
	UNUSED_PARAMETER(unused);
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	EnterCriticalSection(&lock);
	const struct overlay o = shared.over;
	const float dpi = shared.dpi > 0 ? shared.dpi : 1;
	const struct map m = map_view((float)cx, (float)cy, dpi);

	gs_viewport_push();
	gs_projection_push();
	gs_ortho(0, (float)cx, 0, (float)cy, -100, 100);
	gs_set_viewport(0, 0, (int)cx, (int)cy);
	frame(solid, m.x - 1, m.y - 1, CW * m.s + 2, CH * m.s + 2, 1, 0xFF6A6059);
	fill(solid, m.x, m.y, CW * m.s, CH * m.s, 0xFF000000);
	if (shared.canvas) {
		gs_ortho(0, CW, 0, CH, -100, 100);
		gs_set_viewport((int)m.x, (int)m.y, (int)(CW * m.s), (int)(CH * m.s));
		obs_render_canvas_texture_src_color_only(shared.canvas);
		gs_ortho(0, (float)cx, 0, (float)cy, -100, 100);
		gs_set_viewport(0, 0, (int)cx, (int)cy);
	}
	LeaveCriticalSection(&lock);

	const uint32_t line = 0xFF4BB0E3; /* vang, thu tu ABGR */
	const float t = fmaxf(1, floorf(2 * dpi)), k = floorf(8 * dpi);
	if (o.shown && o.straight) {
		const float x = m.x + o.quad[0].x * m.s, y = m.y + o.quad[0].y * m.s;
		const float w = (o.quad[2].x - o.quad[0].x) * m.s, h = (o.quad[2].y - o.quad[0].y) * m.s;
		frame(solid, x, y, w, h, t, line);
		for (int i = 0; i < 9; i++)
			if (i != 4)
				fill(solid, x + w * (float)(i % 3) / 2 - k / 2, y + h * (float)(i / 3) / 2 - k / 2, k,
				     k, line);
	} else if (o.shown) {
		struct vec4 color;
		vec4_from_rgba(&color, line);
		gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &color);
		while (gs_effect_loop(solid, "Solid")) {
			gs_render_start(true);
			for (int i = 0; i < 5; i++)
				gs_vertex2f(m.x + o.quad[i % 4].x * m.s, m.y + o.quad[i % 4].y * m.s);
			gs_render_stop(GS_LINESTRIP);
		}
	}
	if (o.guide_x >= 0 && o.shown)
		fill(solid, m.x + o.guide_x * m.s, m.y, 1, CH * m.s, 0xFFFFD040);
	if (o.guide_y >= 0 && o.shown)
		fill(solid, m.x, m.y + o.guide_y * m.s, CW * m.s, 1, 0xFFFFD040);
	gs_projection_pop();
	gs_viewport_pop();
}

/* ---------------------------------------------------------------- khung xem: chuot, phim */

static struct {
	enum { IDLE, MOVE, RESIZE, CROP } mode;
	int hx, hy; /* nut dang keo: -1, 0, 1 */
	int64_t id, under; /* under: nguon tren cung ngay duoi chuot, se chon neu chi bam */
	bool moved;
	int px, py;
	struct vec2 from;
	struct rect box;
	struct obs_sceneitem_crop crop;
	float sx, sy;
} drag;

struct hit {
	struct vec2 at;
	int64_t id, want;
	bool want_hit;
};

static bool inside_quad(const struct vec2 q[4], const struct vec2 *p)
{
	int pos = 0, neg = 0;
	for (int i = 0; i < 4; i++) {
		const struct vec2 *a = &q[i], *b = &q[(i + 1) % 4];
		const float side = (b->x - a->x) * (p->y - a->y) - (b->y - a->y) * (p->x - a->x);
		pos += side > 0;
		neg += side < 0;
	}
	return !pos || !neg;
}

static bool test_item(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct hit *h = param;
	struct vec2 q[4];
	struct rect r;
	if (!obs_sceneitem_visible(item))
		return true;
	item_rect(item, &r, q);
	if (inside_quad(q, &h->at)) {
		h->id = obs_sceneitem_get_id(item); /* liet ke tu duoi len: cai cuoi la tren cung */
		if (h->id == h->want)
			h->want_hit = true;
	}
	return true;
}

static bool find_handle(const struct vec2 *at, int *hx, int *hy)
{
	obs_sceneitem_t *item = item_by_id(selected);
	struct rect r;
	if (!item || !item_rect(item, &r, NULL))
		return false;
	const float reach = 9 * per_pixel();
	for (int i = 0; i < 9; i++) {
		const float x = r.x + r.w * (float)(i % 3) / 2, y = r.y + r.h * (float)(i / 3) / 2;
		if (i != 4 && fabsf(at->x - x) <= reach && fabsf(at->y - y) <= reach) {
			*hx = i % 3 - 1;
			*hy = i / 3 - 1;
			return true;
		}
	}
	return false;
}

static void drag_begin(int px, int py)
{
	memset(&drag, 0, sizeof(drag));
	if (!scene)
		return;
	drag.from = to_canvas(px, py);
	drag.px = px;
	drag.py = py;
	obs_sceneitem_t *item;
	if (find_handle(&drag.from, &drag.hx, &drag.hy)) {
		item = item_by_id(selected);
		drag.id = selected;
		item_rect(item, &drag.box, NULL);
		drag.mode = drag.hx && drag.hy ? RESIZE : CROP;
		return;
	}
	struct hit h = {.at = drag.from, .want = selected};
	obs_scene_enum_items(scene, test_item, &h);
	drag.under = h.id;
	if (!h.want_hit)
		selected = h.id;
	item = item_by_id(selected);
	if (item) {
		drag.id = selected;
		item_rect(item, &drag.box, NULL);
		struct vec2 pos;
		obs_sceneitem_get_pos(item, &pos);
		drag.sx = pos.x; /* vi tri goc, co the khac goc tren trai neu nguon bi xoay */
		drag.sy = pos.y;
		drag.mode = MOVE;
	}
	publish_overlay(-1, -1);
}

struct edges {
	obs_sceneitem_t *skip;
	float x[MAX_ROWS * 2 + 3], y[MAX_ROWS * 2 + 3];
	int n;
};

static bool add_edges(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct edges *e = param;
	struct rect r;
	if (item != e->skip && obs_sceneitem_visible(item) && item_rect(item, &r, NULL) && e->n < MAX_ROWS * 2) {
		e->x[e->n] = r.x;
		e->y[e->n++] = r.y;
		e->x[e->n] = r.x + r.w;
		e->y[e->n++] = r.y + r.h;
	}
	return true;
}

/* cac duong de hit vao: mep va giua man doc, mep cac nguon khac. Phan tu 0 la duong giua */
static void collect_edges(struct edges *e, obs_sceneitem_t *skip)
{
	e->skip = skip;
	e->x[0] = CW / 2;
	e->x[1] = 0;
	e->x[2] = CW;
	e->y[0] = CH / 2;
	e->y[1] = 0;
	e->y[2] = CH;
	e->n = 3;
	obs_scene_enum_items(scene, add_edges, e);
}

/* lech can bu de `v` trung duong gan nhat; `middle`: chi xet duong giua, nguoc lai bo duong giua */
static bool snap_to(const float *lines, int n, float v, bool middle, float *best, float *offset, float *guide)
{
	bool found = false;
	for (int i = middle ? 0 : 1; i < (middle ? 1 : n); i++) {
		const float d = lines[i] - v;
		if (fabsf(d) < *best) {
			*best = fabsf(d);
			*offset = d;
			*guide = lines[i];
			found = true;
		}
	}
	return found;
}

static void drag_move(int px, int py)
{
	if (drag.mode == IDLE)
		return;
	if (!drag.moved && abs(px - drag.px) < 3 && abs(py - drag.py) < 3)
		return;
	obs_sceneitem_t *item = item_by_id(drag.id);
	if (!item) {
		drag.mode = IDLE;
		return;
	}
	if (!drag.moved && drag.mode == CROP) {
		if (!normalize(item, &drag.box, &drag.sx, &drag.sy)) {
			say("Nguồn này chưa có hình nên chưa cắt được cạnh.");
			drag.mode = IDLE;
			return;
		}
		obs_sceneitem_get_crop(item, &drag.crop);
	}
	drag.moved = true;
	const struct vec2 at = to_canvas(px, py);
	float dx = at.x - drag.from.x, dy = at.y - drag.from.y, gx = -1, gy = -1;
	const float reach = GetKeyState(VK_CONTROL) < 0 ? 0 : 8 * per_pixel();
	const struct rect b = drag.box;
	struct edges *e = malloc(sizeof(*e));
	collect_edges(e, item);

	if (drag.mode == MOVE) {
		if (GetKeyState(VK_SHIFT) < 0) { /* giu thang hang */
			if (fabsf(dx) > fabsf(dy))
				dy = 0;
			else
				dx = 0;
		}
		float best = reach, off = 0;
		snap_to(e->x, e->n, b.x + dx, false, &best, &off, &gx);
		snap_to(e->x, e->n, b.x + b.w + dx, false, &best, &off, &gx);
		snap_to(e->x, e->n, b.x + b.w / 2 + dx, true, &best, &off, &gx);
		dx += off;
		best = reach;
		off = 0;
		snap_to(e->y, e->n, b.y + dy, false, &best, &off, &gy);
		snap_to(e->y, e->n, b.y + b.h + dy, false, &best, &off, &gy);
		snap_to(e->y, e->n, b.y + b.h / 2 + dy, true, &best, &off, &gy);
		dy += off;
		struct vec2 pos;
		vec2_set(&pos, drag.sx + dx, drag.sy + dy);
		obs_sceneitem_set_pos(item, &pos);
	} else if (drag.mode == RESIZE) {
		const float ax = drag.hx > 0 ? b.x : b.x + b.w, ay = drag.hy > 0 ? b.y : b.y + b.h;
		float s = fmaxf((b.w + dx * (float)drag.hx) / b.w, (b.h + dy * (float)drag.hy) / b.h);
		s = fmaxf(s, MIN_SIZE / fminf(b.w, b.h));
		float best = reach, off = 0;
		if (snap_to(e->x, e->n, ax + (float)drag.hx * b.w * s, false, &best, &off, &gx))
			s += off * (float)drag.hx / b.w;
		best = reach;
		off = 0;
		if (gx < 0 && snap_to(e->y, e->n, ay + (float)drag.hy * b.h * s, false, &best, &off, &gy))
			s += off * (float)drag.hy / b.h;
		s = fmaxf(s, 0.02f);
		const struct rect r = {drag.hx > 0 ? ax : ax - b.w * s, drag.hy > 0 ? ay : ay - b.h * s, b.w * s,
				       b.h * s};
		set_rect(item, &r);
	} else {
		/* keo canh = cat hinh; keo nguoc ra thi lay lai phan da cat */
		struct obs_sceneitem_crop c = drag.crop;
		struct rect r = b;
		float best = reach, off = 0;
		if (drag.hx) {
			const float edge = drag.hx > 0 ? b.x + b.w : b.x;
			snap_to(e->x, e->n, edge + dx, false, &best, &off, &gx);
			const float had = (float)(drag.hx > 0 ? c.right : c.left);
			const float cut = roundf(fclamp(-(dx + off) * (float)drag.hx / drag.sx, -had,
							(b.w - MIN_SIZE) / drag.sx));
			*(drag.hx > 0 ? &c.right : &c.left) = (int)(had + cut);
			r.w = b.w - cut * drag.sx;
			if (drag.hx < 0)
				r.x = b.x + cut * drag.sx;
		} else {
			const float edge = drag.hy > 0 ? b.y + b.h : b.y;
			snap_to(e->y, e->n, edge + dy, false, &best, &off, &gy);
			const float had = (float)(drag.hy > 0 ? c.bottom : c.top);
			const float cut = roundf(fclamp(-(dy + off) * (float)drag.hy / drag.sy, -had,
							(b.h - MIN_SIZE) / drag.sy));
			*(drag.hy > 0 ? &c.bottom : &c.top) = (int)(had + cut);
			r.h = b.h - cut * drag.sy;
			if (drag.hy < 0)
				r.y = b.y + cut * drag.sy;
		}
		obs_sceneitem_set_crop(item, &c);
		set_rect(item, &r);
	}
	free(e);
	obs_sceneitem_force_update_transform(item);
	publish_overlay(gx, gy);
}

static void drag_end(void)
{
	if (drag.mode == MOVE && !drag.moved && drag.under)
		selected = drag.under;
	if (drag.moved)
		changed();
	drag.mode = IDLE;
	publish_overlay(-1, -1);
}

static void open_properties(int64_t id)
{
	obs_sceneitem_t *item = item_by_id(id);
	if (item)
		obs_frontend_open_source_properties(obs_sceneitem_get_source(item));
}

static void hide_dialog(int64_t id);

static void item_menu(int64_t id)
{
	enum { COVER, FIT, WIDE, CENTER, UP, DOWN, TOP, BOTTOM, SHOW, BY_SCENE, PROPS, FILTERS, TRANSFORM, REMOVE, COUNT };
	obs_sceneitem_t *item = item_by_id(id);
	if (!item)
		return;
	const bool visible = obs_sceneitem_visible(item);
	const char *const text[COUNT] = {
		"Lấp đầy màn dọc (cắt hai bên)", "Vừa khít trong màn dọc", "Rộng hết chiều ngang", "Đưa vào giữa",
		"Lên một lớp", "Xuống một lớp", "Lên trên cùng", "Xuống dưới cùng",
		visible ? "Ẩn" : "Hiện", "Ẩn theo scene của màn chính...", "Thuộc tính nguồn...", "Bộ lọc...", "Sửa vị trí, cắt hình...",
		"Xóa khỏi màn dọc"};
	QObj *menu = qt_new(), *act[COUNT];
	qt.QMenu_new(menu, NULL);
	for (int i = 0; i < COUNT; i++) {
		if (i == UP || i == SHOW || i == PROPS || i == REMOVE)
			qt.menu_addSeparator(menu);
		act[i] = qt_action(menu, text[i], true);
	}
	QPt at;
	qt.cursor_pos(&at);
	QObj *picked = qt.menu_exec(menu, &at, NULL);
	int n = 0;
	while (n < COUNT && act[n] != picked)
		n++;
	qt.deleteLater(menu);
	item = item_by_id(id); /* co the da mat trong luc menu mo */
	if (!item || !picked)
		return;
	obs_source_t *src = obs_sceneitem_get_source(item);
	struct rect r;
	float w, h;
	switch (n) {
	case COVER:
	case FIT:
		fit_item(item, n == COVER);
		break;
	case WIDE:
		item_rect(item, &r, NULL);
		if (picture_size(item, &w, &h)) {
			const float mid = r.y + r.h / 2;
			r = (struct rect){0, mid - CW * h / w / 2, CW, CW * h / w};
			set_mode(item, OBS_BOUNDS_SCALE_INNER, &r);
		}
		break;
	case CENTER:
		if (item_rect(item, &r, NULL)) {
			r.x = (CW - r.w) / 2;
			r.y = (CH - r.h) / 2;
			set_rect(item, &r);
		}
		break;
	case UP:
		obs_sceneitem_set_order(item, OBS_ORDER_MOVE_UP);
		break;
	case DOWN:
		obs_sceneitem_set_order(item, OBS_ORDER_MOVE_DOWN);
		break;
	case TOP:
		obs_sceneitem_set_order(item, OBS_ORDER_MOVE_TOP);
		break;
	case BOTTOM:
		obs_sceneitem_set_order(item, OBS_ORDER_MOVE_BOTTOM);
		break;
	case SHOW:
		set_visible_by_user(item, !visible);
		break;
	case BY_SCENE:
		hide_dialog(id);
		break;
	case PROPS:
		obs_frontend_open_source_properties(src);
		break;
	case FILTERS:
		obs_frontend_open_source_filters(src);
		break;
	case TRANSFORM:
		obs_frontend_open_sceneitem_edit_transform(item);
		break;
	case REMOVE:
		remove_item(id);
		break;
	default:
		return;
	}
	changed();
}

static void nudge(WPARAM key)
{
	obs_sceneitem_t *item = item_by_id(selected);
	if (!item)
		return;
	const float step = GetKeyState(VK_SHIFT) < 0 ? 10 : 1;
	struct vec2 pos;
	obs_sceneitem_get_pos(item, &pos);
	pos.x += key == VK_LEFT ? -step : key == VK_RIGHT ? step : 0;
	pos.y += key == VK_UP ? -step : key == VK_DOWN ? step : 0;
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_force_update_transform(item);
	publish_overlay(-1, -1);
	changed();
}

static void close_display(void)
{
	obs_display_destroy(display);
	display = NULL;
}

static LRESULT CALLBACK view_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	const int px = GET_X_LPARAM(lp), py = GET_Y_LPARAM(lp);
	switch (msg) {
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT:
		ValidateRect(hwnd, NULL);
		return 0;
	case WM_LBUTTONDOWN:
		SetFocus(hwnd);
		SetCapture(hwnd);
		drag_begin(px, py);
		return 0;
	case WM_MOUSEMOVE:
		if (wp & MK_LBUTTON)
			drag_move(px, py);
		return 0;
	case WM_LBUTTONUP:
		if (GetCapture() == hwnd)
			ReleaseCapture(); /* WM_CAPTURECHANGED ket thuc viec keo */
		return 0;
	case WM_CAPTURECHANGED:
		drag_end();
		return 0;
	case WM_LBUTTONDBLCLK:
		open_properties(selected);
		return 0;
	case WM_RBUTTONUP:
		drag_begin(px, py);
		drag_end();
		item_menu(selected);
		return 0;
	case WM_KEYDOWN:
		if (wp == VK_DELETE)
			remove_item(selected);
		else if (wp >= VK_LEFT && wp <= VK_DOWN)
			nudge(wp);
		return 0;
	case WM_SETCURSOR: {
		POINT p;
		int hx = 0, hy = 0;
		GetCursorPos(&p);
		ScreenToClient(hwnd, &p);
		const struct vec2 at = to_canvas(p.x, p.y);
		LPCWSTR shape = (LPCWSTR)IDC_ARROW;
		if (find_handle(&at, &hx, &hy))
			shape = (LPCWSTR)(!hx ? IDC_SIZENS : !hy ? IDC_SIZEWE : hx == hy ? IDC_SIZENWSE : IDC_SIZENESW);
		SetCursor(LoadCursorW(NULL, shape));
		return TRUE;
	}
	case WM_DESTROY:
		close_display();
		child = NULL;
		return 0;
	default:
		return DefWindowProcW(hwnd, msg, wp, lp);
	}
}

/* Khung xem la cua so con dat trong o trong cua Qt; Qt co the tao lai o nay khi keo dock ra vao */
static void keep_view(void)
{
	const HWND host = (HWND)qt.winId(ui.view);
	RECT r;
	if (!host || !GetClientRect(host, &r))
		return;
	const int w = r.right > 0 ? r.right : 1, h = r.bottom > 0 ? r.bottom : 1;
	if (child && GetParent(child) != host)
		DestroyWindow(child);
	if (!child) {
		child = CreateWindowExW(0, L"ManDocView", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, w, h, host,
					NULL, GetModuleHandleW(L"man-doc-916.dll"), NULL);
		if (!child)
			return;
		child_w = w;
		child_h = h;
		const struct gs_init_data gi = {.window = {.hwnd = child},
						.cx = (uint32_t)w,
						.cy = (uint32_t)h,
						.format = GS_BGRA,
						.zsformat = GS_ZS_NONE};
		display = obs_display_create(&gi, 0x26211F);
		obs_display_add_draw_callback(display, draw_preview, NULL);
	} else if (w != child_w || h != child_h) {
		MoveWindow(child, 0, 0, w, h, FALSE);
		child_w = w;
		child_h = h;
		obs_display_resize(display, (uint32_t)w, (uint32_t)h);
	}
	const bool on = IsWindowVisible(child);
	if (display && on != obs_display_enabled(display))
		obs_display_set_enabled(display, on);
}

/* ---------------------------------------------------------------- danh sach nguon */

struct rows {
	int64_t id[MAX_ROWS];
	bool visible[MAX_ROWS];
	char name[MAX_ROWS][160];
	int n;
};
static struct rows rows; /* dung thu tu dang hien: lop tren cung o dong dau */

static bool collect_row(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct rows *r = param;
	if (r->n < MAX_ROWS) {
		r->id[r->n] = obs_sceneitem_get_id(item);
		r->visible[r->n] = obs_sceneitem_visible(item);
		const int hidden = hide_count(item);
		int used = snprintf(r->name[r->n], sizeof(r->name[0]), "%.120s",
				    obs_source_get_name(obs_sceneitem_get_source(item)));
		if (hidden)
			snprintf(r->name[r->n] + used, sizeof(r->name[0]) - (size_t)used, "  (ẩn ở %d scene)", hidden);
		r->n++;
	}
	return true;
}

static void refresh_list(void)
{
	static struct rows raw, now;
	memset(&raw, 0, sizeof(raw));
	memset(&now, 0, sizeof(now));
	if (scene)
		obs_scene_enum_items(scene, collect_row, &raw);
	now.n = raw.n;
	int row = -1;
	for (int i = 0; i < raw.n; i++) {
		const int k = raw.n - 1 - i;
		now.id[i] = raw.id[k];
		now.visible[i] = raw.visible[k];
		memcpy(now.name[i], raw.name[k], sizeof(now.name[0]));
		if (now.id[i] == selected)
			row = i;
	}
	if (row < 0)
		selected = 0;
	const bool same = memcmp(&now, &rows, sizeof(rows)) == 0;
	if (same && qt.list_row(ui.list) == row)
		return;
	qt.blockSignals(ui.list, true);
	if (!same) {
		rows = now;
		qt.list_clear(ui.list);
		for (int i = 0; i < rows.n; i++) {
			QObj *it = qt_new();
			QStr s = qstr(rows.name[i]);
			qt.QListWidgetItem_new(it, &s, NULL, 0);
			qt.QString_free(&s);
			qt.item_setFlags(it, 1 | 16 | 32); /* chon duoc, co o danh dau, bat */
			QVar v;
			qt.QVariant_new(&v, rows.visible[i] ? 2 : 0);
			qt.item_setData(it, 10, &v); /* Qt::CheckStateRole */
			qt.QVariant_free(&v);
			qt.list_insert(ui.list, i, it);
		}
	}
	qt.list_setRow(ui.list, row);
	qt.blockSignals(ui.list, false);
}

static void on_row_changed(void **args)
{
	const int row = *(int *)args[1];
	selected = row >= 0 && row < rows.n ? rows.id[row] : 0;
	publish_overlay(-1, -1);
}

static void on_item_changed(void **args)
{
	QObj *it = *(QObj **)args[1];
	for (int i = 0; i < rows.n; i++) {
		if (qt.list_item(ui.list, i) != it)
			continue;
		QVar v;
		qt.item_data(it, &v, 10);
		const bool on = qt.QVariant_toInt(&v, NULL) != 0;
		qt.QVariant_free(&v);
		obs_sceneitem_t *item = item_by_id(rows.id[i]);
		if (item && obs_sceneitem_visible(item) != on) {
			set_visible_by_user(item, on);
		}
		return;
	}
}

static void on_list_double(void **args)
{
	UNUSED_PARAMETER(args);
	open_properties(selected);
}

static void on_list_menu(void **args)
{
	UNUSED_PARAMETER(args);
	item_menu(selected);
}

/* ---------------------------------------------------------------- hop thoai them nguon */

/* Cung cach lam viec voi nut + cua OBS: ben trai la loai nguon, ben phai tao moi hoac dung lai nguon
 * da co. Them hai muc rieng cho man doc: ca man chinh, va moi thu dang nam trong cac scene. */
#define MAX_TYPES 200
#define MAX_PICK 1000

enum kind { FROM_MAIN, RECENT, MAKE, SCENE, HEADING };

struct type {
	enum kind kind;
	char id[128], name[200]; /* id khong kem phien ban */
	bool old, video;
};

static struct {
	QObj *dlg, *types, *title, *note, *name, *create, *have, *view, *visible, *add;
	struct type type[MAX_TYPES];
	int n_types;
	struct {
		obs_source_t *src; /* giu tham chieu trong luc hop thoai mo; NULL la ca man chinh */
		bool main;
	} row[MAX_PICK];
	int n_rows;
	obs_source_t *look; /* dang xem truoc, da inc_showing */
	bool look_main;
	HWND child;
	obs_display_t *display;
	int w, h;
	char open[40]; /* uuid nguon vua tao, mo thuoc tinh sau khi hop thoai dong */
} pick;

static void draw_look(void *unused, uint32_t cx, uint32_t cy)
{
	UNUSED_PARAMETER(unused);
	EnterCriticalSection(&lock);
	obs_source_t *src = shared.look ? obs_source_get_ref(shared.look) : NULL;
	const bool whole = shared.look_main;
	LeaveCriticalSection(&lock);
	struct obs_video_info ovi;
	float w = 0, h = 0;
	if (whole && obs_get_video_info(&ovi)) {
		w = (float)ovi.base_width;
		h = (float)ovi.base_height;
	} else if (src) {
		w = (float)obs_source_get_width(src);
		h = (float)obs_source_get_height(src);
	}
	if (w >= 1 && h >= 1) {
		const float k = fminf((float)cx / w, (float)cy / h);
		const int vw = (int)(w * k), vh = (int)(h * k);
		gs_viewport_push();
		gs_projection_push();
		gs_ortho(0, w, 0, h, -100, 100);
		gs_set_viewport(((int)cx - vw) / 2, ((int)cy - vh) / 2, vw, vh);
		if (whole)
			obs_render_main_texture_src_color_only();
		else
			obs_source_video_render(src);
		gs_projection_pop();
		gs_viewport_pop();
	}
	obs_source_release(src);
}

static void look_at(obs_source_t *src, bool whole)
{
	obs_source_t *old = pick.look;
	if (src == old && whole == pick.look_main)
		return;
	pick.look = src ? obs_source_get_ref(src) : NULL;
	pick.look_main = whole;
	if (pick.look)
		obs_source_inc_showing(pick.look); /* de nguon chua hien o dau cung co hinh */
	EnterCriticalSection(&lock);
	shared.look = pick.look;
	shared.look_main = whole;
	LeaveCriticalSection(&lock);
	if (old) {
		obs_source_dec_showing(old);
		obs_source_release(old);
	}
}

static LRESULT CALLBACK look_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg) {
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT:
		ValidateRect(hwnd, NULL);
		return 0;
	case WM_DESTROY:
		obs_display_destroy(pick.display);
		pick.display = NULL;
		pick.child = NULL;
		return 0;
	default:
		return DefWindowProcW(hwnd, msg, wp, lp);
	}
}

static void keep_look(void)
{
	RECT r;
	const HWND host = (HWND)qt.winId(pick.view);
	if (!host || !GetClientRect(host, &r) || r.right < 1 || r.bottom < 1)
		return;
	if (!pick.child) {
		pick.child = CreateWindowExW(0, L"ManDocLook", L"", WS_CHILD | WS_VISIBLE, 0, 0, r.right, r.bottom,
					     host, NULL, GetModuleHandleW(L"man-doc-916.dll"), NULL);
		if (!pick.child)
			return;
		const struct gs_init_data gi = {.window = {.hwnd = pick.child},
						.cx = (uint32_t)r.right,
						.cy = (uint32_t)r.bottom,
						.format = GS_BGRA,
						.zsformat = GS_ZS_NONE};
		pick.display = obs_display_create(&gi, 0x26211F);
		obs_display_add_draw_callback(pick.display, draw_look, NULL);
	} else if (r.right != pick.w || r.bottom != pick.h) {
		MoveWindow(pick.child, 0, 0, r.right, r.bottom, FALSE);
		obs_display_resize(pick.display, (uint32_t)r.right, (uint32_t)r.bottom);
	}
	pick.w = r.right;
	pick.h = r.bottom;
}

/* bieu tuong lay tu cua so chinh cua OBS, nen dung theo giao dien dang chon */
static void set_icon(QObj *item, enum obs_icon_type type, bool is_scene)
{
	static const char *const names[] = {
		[OBS_ICON_TYPE_IMAGE] = "imageIcon",
		[OBS_ICON_TYPE_COLOR] = "colorIcon",
		[OBS_ICON_TYPE_SLIDESHOW] = "slideshowIcon",
		[OBS_ICON_TYPE_AUDIO_INPUT] = "audioInputIcon",
		[OBS_ICON_TYPE_AUDIO_OUTPUT] = "audioOutputIcon",
		[OBS_ICON_TYPE_DESKTOP_CAPTURE] = "desktopCapIcon",
		[OBS_ICON_TYPE_WINDOW_CAPTURE] = "windowCapIcon",
		[OBS_ICON_TYPE_GAME_CAPTURE] = "gameCapIcon",
		[OBS_ICON_TYPE_CAMERA] = "cameraIcon",
		[OBS_ICON_TYPE_TEXT] = "textIcon",
		[OBS_ICON_TYPE_MEDIA] = "mediaIcon",
		[OBS_ICON_TYPE_BROWSER] = "browserIcon",
		[OBS_ICON_TYPE_PROCESS_AUDIO_OUTPUT] = "audioProcessOutputIcon",
	};
	const char *name = (size_t)type < sizeof(names) / sizeof(names[0]) ? names[type] : NULL;
	QVar v;
	qt.property(obs_frontend_get_main_window(), &v, is_scene ? "sceneIcon" : name ? name : "defaultIcon");
	qt.item_setData(item, 1, &v); /* Qt::DecorationRole */
	qt.QVariant_free(&v);
}

static QObj *list_add(QObj *list, int row, const char *text)
{
	QObj *it = qt_new();
	QStr s = qstr(text);
	qt.QListWidgetItem_new(it, &s, NULL, 0);
	qt.QString_free(&s);
	qt.list_insert(list, row, it);
	return it;
}

static bool usable(obs_source_t *src)
{
	const uint32_t flags = obs_source_get_output_flags(src);
	return !obs_source_removed(src) && (flags & OBS_SOURCE_VIDEO) && !(flags & OBS_SOURCE_CAP_DISABLED);
}

static void row_add(obs_source_t *src, const char *indent)
{
	char text[600];
	if (pick.n_rows >= MAX_PICK)
		return;
	const bool is_scene = src && obs_source_is_scene(src);
	snprintf(text, sizeof(text), "%s%s", indent, src ? obs_source_get_name(src) : MAIN_NAME);
	QObj *it = list_add(pick.have, pick.n_rows, text);
	set_icon(it, src ? obs_source_get_icon_type(obs_source_get_id(src)) : OBS_ICON_TYPE_DESKTOP_CAPTURE, is_scene);
	pick.row[pick.n_rows].main = !src;
	pick.row[pick.n_rows++].src = src ? obs_source_get_ref(src) : NULL;
}

static void rows_clear(void)
{
	look_at(NULL, false);
	qt.blockSignals(pick.have, true);
	qt.list_clear(pick.have);
	qt.blockSignals(pick.have, false);
	for (int i = 0; i < pick.n_rows; i++)
		obs_source_release(pick.row[i].src);
	pick.n_rows = 0;
}

struct gather {
	const char *id; /* NULL: moi loai */
	obs_source_t *src[MAX_PICK];
	int n;
};

static bool gather_source(void *param, obs_source_t *src)
{
	struct gather *g = param;
	const char *id = obs_source_get_unversioned_id(src);
	if (g->n < MAX_PICK && usable(src) && !obs_source_is_scene(src) && !obs_source_is_group(src) &&
	    (!g->id || strcmp(g->id, id) == 0) && (src = obs_source_get_ref(src)) != NULL)
		g->src[g->n++] = src;
	return true;
}

static bool gather_item(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct gather *g = param;
	obs_source_t *src = obs_sceneitem_get_source(item);
	if (obs_sceneitem_is_group(item)) {
		obs_sceneitem_group_enum_items(item, gather_item, param);
		return true;
	}
	for (int i = 0; i < g->n; i++)
		if (g->src[i] == src)
			return true;
	if (g->n < MAX_PICK && usable(src) && !obs_source_is_scene(src) && (src = obs_source_get_ref(src)) != NULL)
		g->src[g->n++] = src;
	return true;
}

static void gather_free(struct gather *g)
{
	for (int i = 0; i < g->n; i++)
		obs_source_release(g->src[i]);
	g->n = 0;
}

static const struct type *current_type(void)
{
	const int i = qt.list_row(pick.types);
	return i >= 0 && i < pick.n_types ? &pick.type[i] : NULL;
}

static void free_name(char *out, size_t size, const char *base)
{
	obs_source_t *taken;
	snprintf(out, size, "%s", base);
	for (int i = 2; (taken = obs_get_source_by_name(out)) != NULL; i++) {
		obs_source_release(taken);
		snprintf(out, size, "%s %d", base, i);
	}
}

static void on_pick_rows(void **args)
{
	UNUSED_PARAMETER(args);
	char text[80];
	int n = 0, first = -1;
	const int now = qt.list_row(pick.have);
	for (int i = 0; i < pick.n_rows; i++) {
		if (!qt.item_isSelected(qt.list_item(pick.have, i)))
			continue;
		n++;
		if (first < 0 || i == now)
			first = i;
	}
	if (n > 1)
		snprintf(text, sizeof(text), "Thêm %d nguồn đã chọn", n);
	else
		snprintf(text, sizeof(text), "Thêm nguồn đã chọn");
	qt_text(qt.button_setText, pick.add, text);
	qt.setEnabled(pick.add, n > 0);
	look_at(first >= 0 ? pick.row[first].src : NULL, first >= 0 && pick.row[first].main);
}

static void on_pick_type(void **args)
{
	UNUSED_PARAMETER(args);
	const struct type *t = current_type();
	if (!t || t->kind == HEADING)
		return;
	rows_clear();
	struct gather *g = calloc(1, sizeof(*g));
	struct obs_frontend_source_list scenes = {0};
	if (t->kind == FROM_MAIN || t->kind == SCENE)
		obs_frontend_get_scenes(&scenes);
	if (t->kind == FROM_MAIN)
		row_add(NULL, "");
	for (size_t i = 0; i < scenes.sources.num; i++) {
		row_add(scenes.sources.array[i], "");
		if (t->kind != FROM_MAIN)
			continue;
		obs_scene_enum_items(obs_scene_from_source(scenes.sources.array[i]), gather_item, g);
		for (int k = g->n - 1; k >= 0; k--) /* lop tren cung len dau, giong danh sach cua OBS */
			row_add(g->src[k], "        ");
		gather_free(g);
	}
	obs_frontend_source_list_free(&scenes);
	if (t->kind == RECENT || (t->kind == MAKE && t->video)) {
		g->id = t->kind == MAKE ? t->id : NULL;
		obs_enum_sources(gather_source, g);
		const int limit = t->kind == RECENT ? 16 : MAX_PICK;
		for (int i = 0; i < g->n && i < limit; i++)
			row_add(g->src[t->kind == RECENT ? g->n - 1 - i : i], "");
		gather_free(g);
	}
	free(g);

	const bool can_make = t->kind == MAKE && t->video;
	char name[256];
	free_name(name, sizeof(name), t->name);
	qt_text(qt.line_setText, pick.name, can_make ? name : "");
	qt.setVisible(pick.name, can_make);
	qt.setVisible(pick.create, can_make);
	qt_text(qt.label_setText, pick.title, t->name);
	const char *note = "";
	if (t->kind == FROM_MAIN)
		note = "Chọn cả màn chính, một scene hoặc từng nguồn. Giữ Ctrl hoặc Shift để chọn nhiều.";
	else if (t->kind == SCENE)
		note = "Chọn scene để đưa sang màn dọc. Tạo scene mới ở khung Scenes của màn chính.";
	else if (t->kind == RECENT)
		note = "Các nguồn tạo gần đây nhất.";
	else if (!t->video)
		note = "Loại này chỉ có tiếng. File ghi màn dọc lấy tiếng của màn chính, nên hãy thêm nguồn này ở màn chính.";
	else if (t->old)
		note = "OBS không còn hỗ trợ loại nguồn này và có thể bỏ trong bản sau.";
	else if (pick.n_rows == 0)
		note = "Chưa có nguồn nào thuộc loại này. Đặt tên rồi bấm Tạo mới.";
	else
		note = "Đặt tên rồi bấm Tạo mới, hoặc chọn nguồn đã có bên dưới.";
	qt_text(qt.label_setText, pick.note, note);
	on_pick_rows(NULL);
}

static void on_pick_create(void **args)
{
	UNUSED_PARAMETER(args);
	const struct type *t = current_type();
	if (!t || t->kind != MAKE || !t->video || !scene)
		return;
	QStr s;
	qt.line_text(pick.name, &s);
	char name[512] = "";
	WideCharToMultiByte(CP_UTF8, 0, qt.utf16(&s), -1, name, sizeof(name), NULL, NULL);
	qt.QString_free(&s);
	char *from = name, *to = name + strlen(name);
	while (*from == ' ')
		from++;
	while (to > from && to[-1] == ' ')
		*--to = 0;
	if (!*from) {
		qt_text(qt.label_setText, pick.note, "Hãy đặt tên cho nguồn.");
		return;
	}
	obs_source_t *src = obs_get_source_by_name(from);
	if (src) {
		obs_source_release(src);
		qt_text(qt.label_setText, pick.note, "Tên này đã có. Đặt tên khác, hoặc chọn nguồn đã có bên dưới.");
		return;
	}
	src = obs_source_create(obs_get_latest_input_type_id(t->id), from, NULL, NULL);
	if (!src) {
		qt_text(qt.label_setText, pick.note, "OBS không tạo được nguồn này.");
		return;
	}
	add_source(src, qt.isChecked(pick.visible));
	snprintf(pick.open, sizeof(pick.open), "%s", obs_source_get_uuid(src));
	obs_source_release(src);
	qt.dialog_done(pick.dlg, 1);
}

static void on_pick_add(void **args)
{
	UNUSED_PARAMETER(args);
	const bool visible = qt.isChecked(pick.visible);
	int n = 0;
	for (int i = 0; i < pick.n_rows; i++) {
		if (!qt.item_isSelected(qt.list_item(pick.have, i)))
			continue;
		if (pick.row[i].main)
			add_main_picture(visible);
		else if (!obs_source_removed(pick.row[i].src))
			add_source(pick.row[i].src, visible);
		n++;
	}
	if (n)
		qt.dialog_done(pick.dlg, 1);
}

static void on_pick_cancel(void **args)
{
	UNUSED_PARAMETER(args);
	qt.dialog_done(pick.dlg, 0);
}

static int by_name(const void *a, const void *b)
{
	const struct type *x = a, *y = b;
	wchar_t p[200], q[200];
	if (x->old != y->old)
		return x->old ? 1 : -1;
	MultiByteToWideChar(CP_UTF8, 0, x->name, -1, p, 200);
	MultiByteToWideChar(CP_UTF8, 0, y->name, -1, q, 200);
	return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, p, -1, q, -1, NULL, NULL, 0) - CSTR_EQUAL;
}

static struct type *type_add(enum kind kind, const char *id, const char *name)
{
	struct type *t = &pick.type[pick.n_types++];
	t->kind = kind;
	t->video = true;
	snprintf(t->id, sizeof(t->id), "%s", id);
	snprintf(t->name, sizeof(t->name), "%s", name);
	return t;
}

static void find_types(void)
{
	const char *id, *plain;
	type_add(FROM_MAIN, "", "Từ màn chính");
	type_add(RECENT, "", "Tạo gần đây");
	const int start = pick.n_types;
	type_add(SCENE, "scene", "Scene");
	for (size_t i = 0; obs_enum_input_types2(i, &id, &plain) && pick.n_types < MAX_TYPES - 1; i++) {
		const uint32_t caps = obs_get_source_output_flags(id);
		const char *name = obs_source_get_display_name(id);
		if ((caps & OBS_SOURCE_CAP_DISABLED) || !name)
			continue;
		struct type *t = type_add(MAKE, plain, name);
		t->old = (caps & OBS_SOURCE_DEPRECATED) != 0;
		t->video = (caps & OBS_SOURCE_VIDEO) != 0;
	}
	qsort(&pick.type[start], (size_t)(pick.n_types - start), sizeof(pick.type[0]), by_name);
	for (int i = start; i < pick.n_types; i++) {
		if (!pick.type[i].old)
			continue;
		memmove(&pick.type[i + 1], &pick.type[i], sizeof(pick.type[0]) * (size_t)(pick.n_types - i));
		memset(&pick.type[i], 0, sizeof(pick.type[0]));
		pick.type[i].kind = HEADING;
		snprintf(pick.type[i].name, sizeof(pick.type[0].name), "Không còn được hỗ trợ");
		pick.n_types++;
		break;
	}
	for (int i = 0; i < pick.n_types; i++) {
		const struct type *t = &pick.type[i];
		QObj *it = list_add(pick.types, i, t->name);
		if (t->kind == HEADING)
			qt.item_setFlags(it, 0);
		else if (t->kind == MAKE)
			set_icon(it, obs_source_get_icon_type(obs_get_latest_input_type_id(t->id)), false);
		else
			set_icon(it, t->kind == FROM_MAIN ? OBS_ICON_TYPE_DESKTOP_CAPTURE : OBS_ICON_TYPE_UNKNOWN,
				 t->kind == SCENE);
	}
}

static QObj *qt_label(const char *text, QObj *parent)
{
	QObj *l = qt_new();
	QStr s = qstr(text);
	qt.QLabel_new(l, &s, parent, 0);
	qt.QString_free(&s);
	qt.label_setWordWrap(l, true);
	return l;
}

static void add_dialog(void)
{
	if (!scene || pick.dlg)
		return;
	memset(&pick, 0, sizeof(pick));
	QObj *dlg = pick.dlg = qt_new();
	const QPt size = {820, 640};
	qt.QDialog_new(dlg, obs_frontend_get_main_window(), 0);
	qt_text(qt.setWindowTitle, dlg, "Thêm nguồn vào màn dọc");
	qt.resize(dlg, &size);

	QObj *all = qt_new(), *two = qt_new(), *left = qt_new(), *right = qt_new(), *make = qt_new(), *end = qt_new();
	qt.QVBoxLayout_new(all, dlg);
	qt.QHBoxLayout_new(two);
	qt.addLayout(all, two, 1);
	/* cot dung khong co cha: dung bien the QVBoxLayout(QWidget *) voi NULL */
	qt.QVBoxLayout_new(left, NULL);
	qt.QVBoxLayout_new(right, NULL);
	qt.addLayout(two, left, 0);
	qt.addLayout(two, right, 1);

	qt.addWidget(left, qt_label("Loại nguồn", dlg), 0, 0);
	pick.types = qt_new();
	qt.QListWidget_new(pick.types, dlg);
	qt.setFixedWidth(pick.types, 270);
	qt.addWidget(left, pick.types, 1, 0);

	pick.title = qt_label("", dlg);
	qt_text(qt.setStyleSheet, pick.title, "font-weight: bold;");
	qt.addWidget(right, pick.title, 0, 0);
	pick.note = qt_label("", dlg);
	qt.addWidget(right, pick.note, 0, 0);
	pick.name = qt_new();
	qt.QLineEdit_new(pick.name, dlg);
	pick.create = qt_button("Tạo mới", "Tạo nguồn mới, thêm vào màn dọc rồi mở phần thiết lập của nguồn", dlg);
	qt.QHBoxLayout_new(make);
	qt.addWidget(make, pick.name, 1, 0);
	qt.addWidget(make, pick.create, 0, 0);
	qt.addLayout(right, make, 0);
	pick.have = qt_new();
	qt.QListWidget_new(pick.have, dlg);
	qt.setSelectionMode(pick.have, 3); /* ExtendedSelection */
	qt.addWidget(right, pick.have, 3, 0);
	pick.view = qt_new();
	qt.QWidget_new(pick.view, dlg, 0);
	qt.setAttribute(pick.view, 101, true); /* WA_DontCreateNativeAncestors */
	qt.setAttribute(pick.view, 100, true); /* WA_NativeWindow */
	qt.setMinimumSize(pick.view, 320, 200);
	qt.addWidget(right, pick.view, 2, 0);

	pick.visible = qt_new();
	QStr s = qstr("Hiện nguồn ngay sau khi thêm");
	qt.QCheckBox_new(pick.visible, &s, dlg);
	qt.QString_free(&s);
	qt.setChecked(pick.visible, true);
	pick.add = qt_button("Thêm nguồn đã chọn", "Dùng lại nguồn đã có. Sửa thuộc tính của nó thì màn chính cũng đổi theo",
			     dlg);
	QObj *cancel = qt_button("Hủy", "", dlg);
	qt.QHBoxLayout_new(end);
	qt.addWidget(end, pick.visible, 1, 0);
	qt.addWidget(end, pick.add, 0, 0);
	qt.addWidget(end, cancel, 0, 0);
	qt.addLayout(all, end, 0);
	qt.setDefault(pick.create, true);

	find_types();
	qt_connect(pick.types, qt.sig_rowChanged, qt.meta_QListWidget, on_pick_type);
	qt_connect(pick.types, qt.sig_doubleClicked, qt.meta_QListWidget, on_pick_create);
	qt_connect(pick.have, qt.sig_selectionChanged, qt.meta_QListWidget, on_pick_rows);
	qt_connect(pick.have, qt.sig_doubleClicked, qt.meta_QListWidget, on_pick_add);
	qt_connect(pick.create, qt.sig_clicked, qt.meta_QAbstractButton, on_pick_create);
	qt_connect(pick.add, qt.sig_clicked, qt.meta_QAbstractButton, on_pick_add);
	qt_connect(cancel, qt.sig_clicked, qt.meta_QAbstractButton, on_pick_cancel);
	qt.list_setRow(pick.types, 0);

	qt.dialog_exec(dlg);

	rows_clear();
	if (pick.child)
		DestroyWindow(pick.child);
	pick.dlg = NULL;
	qt.deleteLater(dlg);
	obs_source_t *made = *pick.open ? obs_get_source_by_uuid(pick.open) : NULL;
	if (made)
		obs_frontend_open_source_properties(made);
	obs_source_release(made);
}

/* ---------------------------------------------------------------- hop thoai an theo scene */

static struct {
	QObj *dlg, *list;
	bool saved;
} hide;

static void on_hide_save(void **args)
{
	UNUSED_PARAMETER(args);
	hide.saved = true;
	qt.dialog_done(hide.dlg, 1);
}

static void on_hide_cancel(void **args)
{
	UNUSED_PARAMETER(args);
	qt.dialog_done(hide.dlg, 0);
}

static bool in_hide_list(obs_data_array_t *list, const char *uuid)
{
	bool found = false;
	for (size_t i = 0; i < obs_data_array_count(list) && !found; i++) {
		obs_data_t *one = obs_data_array_item(list, i);
		found = strcmp(obs_data_get_string(one, "uuid"), uuid) == 0;
		obs_data_release(one);
	}
	return found;
}

static bool row_checked(int row)
{
	QVar v;
	qt.item_data(qt.list_item(hide.list, row), &v, 10); /* Qt::CheckStateRole */
	const bool on = qt.QVariant_toInt(&v, NULL) != 0;
	qt.QVariant_free(&v);
	return on;
}

static void hide_dialog(int64_t id)
{
	obs_sceneitem_t *item = item_by_id(id);
	if (!item || hide.dlg)
		return;
	char text[700];
	const QPt size = {420, 480};
	hide.saved = false;
	QObj *dlg = hide.dlg = qt_new(), *all = qt_new(), *end = qt_new();
	qt.QDialog_new(dlg, obs_frontend_get_main_window(), 0);
	qt_text(qt.setWindowTitle, dlg, "Ẩn theo scene của màn chính");
	qt.resize(dlg, &size);
	qt.QVBoxLayout_new(all, dlg);
	if (is_main_picture(item))
		snprintf(text, sizeof(text),
			 "Đánh dấu các scene cần ẩn. Khi màn chính phát scene đó, màn dọc giữ nguyên scene gần nhất "
			 "trước đó. Chuyển sang scene khác thì màn dọc đi theo màn chính trở lại.");
	else
		snprintf(text, sizeof(text),
			 "Đánh dấu các scene cần ẩn. Khi màn chính phát scene đó, \"%s\" tự ẩn ở màn dọc. "
			 "Chuyển sang scene khác thì tự hiện lại.",
			 obs_source_get_name(obs_sceneitem_get_source(item)));
	qt.addWidget(all, qt_label(text, dlg), 0, 0);
	hide.list = qt_new();
	qt.QListWidget_new(hide.list, dlg);
	qt.addWidget(all, hide.list, 1, 0);

	struct obs_frontend_source_list scenes = {0};
	obs_frontend_get_scenes(&scenes);
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_array_t *old = obs_data_get_array(d, HIDE_LIST);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		obs_source_t *src = scenes.sources.array[i];
		QObj *it = list_add(hide.list, (int)i, obs_source_get_name(src));
		QVar v;
		qt.item_setFlags(it, 1 | 16 | 32);
		qt.QVariant_new(&v, in_hide_list(old, obs_source_get_uuid(src)) ? 2 : 0);
		qt.item_setData(it, 10, &v);
		qt.QVariant_free(&v);
	}
	obs_data_array_release(old);
	obs_data_release(d);

	QObj *save = qt_button("Lưu", "", dlg), *cancel = qt_button("Hủy", "", dlg), *rest = qt_new();
	qt.QWidget_new(rest, dlg, 0);
	qt.QHBoxLayout_new(end);
	qt.addWidget(end, rest, 1, 0);
	qt.addWidget(end, save, 0, 0);
	qt.addWidget(end, cancel, 0, 0);
	qt.addLayout(all, end, 0);
	qt.setDefault(save, true);
	qt_connect(save, qt.sig_clicked, qt.meta_QAbstractButton, on_hide_save);
	qt_connect(cancel, qt.sig_clicked, qt.meta_QAbstractButton, on_hide_cancel);
	qt.dialog_exec(dlg);

	item = item_by_id(id); /* co the da mat trong luc hop thoai mo */
	if (hide.saved && item) {
		obs_data_array_t *list = obs_data_array_create();
		for (size_t i = 0; i < scenes.sources.num; i++) {
			if (!row_checked((int)i))
				continue;
			obs_data_t *one = obs_data_create();
			obs_data_set_string(one, "uuid", obs_source_get_uuid(scenes.sources.array[i]));
			obs_data_array_push_back(list, one);
			obs_data_release(one);
		}
		d = obs_sceneitem_get_private_settings(item);
		obs_data_set_array(d, HIDE_LIST, list);
		obs_data_release(d);
		obs_data_array_release(list);
		watch_scenes(true);
		changed();
	}
	obs_frontend_source_list_free(&scenes);
	hide.dlg = NULL;
	qt.deleteLater(dlg);
}

/* bo scene sap doi hoac OBS sap dong: tha het nguon dang giu */
static void close_dialog(void)
{
	if (hide.dlg)
		qt.dialog_done(hide.dlg, 0);
	if (!pick.dlg)
		return;
	rows_clear();
	qt.dialog_done(pick.dlg, 0);
}

/* ---------------------------------------------------------------- khung dieu khien */

static void on_add(void **args)
{
	UNUSED_PARAMETER(args);
	add_dialog();
}

static void on_up(void **args)
{
	UNUSED_PARAMETER(args);
	move_order(OBS_ORDER_MOVE_UP);
}

static void on_down(void **args)
{
	UNUSED_PARAMETER(args);
	move_order(OBS_ORDER_MOVE_DOWN);
}

static void on_delete(void **args)
{
	UNUSED_PARAMETER(args);
	remove_item(selected);
}

static void on_record(void **args)
{
	UNUSED_PARAMETER(args);
	toggle_record();
}

static void on_vcam(void **args)
{
	UNUSED_PARAMETER(args);
	toggle_vcam();
}

static void on_setup(void **args)
{
	UNUSED_PARAMETER(args);
	obs_frontend_open_source_properties(settings_source);
}

/* chi goi Qt khi noi dung thay doi, de khong ve lai 30 lan moi giay */
static void put_text(void (*fn)(QObj *, const QStr *), QObj *obj, char *last, size_t size, const char *text)
{
	if (strcmp(last, text) == 0)
		return;
	snprintf(last, size, "%s", text);
	qt_text(fn, obj, text);
}

static void refresh_controls(void)
{
	static char t_rec[64], s_rec[128], t_cam[64], s_cam[128], t_status[1500];
	static int had = -1;
	const bool on = rec.out != NULL, cam = vcam_on();
	const char *red = "QPushButton { background-color: #b3261e; color: white; }";
	const char *green = "QPushButton { background-color: #1e7a3c; color: white; }";
	put_text(qt.button_setText, ui.rec, t_rec, sizeof(t_rec),
		 !on ? "Ghi hình" : rec.stopping ? "Đang lưu..." : "Dừng ghi");
	put_text(qt.setStyleSheet, ui.rec, s_rec, sizeof(s_rec), on ? red : "");
	put_text(qt.button_setText, ui.cam, t_cam, sizeof(t_cam), cam ? "Tắt camera ảo" : "Camera ảo");
	put_text(qt.setStyleSheet, ui.cam, s_cam, sizeof(s_cam), cam ? green : "");
	const int has = item_by_id(selected) != NULL;
	if (has != had) {
		qt.setEnabled(ui.up, has);
		qt.setEnabled(ui.down, has);
		qt.setEnabled(ui.del, has);
		qt.setEnabled(ui.more, has);
		had = has;
	}

	char text[1500];
	if (on && !*notice) {
		const ULONGLONG s = (GetTickCount64() - rec.started) / 1000;
		snprintf(text, sizeof(text), "Đang ghi %02llu:%02llu:%02llu, %llu MB%s", s / 3600, s / 60 % 60, s % 60,
			 (ULONGLONG)obs_output_get_total_bytes(rec.out) / MB, cam ? ". Camera ảo đang bật" : "");
	} else if (*notice) {
		snprintf(text, sizeof(text), "%s", notice);
	} else if (cam) {
		snprintf(text, sizeof(text), "Camera ảo đang bật: chọn \"OBS Virtual Camera\" trong phần mềm kia");
	} else {
		snprintf(text, sizeof(text), "%s",
			 rows.n ? "Kéo góc để phóng to, kéo cạnh để cắt, chuột phải để xem thêm"
				: "Bấm dấu + để thêm nguồn");
	}
	put_text(qt.label_setText, ui.status, t_status, sizeof(t_status), text);
}

#ifdef MD_TEST
static BOOL CALLBACK push_away(HWND hwnd, LPARAM unused)
{
	UNUSED_PARAMETER(unused);
	RECT r;
	if (IsWindowVisible(hwnd) && GetWindowRect(hwnd, &r) && r.right > r.left && r.left > -2000)
		SetWindowPos(hwnd, NULL, -3500, 50, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	return TRUE;
}
#endif

static void CALLBACK on_tick(HWND hwnd, UINT msg, UINT_PTR id, DWORD now)
{
	UNUSED_PARAMETER(hwnd);
	UNUSED_PARAMETER(msg);
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(now);
	static ULONGLONG slow_at;
	const ULONGLONG t = GetTickCount64();
	if (!ready)
		return;
#ifdef MD_TEST
	EnumThreadWindows(GetCurrentThreadId(), push_away, 0);
#endif
	watch_scenes(false);
	keep_view();
	if (pick.dlg)
		keep_look();
	if (drag.mode == IDLE)
		publish_overlay(-1, -1);
	if (t < slow_at)
		return;
	slow_at = t + 100;
	apply_video();
	watch_monitor();
	if (drag.mode == IDLE)
		settle_fresh();
	finish_record(false);
	if (recording() && t - rec.checked > 5000) {
		rec.checked = t;
		char folder[1200];
		snprintf(folder, sizeof(folder), "%s", rec.path);
		char *slash = strrchr(folder, '/');
		if (slash)
			slash[1] = 0;
		if (free_bytes(folder) < 200 * MB) {
			warn("o dia sap day, dung ghi");
			stop_record();
		}
	}
	refresh_list();
	refresh_controls();
	if (save_at && t >= save_at && drag.mode == IDLE) {
		save_at = 0;
		obs_frontend_save();
	}
}

static bool build_dock(void)
{
	const char *missing = qt_load();
	if (missing) {
		warn("ban OBS nay thieu ham giao dien %s, khong tao duoc khung", missing);
		return false;
	}
	const WNDCLASSEXW wc = {.cbSize = sizeof(wc),
				.style = CS_DBLCLKS,
				.lpfnWndProc = view_proc,
				.hInstance = GetModuleHandleW(L"man-doc-916.dll"),
				.lpszClassName = L"ManDocView"};
	RegisterClassExW(&wc);
	WNDCLASSEXW look = wc;
	look.lpfnWndProc = look_proc;
	look.lpszClassName = L"ManDocLook";
	RegisterClassExW(&look);

	ui.box = qt_new();
	qt.QWidget_new(ui.box, NULL, 0);
	qt.setMinimumSize(ui.box, 240, 420);
	QObj *col = qt_new(), *edit = qt_new(), *run = qt_new();
	qt.QVBoxLayout_new(col, ui.box);
	qt.setMargins(col, 4, 4, 4, 4);
	qt.setSpacing(col, 4);

	ui.view = qt_new();
	qt.QWidget_new(ui.view, ui.box, 0);
	qt.setAttribute(ui.view, 101, true); /* WA_DontCreateNativeAncestors */
	qt.setAttribute(ui.view, 100, true); /* WA_NativeWindow */
	qt.setMinimumSize(ui.view, 160, 200);
	qt.addWidget(col, ui.view, 1, 0);

	ui.add = qt_icon_button("btn-tool icon-plus", "Thêm nguồn", "Thêm nguồn: tạo nguồn mới, hoặc lấy nguồn và scene từ màn chính sang màn dọc", ui.box);
	ui.up = qt_icon_button("btn-tool icon-up", "Lên", "Đưa nguồn đang chọn lên một lớp", ui.box);
	ui.down = qt_icon_button("btn-tool icon-down", "Xuống", "Đưa nguồn đang chọn xuống một lớp", ui.box);
	ui.del = qt_icon_button("btn-tool icon-trash", "Xóa", "Xóa khỏi màn dọc. Nguồn ở màn chính vẫn còn", ui.box);
	ui.more = qt_icon_button("btn-tool icon-dots-vert", "Thêm lệnh",
				 "Các lệnh cho nguồn đang chọn: ẩn theo scene, thuộc tính, bộ lọc, lấp đầy...", ui.box);
	qt.QHBoxLayout_new(edit);
	qt.setSpacing(edit, 4);
	QObj *rest = qt_new();
	qt.QWidget_new(rest, ui.box, 0);
	qt.addWidget(edit, ui.add, 0, 0);
	qt.addWidget(edit, ui.del, 0, 0);
	qt.addWidget(edit, ui.up, 0, 0);
	qt.addWidget(edit, ui.down, 0, 0);
	qt.addWidget(edit, ui.more, 0, 0);
	qt.addWidget(edit, rest, 1, 0); /* don cac nut ve ben trai nhu khung Sources */
	qt.addLayout(col, edit, 0);

	ui.list = qt_new();
	qt.QListWidget_new(ui.list, ui.box);
	qt.setMaximumHeight(ui.list, 130);
	qt.setContextMenuPolicy(ui.list, 3); /* Qt::CustomContextMenu */
	qt.addWidget(col, ui.list, 0, 0);

	ui.rec = qt_button("Ghi hình", "Ghi màn dọc ra file riêng, không đụng tới nút ghi của màn chính", ui.box);
	ui.cam = qt_button("Camera ảo", "Đưa màn dọc ra OBS Virtual Camera", ui.box);
	ui.setup = qt_icon_button("btn-tool icon-gear", "Thiết lập", "Thiết lập: độ phân giải, chất lượng, nơi lưu video", ui.box);
	qt.QHBoxLayout_new(run);
	qt.setSpacing(run, 4);
	qt.addWidget(run, ui.rec, 1, 0);
	qt.addWidget(run, ui.cam, 1, 0);
	qt.addWidget(run, ui.setup, 0, 0);
	qt.addLayout(col, run, 0);

	ui.status = qt_new();
	QStr s = qstr("");
	qt.QLabel_new(ui.status, &s, ui.box, 0);
	qt.QString_free(&s);
	qt.label_setWordWrap(ui.status, true);
	qt.addWidget(col, ui.status, 0, 0);

	qt_connect(ui.add, qt.sig_clicked, qt.meta_QAbstractButton, on_add);
	qt_connect(ui.more, qt.sig_clicked, qt.meta_QAbstractButton, on_list_menu);
	qt_connect(ui.up, qt.sig_clicked, qt.meta_QAbstractButton, on_up);
	qt_connect(ui.down, qt.sig_clicked, qt.meta_QAbstractButton, on_down);
	qt_connect(ui.del, qt.sig_clicked, qt.meta_QAbstractButton, on_delete);
	qt_connect(ui.rec, qt.sig_clicked, qt.meta_QAbstractButton, on_record);
	qt_connect(ui.cam, qt.sig_clicked, qt.meta_QAbstractButton, on_vcam);
	qt_connect(ui.setup, qt.sig_clicked, qt.meta_QAbstractButton, on_setup);
	qt_connect(ui.list, qt.sig_rowChanged, qt.meta_QListWidget, on_row_changed);
	qt_connect(ui.list, qt.sig_itemChanged, qt.meta_QListWidget, on_item_changed);
	qt_connect(ui.list, qt.sig_doubleClicked, qt.meta_QListWidget, on_list_double);
	qt_connect(ui.list, qt.sig_contextMenu, qt.meta_QWidget, on_list_menu);
	return obs_frontend_add_dock_by_id(DOCK_ID, TITLE, ui.box);
}

static void show_dock(void)
{
	if (qt_ok && ready)
		qt.setVisible(qt_parent(ui.box), true);
}

/* ---------------------------------------------------------------- thiet lap */

static const char *settings_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return TITLE;
}

static void read_settings(obs_data_t *s)
{
	cfg.width = (int)obs_data_get_int(s, "width");
	snprintf(cfg.encoder, sizeof(cfg.encoder), "%s", obs_data_get_string(s, "encoder"));
	snprintf(cfg.quality, sizeof(cfg.quality), "%s", obs_data_get_string(s, "quality"));
	snprintf(cfg.format, sizeof(cfg.format), "%s", obs_data_get_string(s, "format"));
	snprintf(cfg.folder, sizeof(cfg.folder), "%s", obs_data_get_string(s, "folder"));
}

static void *settings_create(obs_data_t *s, obs_source_t *source)
{
	read_settings(s);
	return source;
}

static void settings_update(void *data, obs_data_t *s)
{
	UNUSED_PARAMETER(data);
	read_settings(s);
	changed();
}

static void settings_defaults(obs_data_t *s)
{
	obs_data_set_default_int(s, "width", 1080);
	obs_data_set_default_string(s, "encoder", "");
	obs_data_set_default_string(s, "quality", "good");
	obs_data_set_default_string(s, "format", "mp4");
	obs_data_set_default_string(s, "folder", "");
}

static bool open_folder(obs_properties_t *props, obs_property_t *p, void *data)
{
	UNUSED_PARAMETER(props);
	UNUSED_PARAMETER(p);
	UNUSED_PARAMETER(data);
	char folder[1024];
	wchar_t *w = NULL;
	if (record_folder(folder, sizeof(folder)))
		os_utf8_to_wcs_ptr(folder, 0, &w);
	if (w)
		ShellExecuteW(NULL, L"explore", w, NULL, NULL, SW_SHOWNORMAL);
	bfree(w);
	return false;
}

static obs_properties_t *settings_properties(void *data)
{
	UNUSED_PARAMETER(data);
	obs_properties_t *props = obs_properties_create();
	obs_property_t *p = obs_properties_add_list(props, "width", "Độ phân giải", OBS_COMBO_TYPE_LIST,
						    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(p, "1080 x 1920", 1080);
	obs_property_list_add_int(p, "720 x 1280 (nhẹ máy hơn)", 720);
	obs_property_set_long_description(p, "Áp dụng cho cả ghi hình và camera ảo. Đang ghi thì đợi dừng mới đổi.");
	p = obs_properties_add_list(props, "quality", "Chất lượng video", OBS_COMBO_TYPE_LIST,
				    OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, "Cao (file lớn)", "high");
	obs_property_list_add_string(p, "Vừa", "good");
	obs_property_list_add_string(p, "Gọn (file nhỏ)", "small");
	p = obs_properties_add_list(props, "encoder", "Bộ mã hóa", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, "Tự chọn", "");
	for (size_t i = 0; i < N_ENC; i++)
		if (has_encoder(encoders[i][0]))
			obs_property_list_add_string(p, encoders[i][1], encoders[i][0]);
	p = obs_properties_add_list(props, "format", "Loại file", OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(p, "MP4", "mp4");
	obs_property_list_add_string(p, "MKV", "mkv");
	obs_properties_add_path(props, "folder", "Nơi lưu video", OBS_PATH_DIRECTORY, NULL, NULL);
	obs_properties_add_text(props, "note",
				"Để trống nơi lưu thì dùng chung thư mục ghi hình của OBS.\n"
				"Tiếng trong video là tiếng đang phát của màn chính (track 1).",
				OBS_TEXT_INFO);
	obs_properties_add_button2(props, "open", "Mở thư mục video", open_folder, NULL);
	return props;
}

static char *config_file(void)
{
	char *dir = obs_module_config_path("");
	if (dir)
		os_mkdirs(dir);
	bfree(dir);
	return obs_module_config_path("man-doc.json");
}

static bool first_run;

static void task_key(void *which)
{
	if (!ready)
		return;
	if (which)
		toggle_vcam();
	else
		toggle_record();
}

static void on_key(void *which, obs_hotkey_id id, obs_hotkey_t *key, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(key);
	if (pressed)
		obs_queue_task(OBS_TASK_UI, task_key, which, false);
}

static void load_config(void)
{
	char *path = config_file();
	obs_data_t *all = path ? obs_data_create_from_json_file_safe(path, "bak") : NULL;
	obs_data_t *stored = all ? obs_data_get_obj(all, "settings") : NULL;
	first_run = !all;
	settings_source = obs_source_create_private(SETTINGS_ID, TITLE, stored);
	key_rec = obs_hotkey_register_frontend("man_doc.ghi", "Màn dọc: Bật / dừng ghi hình", on_key, NULL);
	key_cam = obs_hotkey_register_frontend("man_doc.camera", "Màn dọc: Bật / tắt camera ảo", on_key, (void *)1);
	obs_data_array_t *a = all ? obs_data_get_array(all, "key_record") : NULL;
	obs_data_array_t *b = all ? obs_data_get_array(all, "key_camera") : NULL;
	obs_hotkey_load(key_rec, a);
	obs_hotkey_load(key_cam, b);
	obs_data_array_release(a);
	obs_data_array_release(b);
	obs_data_release(stored);
	obs_data_release(all);
	bfree(path);
}

/* OBS goi moi lan luu hoac nap bo scene, ke ca sau khi doi phim tat trong Settings. Danh sach nguon
 * dang bi tat Monitor nam trong bo scene, con thiet lap va phim tat dung chung cho moi bo scene */
static void on_save(obs_data_t *save, bool saving, void *unused)
{
	UNUSED_PARAMETER(unused);
	if (!saving) {
		obs_data_t *mine = obs_data_get_obj(save, DOCK_ID);
		obs_data_array_t *list = mine ? obs_data_get_array(mine, "monitor") : NULL;
		quiet_count = 0;
		for (size_t i = 0; i < obs_data_array_count(list) && quiet_count < MAX_QUIET; i++) {
			obs_data_t *one = obs_data_array_item(list, i);
			snprintf(quiet[quiet_count].uuid, sizeof(quiet[0].uuid), "%s", obs_data_get_string(one, "uuid"));
			obs_data_set_default_int(one, "kind", MONITOR_DEFAULT);
			quiet[quiet_count].kind = (int)obs_data_get_int(one, "kind");
			quiet[quiet_count++].allowed = false;
			obs_data_release(one);
		}
		obs_data_array_release(list);
		obs_data_release(mine);
		return;
	}
	obs_data_t *mine = obs_data_create();
	obs_data_array_t *list = obs_data_array_create();
	for (int i = 0; i < quiet_count; i++) {
		if (quiet[i].allowed)
			continue;
		obs_data_t *one = obs_data_create();
		obs_data_set_string(one, "uuid", quiet[i].uuid);
		obs_data_set_int(one, "kind", quiet[i].kind);
		obs_data_array_push_back(list, one);
		obs_data_release(one);
	}
	obs_data_set_array(mine, "monitor", list);
	obs_data_set_obj(save, DOCK_ID, mine);
	obs_data_array_release(list);
	obs_data_release(mine);
	if (!settings_source)
		return;
	obs_data_t *all = obs_data_create(), *s = obs_source_get_settings(settings_source);
	obs_data_array_t *a = obs_hotkey_save(key_rec), *b = obs_hotkey_save(key_cam);
	obs_data_set_obj(all, "settings", s);
	obs_data_set_array(all, "key_record", a);
	obs_data_set_array(all, "key_camera", b);
	char *path = config_file();
	if (path)
		obs_data_save_json_safe(all, path, "tmp", "bak");
	bfree(path);
	obs_data_array_release(a);
	obs_data_array_release(b);
	obs_data_release(s);
	obs_data_release(all);
}

/* ---------------------------------------------------------------- vong doi plugin */

static void on_menu(void *unused)
{
	UNUSED_PARAMETER(unused);
	show_dock();
}

static void on_exit_cleanup(void)
{
	if (timer)
		KillTimer(NULL, timer);
	timer = 0;
	close_dialog();
	if (ready)
		detach();
	ready = false;
	if (child)
		DestroyWindow(child);
	obs_source_release(settings_source);
	settings_source = NULL;
}

static void on_event(enum obs_frontend_event event, void *unused)
{
	UNUSED_PARAMETER(unused);
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		attach();
		ready = canvas != NULL;
		if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING && first_run && ready) {
			const QPt size = {420, 860};
			qt.resize(qt_parent(ui.box), &size);
			show_dock();
			changed(); /* ghi thiet lap de lan sau khong tu mo nua */
		}
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		if (ready) {
			watch_scenes(false);
			watch_monitor();
		}
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		close_dialog();
		if (ready)
			detach();
		ready = false;
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		on_exit_cleanup();
		break;
	default:
		break;
	}
}

#ifdef MD_TEST
/* chi co trong ban thu nghiem: dieu khien tu script */
static void task_test(void *param)
{
	char cmd[300];
	snprintf(cmd, sizeof(cmd), "%s", (char *)param);
	bfree(param);
	obs_sceneitem_t *item = item_by_id(selected);
	if (strncmp(cmd, "add ", 4) == 0) {
		obs_source_t *src = obs_get_source_by_name(cmd + 4);
		add_source(src, true);
		obs_source_release(src);
	} else if (strcmp(cmd, "main") == 0)
		add_main_picture(true);
	else if (item && strncmp(cmd, "set ", 4) == 0) {
		obs_data_t *d = obs_data_create_from_json(cmd + 4);
		obs_source_update(obs_sceneitem_get_source(item), d);
		obs_data_release(d);
	} else if (strcmp(cmd, "720") == 0) {
		cfg.width = 720;
		apply_video();
	} else if (strcmp(cmd, "pick") == 0)
		add_dialog();
	else if (strcmp(cmd, "rec") == 0)
		toggle_record();
	else if (strcmp(cmd, "cam") == 0)
		toggle_vcam();
	else if (strncmp(cmd, "float ", 6) == 0) {
		void (*set_floating)(QObj *, bool);
		FARPROC f = GetProcAddress(GetModuleHandleW(L"Qt6Widgets.dll"), "?setFloating@QDockWidget@@QEAAX_N@Z");
		memcpy(&set_floating, &f, sizeof(f));
		set_floating(qt_parent(ui.box), cmd[6] == '1');
	} else if (strcmp(cmd, "show") == 0)
		show_dock();
	else if (strcmp(cmd, "setup") == 0)
		on_setup(NULL);
	else if (item && strcmp(cmd, "hide") == 0)
		hide_dialog(selected);
	else if (item && strcmp(cmd, "cover") == 0)
		fit_item(item, true);
	else if (item && strcmp(cmd, "fit") == 0)
		fit_item(item, false);
	else if (strcmp(cmd, "dump") == 0) {
		for (int i = 0; i < rows.n; i++) {
			struct rect r;
			struct obs_sceneitem_crop c;
			obs_sceneitem_t *it = item_by_id(rows.id[i]);
			if (!it)
				continue;
			item_rect(it, &r, NULL);
			obs_sceneitem_get_crop(it, &c);
			info("DUMP %s%s %.1f,%.1f %.1fx%.1f cat %d,%d,%d,%d %s", rows.id[i] == selected ? "*" : "",
			     rows.name[i], r.x, r.y, r.w, r.h, c.left, c.top, c.right, c.bottom,
			     obs_sceneitem_visible(it) ? "hien" : "an");
		}
	}
}

static LRESULT CALLBACK away(int code, WPARAM wp, LPARAM lp)
{
	if (code == HCBT_ACTIVATE)
		return 1;
	if (code == HCBT_CREATEWND) {
		CREATESTRUCTW *cs = ((CBT_CREATEWNDW *)lp)->lpcs;
		if (!(cs->style & WS_CHILD))
			cs->x = -3000;
	}
	return CallNextHookEx(NULL, code, wp, lp);
}

static void on_test(void *unused, calldata_t *cd)
{
	UNUSED_PARAMETER(unused);
	obs_queue_task(OBS_TASK_UI, task_test, bstrdup(calldata_string(cd, "cmd")), false);
}
#endif

MODULE_EXPORT const char *obs_module_name(void)
{
	return TITLE;
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Thêm một màn hình dọc 9:16, lấy nguồn từ màn chính sang, ghi hình và phát ra camera ảo";
}

bool obs_module_load(void)
{
	if (!compat_load())
		return false;
	static struct obs_source_info picture = {
		.id = MAIN_ID,
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CAP_DISABLED | OBS_SOURCE_SRGB,
		.get_name = main_name,
		.create = main_create,
		.destroy = main_destroy,
		.get_width = main_width,
		.get_height = main_height,
		.video_render = main_render,
		.enum_active_sources = main_children,
		.enum_all_sources = main_children,
	};
	static struct obs_source_info setup = {
		.id = SETTINGS_ID,
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_CAP_DISABLED,
		.get_name = settings_name,
		.create = settings_create,
		.destroy = main_destroy,
		.update = settings_update,
		.get_defaults = settings_defaults,
		.get_properties = settings_properties,
	};
	InitializeCriticalSection(&lock);
	obs_register_source(&picture);
	obs_register_source(&setup);
	load_config();
	qt_ok = build_dock();
	if (qt_ok) {
		obs_frontend_add_tools_menu_item(TITLE, on_menu, NULL);
		obs_frontend_add_save_callback(on_save, NULL);
		obs_frontend_add_event_callback(on_event, NULL);
		timer = SetTimer(NULL, 0, 33, on_tick);
	}
#ifdef MD_TEST
	SetWindowsHookExW(WH_CBT, away, NULL, GetCurrentThreadId());
	proc_handler_add(obs_get_proc_handler(), "void man_doc(in string cmd)", on_test, NULL);
#endif
	info("phiên bản %s", MD_VERSION);
	return true;
}

void obs_module_unload(void)
{
	if (qt_ok) {
		obs_frontend_remove_event_callback(on_event, NULL);
		obs_frontend_remove_save_callback(on_save, NULL);
	}
	on_exit_cleanup();
	DeleteCriticalSection(&lock);
}
