/* Hop thoai An theo scene */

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
