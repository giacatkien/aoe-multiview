/* Trinh don cua nguon */

static void open_properties(int64_t id)
{
	obs_sceneitem_t *item = item_by_id(id);
	if (item)
		obs_frontend_open_source_properties(obs_sceneitem_get_source(item));
}

static void hide_dialog(int64_t id);

static void item_menu(int64_t id)
{
	enum { COVER, FIT, WIDE, CENTER, TURN_RIGHT, TURN_LEFT, TURN_HALF, UNTURN, UP, DOWN, TOP, BOTTOM, SHOW, BY_SCENE,
	       PROPS, FILTERS, TRANSFORM, REMOVE, COUNT };
	obs_sceneitem_t *item = item_by_id(id);
	if (!item)
		return;
	const bool visible = obs_sceneitem_visible(item), turned = turn_of(item) != 0;
	const char *const text[COUNT] = {
		"Lấp đầy màn dọc (cắt hai bên)", "Vừa khít trong màn dọc", "Rộng hết chiều ngang", "Đưa vào giữa",
		"Xoay phải 90°", "Xoay trái 90°", "Xoay 180°", "Bỏ xoay",
		"Lên một lớp", "Xuống một lớp", "Lên trên cùng", "Xuống dưới cùng",
		visible ? "Ẩn" : "Hiện", "Ẩn theo scene của màn chính...", "Thuộc tính nguồn...", "Bộ lọc...", "Sửa vị trí, cắt hình...",
		"Xóa khỏi màn dọc"};
	QObj *menu = qt_new(), *act[COUNT];
	qt.QMenu_new(menu, NULL);
	for (int i = 0; i < COUNT; i++) {
		if (i == TURN_RIGHT || i == UP || i == SHOW || i == PROPS || i == REMOVE)
			qt.menu_addSeparator(menu);
		act[i] = qt_action(menu, text[i], i != UNTURN || turned);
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
	case TURN_RIGHT:
		turn_item(item, 1);
		break;
	case TURN_LEFT:
		turn_item(item, 3);
		break;
	case TURN_HALF:
		turn_item(item, 2);
		break;
	case UNTURN:
		turn_item(item, 4 - turn_of(item));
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
