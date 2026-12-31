/* Viec nguoi dung lam voi nguon: an hien, xoa, doi lop */

/* nguoi dung tu bam an, hien: quen viec plugin da an */
static void set_visible_by_user(obs_sceneitem_t *item, bool on)
{
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_set_bool(d, AUTO_HIDDEN, false);
	obs_data_release(d);
	obs_sceneitem_set_visible(item, on);
	changed();
}

static void remove_item(int64_t id)
{
	obs_sceneitem_t *item = item_by_id(id);
	if (!item)
		return;
	obs_sceneitem_remove(item);
	if (selected == id)
		selected = 0;
	watch_scenes(true);
	changed();
}

static void turn_selected(int quarters)
{
	obs_sceneitem_t *item = item_by_id(selected);
	if (item)
		turn_item(item, quarters);
}

static void move_order(enum obs_order_movement how)
{
	obs_sceneitem_t *item = item_by_id(selected);
	if (!item)
		return;
	obs_sceneitem_set_order(item, how);
	changed();
}
