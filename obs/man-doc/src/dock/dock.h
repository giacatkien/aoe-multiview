/* Khung Man doc: cac nut, dong trang thai, nhip lam viec */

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

static void on_turn(void **args)
{
	UNUSED_PARAMETER(args);
	turn_selected(1);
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
		qt.setEnabled(ui.turn, has);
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
			 rows.n ? "Kéo góc để phóng to, kéo cạnh để cắt, phím R để xoay, chuột phải để xem thêm"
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
	ui.turn = qt_icon_button("btn-tool icon-refresh", "Xoay", "Xoay phải 90° nguồn đang chọn. Bấm hai lần là 180°", ui.box);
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
	qt.addWidget(edit, ui.turn, 0, 0);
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
	qt_connect(ui.turn, qt.sig_clicked, qt.meta_QAbstractButton, on_turn);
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
