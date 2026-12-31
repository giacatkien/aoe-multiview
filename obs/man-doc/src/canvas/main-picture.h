/* Nguon "ca man chinh": hinh dang phat cua man chinh, hoac scene dang giu lai */

static const char *main_name(void *unused)
{
	UNUSED_PARAMETER(unused);
	return MAIN_NAME;
}

static void *main_create(obs_data_t *s, obs_source_t *source)
{
	UNUSED_PARAMETER(s);
	return source;
}

static void main_destroy(void *data)
{
	UNUSED_PARAMETER(data);
}

static uint32_t main_width(void *data)
{
	UNUSED_PARAMETER(data);
	struct obs_video_info ovi;
	return obs_get_video_info(&ovi) ? ovi.base_width : 0;
}

static uint32_t main_height(void *data)
{
	UNUSED_PARAMETER(data);
	struct obs_video_info ovi;
	return obs_get_video_info(&ovi) ? ovi.base_height : 0;
}

/* Man chinh dang phat scene nam trong danh sach an? Xem o tung khung hinh, tren luong do hoa, vi plugin chi
 * biet scene da doi sau vai chuc ms, du de scene can an lot ra mot hai khung */
static bool main_dark(void)
{
	bool dark = false;
	obs_source_t *out = obs_get_output_source(0);
	if (out && obs_source_get_type(out) == OBS_SOURCE_TYPE_TRANSITION) {
		for (int side = 0; side < 2; side++) {
			obs_source_t *src = obs_transition_get_source(
				out, side ? OBS_TRANSITION_SOURCE_B : OBS_TRANSITION_SOURCE_A);
			const char *name = src ? obs_source_get_name(src) : NULL;
			EnterCriticalSection(&lock);
			for (int i = 0; name && i < shared.n_dark; i++)
				dark |= strcmp(shared.dark[i], name) == 0;
			LeaveCriticalSection(&lock);
			obs_source_release(src);
		}
	}
	obs_source_release(out);
	return dark;
}

static obs_source_t *held_scene(void)
{
	EnterCriticalSection(&lock);
	obs_source_t *src = shared.hold ? obs_source_get_ref(shared.hold) : NULL;
	LeaveCriticalSection(&lock);
	return src;
}

static void fill(gs_effect_t *solid, float x, float y, float w, float h, uint32_t abgr);

static void main_render(void *data, gs_effect_t *effect)
{
	UNUSED_PARAMETER(effect);
	if (!main_dark()) {
		obs_render_main_texture_src_color_only();
		return;
	}
	obs_source_t *src = held_scene();
	if (src) {
		/* nen den, de cho trong trong scene khong lo ra nguon o lop duoi */
		fill(obs_get_base_effect(OBS_EFFECT_SOLID), 0, 0, (float)main_width(data), (float)main_height(data),
		     0xFF000000);
		obs_source_video_render(src);
	}
	obs_source_release(src);
}

/* scene dang giu la con cua nguon nay, nen van chay va van duoc tinh la dang dung */
static void main_children(void *data, obs_source_enum_proc_t each, void *param)
{
	obs_source_t *src = held_scene();
	if (src)
		each(data, src, param);
	obs_source_release(src);
}
