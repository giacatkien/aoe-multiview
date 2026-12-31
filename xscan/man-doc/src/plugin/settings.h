/* Thiet lap, phim tat, luu va nap */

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
