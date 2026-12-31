/* Them nguon vao man doc va xep cho cho nguon moi */

struct bottom {
	obs_sceneitem_t *skip;
	float y;
};

static bool find_bottom(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct bottom *b = param;
	struct rect r;
	if (item != b->skip && obs_sceneitem_visible(item) && item_rect(item, &r, NULL) && r.y + r.h > b->y)
		b->y = r.y + r.h;
	return true;
}

/* Nguon vua them: hinh co the chua co, hoac doi kich thuoc khi nguoi dung con dang chinh thuoc tinh.
 * Trong vai phut dau, con chua ai dung toi vi tri thi dat lai cho vua hinh that */
static struct {
	int64_t id;
	float w, h;
	bool text, placed;
	struct vec2 pos, box;
	ULONGLONG until;
} fresh;

/* Nguon moi rong het man, xep ngay duoi cac nguon da co; het cho thi dat giua.
 * Rieng chu giu co chu that, neu keo rong ra thi vai chu cung to bang ca man */
static void place(obs_sceneitem_t *item)
{
	float w, h;
	const bool known = picture_size(item, &w, &h);
	const float aspect = known ? w / h : 16.0f / 9.0f; /* chua co hinh: doan 16:9 */
	struct rect r = {0, 0, CW, CW / aspect};
	if (fresh.text) {
		const float k = known ? fminf(1, fminf(CW / w, CH / h)) : 1;
		r.w = known ? w * k : 0;
		r.h = known ? h * k : 0;
		r.x = (CW - r.w) / 2;
	} else if (r.h > CH) {
		r.h = CH;
		r.w = CH * aspect;
		r.x = (CW - r.w) / 2;
	}
	struct bottom b = {item, 0};
	obs_scene_enum_items(scene, find_bottom, &b);
	r.y = b.y + r.h <= CH + 1 ? b.y : (CH - r.h) / 2;
	if (fresh.text) {
		struct vec2 pos, scale;
		vec2_set(&pos, r.x, r.y);
		vec2_set(&scale, known ? r.w / w : 1, known ? r.h / h : 1);
		obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		obs_sceneitem_set_pos(item, &pos);
		obs_sceneitem_set_scale(item, &scale);
		obs_sceneitem_force_update_transform(item);
	} else {
		set_mode(item, OBS_BOUNDS_SCALE_INNER, &r);
	}
	fresh.placed = known;
	fresh.w = w;
	fresh.h = h;
	obs_sceneitem_get_pos(item, &fresh.pos);
	obs_sceneitem_get_bounds(item, &fresh.box);
}

static void settle_fresh(void)
{
	float w, h;
	struct vec2 pos, box;
	obs_sceneitem_t *item = item_by_id(fresh.id);
	if (!item || GetTickCount64() > fresh.until) {
		fresh.id = 0;
		return;
	}
	if (!picture_size(item, &w, &h) || (fresh.placed && w == fresh.w && h == fresh.h))
		return;
	struct obs_sceneitem_crop c;
	obs_sceneitem_get_pos(item, &pos);
	obs_sceneitem_get_bounds(item, &box);
	obs_sceneitem_get_crop(item, &c);
	const enum obs_bounds_type want = fresh.text ? OBS_BOUNDS_NONE : OBS_BOUNDS_SCALE_INNER;
	if (!vec2_close(&pos, &fresh.pos, 0.5f) || !vec2_close(&box, &fresh.box, 0.5f) || c.left || c.top ||
	    c.right || c.bottom || obs_sceneitem_get_bounds_type(item) != want) {
		fresh.id = 0; /* nguoi dung da tu dat */
		return;
	}
	place(item);
	changed();
}

static void add_source(obs_source_t *src, bool visible)
{
	if (!scene || !src)
		return;
	obs_sceneitem_t *item = obs_scene_add(scene, src);
	if (!item) {
		say("Không thêm được nguồn \"%s\".", obs_source_get_name(src));
		return;
	}
	selected = obs_sceneitem_get_id(item);
	memset(&fresh, 0, sizeof(fresh));
	fresh.id = selected;
	fresh.text = obs_source_get_icon_type(obs_source_get_id(src)) == OBS_ICON_TYPE_TEXT;
	fresh.until = GetTickCount64() + 5 * 60 * 1000;
	place(item);
	obs_sceneitem_set_visible(item, visible);
	watch_scenes(true);
	*notice = 0;
	watch_monitor();
	changed();
}

static void add_main_picture(bool visible)
{
	obs_source_t *src = obs_get_source_by_name(MAIN_NAME);
	if (src && strcmp(obs_source_get_unversioned_id(src), MAIN_ID) != 0) {
		obs_source_release(src);
		src = NULL;
	}
	if (!src)
		src = obs_source_create(MAIN_ID, MAIN_NAME, NULL, NULL);
	add_source(src, visible);
	obs_source_release(src);
}
