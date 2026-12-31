/* Hop thoai Them nguon */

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
