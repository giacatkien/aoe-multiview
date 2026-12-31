/* Hang so, trang thai dung chung cua ca plugin */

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
	bool straight;      /* thang hang: ve va keo duoc cac nut goc, canh */
	struct vec2 quad[4]; /* bon goc theo toa do man doc; thang hang thi bat dau tu goc tren trai dang thay */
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
	QObj *box, *view, *add, *more, *up, *down, *turn, *del, *list, *rec, *cam, *setup, *status;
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
