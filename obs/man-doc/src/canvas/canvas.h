/* Canvas doc: tao, dat thong so hinh, chua vi tri hong, vao ra bo scene */

static bool recording(void)
{
	return rec.out && obs_output_active(rec.out);
}

static bool vcam_on(void)
{
	return vcam && obs_output_active(vcam);
}

/* Thong so hinh cua man doc: theo man chinh, tru kich thuoc luon la 9:16 */
static bool wanted_video(struct obs_video_info *ovi)
{
	if (!obs_get_video_info(ovi))
		return false;
	ovi->base_width = (uint32_t)CW;
	ovi->base_height = (uint32_t)CH;
	ovi->output_width = cfg.width == 720 ? 720 : 1080;
	ovi->output_height = cfg.width == 720 ? 1280 : 1920;
	ovi->output_format = VIDEO_FORMAT_NV12; /* H.264 va camera ao deu can dang nay */
	if (ovi->colorspace == VIDEO_CS_2100_PQ || ovi->colorspace == VIDEO_CS_2100_HLG)
		ovi->colorspace = VIDEO_CS_709;
	return true;
}

static void watch_scenes(bool force);
static void remember_scene(const char *uuid);
static void set_hold(obs_source_t *parent, obs_source_t *child);
static void forget_scenes(void);
static bool find_main_picture(obs_scene_t *s, obs_sceneitem_t *item, void *param);

static bool refresh_item(obs_scene_t *s, obs_sceneitem_t *item, void *unused)
{
	UNUSED_PARAMETER(s);
	UNUSED_PARAMETER(unused);
	obs_sceneitem_force_update_transform(item);
	return true;
}

static void heal_positions(void);

/* Dat lai khi vua mo bo scene, doi do phan giai xuat, hoac nguoi dung doi FPS cua OBS */
static void apply_video(void)
{
	struct obs_video_info want;
	if (!canvas || !wanted_video(&want))
		return;
	if (obs_canvas_has_video(canvas) && want.fps_num == applied.fps_num && want.fps_den == applied.fps_den &&
	    want.output_width == applied.output_width && want.colorspace == applied.colorspace &&
	    want.range == applied.range && want.scale_type == applied.scale_type)
		return;
	if (recording() || vcam_on())
		return; /* thu lai o nhip sau, khi da dung */
	if (!obs_canvas_reset_video(canvas, &want)) {
		warn("khong dat duoc thong so hinh cho man doc");
		return;
	}
	applied = want;
	heal_positions();
	obs_scene_enum_items(scene, refresh_item, NULL);
	info("man doc %ux%u, %.2f fps", want.output_width, want.output_height,
	     (double)want.fps_num / (double)want.fps_den);
}

/* OBS nap bo scene truoc khi man doc co kich thuoc. Bo scene kieu cu (toa do diem anh) ma OBS doi sang
 * kieu moi (toa do ti le) luc do thi moi vi tri bi chia cho 0. Khi ay nap lai scene tu du lieu goc, luc nay
 * kich thuoc da co. Du lieu tung bi luu trong tinh trang hong thi dat nguon ve vi tri mac dinh. */
struct item_sources {
	obs_source_t *s[256];
	int n;
	bool broken;
};

static bool check_item(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct item_sources *all = param;
	struct vec2 pos, scale, bounds;
	obs_sceneitem_get_pos(item, &pos);
	obs_sceneitem_get_scale(item, &scale);
	obs_sceneitem_get_bounds(item, &bounds);
	if (!isfinite(pos.x + pos.y) || !isfinite(scale.x + scale.y) || !isfinite(bounds.x + bounds.y))
		all->broken = true;
	/* ban 1.3.0 mo lai lan nua thi luu co thanh 0: nguon van con ma khong bao gio thay */
	if (scale.x == 0 || scale.y == 0 ||
	    (obs_sceneitem_get_bounds_type(item) != OBS_BOUNDS_NONE && (bounds.x <= 0 || bounds.y <= 0)))
		all->broken = true;
	if (all->n < 256)
		all->s[all->n++] = obs_source_get_ref(obs_sceneitem_get_source(item));
	return true;
}

static bool has_point(obs_data_t *item, const char *key, bool is_size)
{
	obs_data_t *v = obs_data_get_obj(item, key);
	const bool ok = v && obs_data_has_user_value(v, "x") && obs_data_has_user_value(v, "y") &&
			isfinite(obs_data_get_double(v, "x")) && isfinite(obs_data_get_double(v, "y")) &&
			(!is_size || (obs_data_get_double(v, "x") != 0 && obs_data_get_double(v, "y") != 0));
	obs_data_release(v);
	return ok;
}

