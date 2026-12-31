/* Cua so khung xem: chuot, phim, dat vao trong o cua Qt */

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
		else if (wp == 'R')
			turn_selected(GetKeyState(VK_SHIFT) < 0 ? 3 : 1);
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
