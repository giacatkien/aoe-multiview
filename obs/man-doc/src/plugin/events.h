/* Vong doi: OBS mo xong, doi bo scene, thoat */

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
