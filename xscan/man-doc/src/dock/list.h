/* Danh sach nguon trong khung */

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
			used += snprintf(r->name[r->n] + used, sizeof(r->name[0]) - (size_t)used, "  (ẩn ở %d scene)", hidden);
		if (turn_of(item))
			snprintf(r->name[r->n] + used, sizeof(r->name[0]) - (size_t)used, "  (xoay %d°)", turn_of(item) * 90);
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
