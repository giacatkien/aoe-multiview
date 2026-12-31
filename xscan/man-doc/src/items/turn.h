/* Xoay nguon 90, 180, 270 do; chi doi o man doc, man chinh khong bi xoay theo */

/* Vi tri moi tren mot chieu: dang sat mep nao thi van sat mep do, con lai thi giu tam; `old`, `len`: vi tri va do dai cu */
static float keep_side(float old, float len, float now, float whole)
{
	const bool low = about(old, 0, 1), high = about(old + len, whole, 1);
	if (low != high)
		return low ? 0 : whole - now;
	const float at = old + (len - now) / 2;
	return now >= whole ? (whole - now) / 2 : fclamp(at, 0, whole - now);
}

/* Nguon dat bang ti le (chu) hoac dang nghieng, dang lat: chi cong them goc roi dua ve cho cu, khong doi co */
static void turn_free(obs_sceneitem_t *item, int quarters, const struct rect *was)
{
	struct rect now;
	struct vec2 pos;
	obs_sceneitem_set_rot(item, fmodf(obs_sceneitem_get_rot(item) + 90.0f * (float)quarters + 360, 360));
	obs_sceneitem_force_update_transform(item);
	item_rect(item, &now, NULL);
	obs_sceneitem_get_pos(item, &pos);
	pos.x += keep_side(was->x, was->w, now.w, CW) - now.x;
	pos.y += keep_side(was->y, was->h, now.h, CH) - now.y;
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_force_update_transform(item);
}

/* `quarters`: so lan 90 do theo chieu kim dong ho. Dang lap day hay vua khit thi xoay xong van nhu vay;
 * con lai thi giu co, chi thu nho khi dai hon man doc */
static void turn_item(obs_sceneitem_t *item, int quarters)
{
	const struct rect all = {0, 0, CW, CH};
	struct rect r;
	const bool straight = item_rect(item, &r, NULL);
	const enum obs_bounds_type type = obs_sceneitem_get_bounds_type(item);
	if (!(quarters & 3))
		return;
	if (!straight || type == OBS_BOUNDS_NONE) {
		turn_free(item, quarters, &r);
	} else {
		const struct rect fit = fit_rect(item);
		const bool full = type == OBS_BOUNDS_SCALE_OUTER && same_rect(&r, &all), fitted = same_rect(&r, &fit);
		obs_sceneitem_set_rot(item, 90.0f * (float)((turn_of(item) + quarters) & 3));
		if (fitted && !full) {
			r = fit_rect(item);
		} else if (!full && (quarters & 1)) {
			const float k = fminf(1, fminf(CW / r.h, CH / r.w)), w = r.h * k, h = r.w * k;
			r = (struct rect){keep_side(r.x, r.w, w, CW), keep_side(r.y, r.h, h, CH), w, h};
		}
		set_rect(item, &r);
	}
	changed();
}
