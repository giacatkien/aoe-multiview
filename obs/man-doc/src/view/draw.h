/* Khung xem: ve, chay tren luong do hoa */

static void fill(gs_effect_t *solid, float x, float y, float w, float h, uint32_t abgr)
{
	struct vec4 color;
	vec4_from_rgba(&color, abgr);
	gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &color);
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0);
	while (gs_effect_loop(solid, "Solid"))
		gs_draw_sprite(NULL, 0, (uint32_t)fmaxf(w, 1), (uint32_t)fmaxf(h, 1));
	gs_matrix_pop();
}

static void frame(gs_effect_t *solid, float x, float y, float w, float h, float t, uint32_t abgr)
{
	fill(solid, x, y, w, t, abgr);
	fill(solid, x, y + h - t, w, t, abgr);
	fill(solid, x, y, t, h, abgr);
	fill(solid, x + w - t, y, t, h, abgr);
}

static void draw_preview(void *unused, uint32_t cx, uint32_t cy)
{
	UNUSED_PARAMETER(unused);
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	EnterCriticalSection(&lock);
	const struct overlay o = shared.over;
	const float dpi = shared.dpi > 0 ? shared.dpi : 1;
	const struct map m = map_view((float)cx, (float)cy, dpi);

	gs_viewport_push();
	gs_projection_push();
	gs_ortho(0, (float)cx, 0, (float)cy, -100, 100);
	gs_set_viewport(0, 0, (int)cx, (int)cy);
	frame(solid, m.x - 1, m.y - 1, CW * m.s + 2, CH * m.s + 2, 1, 0xFF6A6059);
	fill(solid, m.x, m.y, CW * m.s, CH * m.s, 0xFF000000);
	if (shared.canvas) {
		gs_ortho(0, CW, 0, CH, -100, 100);
		gs_set_viewport((int)m.x, (int)m.y, (int)(CW * m.s), (int)(CH * m.s));
		obs_render_canvas_texture_src_color_only(shared.canvas);
		gs_ortho(0, (float)cx, 0, (float)cy, -100, 100);
		gs_set_viewport(0, 0, (int)cx, (int)cy);
	}
	LeaveCriticalSection(&lock);

	const uint32_t line = 0xFF4BB0E3; /* vang, thu tu ABGR */
	const float t = fmaxf(1, floorf(2 * dpi)), k = floorf(8 * dpi);
	if (o.shown && o.straight) {
		const float x = m.x + o.quad[0].x * m.s, y = m.y + o.quad[0].y * m.s;
		const float w = (o.quad[2].x - o.quad[0].x) * m.s, h = (o.quad[2].y - o.quad[0].y) * m.s;
		frame(solid, x, y, w, h, t, line);
		for (int i = 0; i < 9; i++)
			if (i != 4)
				fill(solid, x + w * (float)(i % 3) / 2 - k / 2, y + h * (float)(i / 3) / 2 - k / 2, k,
				     k, line);
	} else if (o.shown) {
		struct vec4 color;
		vec4_from_rgba(&color, line);
		gs_effect_set_vec4(gs_effect_get_param_by_name(solid, "color"), &color);
		while (gs_effect_loop(solid, "Solid")) {
			gs_render_start(true);
			for (int i = 0; i < 5; i++)
				gs_vertex2f(m.x + o.quad[i % 4].x * m.s, m.y + o.quad[i % 4].y * m.s);
			gs_render_stop(GS_LINESTRIP);
		}
	}
	if (o.guide_x >= 0 && o.shown)
		fill(solid, m.x + o.guide_x * m.s, m.y, 1, CH * m.s, 0xFFFFD040);
	if (o.guide_y >= 0 && o.shown)
		fill(solid, m.x, m.y + o.guide_y * m.s, CW * m.s, 1, 0xFFFFD040);
	gs_projection_pop();
	gs_viewport_pop();
}
