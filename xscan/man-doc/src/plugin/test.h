/* Chi co trong ban thu nghiem: dieu khien tu script */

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
	else if (strncmp(cmd, "turn ", 5) == 0)
		turn_selected(atoi(cmd + 5));
	else if (strncmp(cmd, "pick ", 5) == 0) {
		for (int i = 0; i < rows.n; i++)
			if (strncmp(rows.name[i], cmd + 5, strlen(cmd + 5)) == 0)
				selected = rows.id[i];
	} else if (strcmp(cmd, "dump") == 0) {
		info("DUMP: %d nguon", rows.n); /* OBS giau dong nhat ky giong nhau lap qua 30 lan */
		for (int i = 0; i < rows.n; i++) {
			struct rect r;
			struct obs_sceneitem_crop c;
			obs_sceneitem_t *it = item_by_id(rows.id[i]);
			if (!it)
				continue;
			item_rect(it, &r, NULL);
			obs_sceneitem_get_crop(it, &c);
			info("DUMP %s%s %.1f,%.1f %.1fx%.1f cat %d,%d,%d,%d xoay %d %s", rows.id[i] == selected ? "*" : "",
			     rows.name[i], r.x, r.y, r.w, r.h, c.left, c.top, c.right, c.bottom, turn_of(it),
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
