/* Khung xem: doi toa do man hinh va man doc */

static float dpi_scale(void)
{
	const UINT dpi = child ? GetDpiForWindow(child) : 96;
	return dpi ? (float)dpi / 96.0f : 1.0f;
}

struct map {
	float s, x, y; /* diem man hinh = toa do man doc * s + (x, y) */
};

static struct map map_view(float w, float h, float dpi)
{
	const float pad = 10 * dpi;
	struct map m;
	m.s = fmaxf(fminf((w - 2 * pad) / CW, (h - 2 * pad) / CH), 0.01f);
	m.x = floorf((w - CW * m.s) / 2);
	m.y = floorf((h - CH * m.s) / 2);
	return m;
}

static struct vec2 to_canvas(int px, int py)
{
	const struct map m = map_view((float)child_w, (float)child_h, dpi_scale());
	struct vec2 v;
	vec2_set(&v, ((float)px - m.x) / m.s, ((float)py - m.y) / m.s);
	return v;
}

static float per_pixel(void)
{
	return dpi_scale() / map_view((float)child_w, (float)child_h, dpi_scale()).s;
}

static void publish_overlay(float guide_x, float guide_y)
{
	struct overlay o = {.guide_x = guide_x, .guide_y = guide_y};
	struct rect r;
	obs_sceneitem_t *item = item_by_id(selected);
	if (item) {
		o.straight = item_rect(item, &r, o.quad);
		if (o.straight) {
			vec2_set(&o.quad[0], r.x, r.y);
			vec2_set(&o.quad[1], r.x + r.w, r.y);
			vec2_set(&o.quad[2], r.x + r.w, r.y + r.h);
			vec2_set(&o.quad[3], r.x, r.y + r.h);
		}
		o.shown = true;
	}
	const float dpi = dpi_scale();
	EnterCriticalSection(&lock);
	shared.over = o;
	shared.dpi = dpi;
	LeaveCriticalSection(&lock);
}