static void put_point(obs_data_t *item, const char *key, double x, double y)
{
	obs_data_t *v = obs_data_create();
	obs_data_set_double(v, "x", x);
	obs_data_set_double(v, "y", y);
	obs_data_set_obj(item, key, v);
	obs_data_release(v);
}

static void heal_positions(void)
{
	static const char *const relative[] = {"pos_rel", "scale_rel", "bounds_rel", "scale_ref"};
	struct item_sources all = {.n = 0};
	obs_scene_enum_items(scene, check_item, &all);
	if (all.broken && obs_canvas_has_video(canvas)) {
		obs_source_t *src = obs_scene_get_source(scene);
		obs_data_t *d = obs_source_get_settings(src);
		obs_data_array_t *items = obs_data_get_array(d, "items");
		for (size_t i = 0; i < obs_data_array_count(items); i++) {
			obs_data_t *one = obs_data_array_item(items, i);
			for (int k = 0; k < 4; k++)
				obs_data_erase(one, relative[k]);
			const bool boxed = obs_data_get_int(one, "bounds_type") != OBS_BOUNDS_NONE;
			if (!has_point(one, "pos", false) || !has_point(one, "scale", true) ||
			    !has_point(one, "bounds", boxed)) {
				put_point(one, "pos", 0, 0);
				obs_data_set_double(one, "rot", 0);
				put_point(one, "scale", 1, 1);
				put_point(one, "bounds", CW, CW * 9 / 16);
			}
			obs_data_release(one);
		}
		obs_data_array_release(items);
		obs_data_release(d);
		obs_source_load(src); /* `all` giu cac nguon song trong luc OBS go item cu, tao item moi */
		info("nap lai vi tri %d nguon", all.n);
	}
	for (int i = 0; i < all.n; i++)
		obs_source_release(all.s[i]);
}

static void attach(void)
{
	if (canvas)
		return;
	canvas = obs_get_canvas_by_name(TITLE);
	if (canvas && obs_canvas_removed(canvas)) {
		obs_canvas_release(canvas);
		canvas = NULL;
	}
	if (!canvas) {
		struct obs_video_info ovi;
		if (!wanted_video(&ovi))
			return;
		canvas = obs_frontend_add_canvas(TITLE, &ovi, ACTIVATE | SCENE_REF);
		if (!canvas) {
			warn("OBS khong tao duoc canvas");
			return;
		}
		applied = ovi;
	}
	scene = obs_canvas_get_scene_by_name(canvas, SCENE_NAME);
	if (!scene)
		scene = obs_canvas_scene_create(canvas, SCENE_NAME);
	apply_video();
	heal_positions();
	restore_monitor(); /* con lai trong bo scene tu lan truoc; nhip toi se xet lai */
	obs_canvas_set_channel(canvas, 0, obs_scene_get_source(scene));
	watch_monitor();
	obs_source_t *whole = NULL;
	obs_scene_enum_items(scene, find_main_picture, &whole);
	if (whole) {
		obs_data_t *d = obs_source_get_settings(whole);
		remember_scene(obs_data_get_string(d, "gan_nhat"));
		obs_data_release(d);
	}
	watch_scenes(true);
	EnterCriticalSection(&lock);
	shared.canvas = canvas;
	LeaveCriticalSection(&lock);
}

static void finish_record(bool now);

/* Dung ghi, tat camera ao va cho xong han: canvas sap bien mat cung bo scene */
static void stop_outputs(void)
{
	if (recording())
		obs_output_stop(rec.out);
	if (vcam_on())
		obs_output_stop(vcam);
	for (int i = 0; i < 500 && (recording() || vcam_on()); i++)
		Sleep(10);
	if (recording())
		obs_output_force_stop(rec.out);
	if (vcam_on())
		obs_output_force_stop(vcam);
	finish_record(true);
	obs_output_release(vcam);
	vcam = NULL;
}

static void detach(void)
{
	stop_outputs();
	restore_monitor();
	forget_scenes();
	EnterCriticalSection(&lock);
	shared.canvas = NULL;
	memset(&shared.over, 0, sizeof(shared.over));
	LeaveCriticalSection(&lock);
	obs_scene_release(scene);
	obs_canvas_release(canvas);
	scene = NULL;
	canvas = NULL;
	selected = 0;
	memset(&applied, 0, sizeof(applied));
}
