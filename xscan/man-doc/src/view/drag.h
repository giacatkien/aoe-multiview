/* Khung xem: chon, keo, phong, cat bang chuot */

static struct {
	enum { IDLE, MOVE, RESIZE, CROP } mode;
	int hx, hy; /* nut dang keo: -1, 0, 1 */
	int64_t id, under; /* under: nguon tren cung ngay duoi chuot, se chon neu chi bam */
	bool moved;
	int px, py;
	struct vec2 from;
	struct rect box;
	struct obs_sceneitem_crop crop;
	float sx, sy;
} drag;

struct hit {
	struct vec2 at;
	int64_t id, want;
	bool want_hit;
};

static bool inside_quad(const struct vec2 q[4], const struct vec2 *p)
{
	int pos = 0, neg = 0;
	for (int i = 0; i < 4; i++) {
		const struct vec2 *a = &q[i], *b = &q[(i + 1) % 4];
		const float side = (b->x - a->x) * (p->y - a->y) - (b->y - a->y) * (p->x - a->x);
		pos += side > 0;
		neg += side < 0;
	}
	return !pos || !neg;
}

static bool test_item(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct hit *h = param;
	struct vec2 q[4];
	struct rect r;
	if (!obs_sceneitem_visible(item))
		return true;
	item_rect(item, &r, q);
	if (inside_quad(q, &h->at)) {
		h->id = obs_sceneitem_get_id(item); /* liet ke tu duoi len: cai cuoi la tren cung */
		if (h->id == h->want)
			h->want_hit = true;
	}
	return true;
}

static bool find_handle(const struct vec2 *at, int *hx, int *hy)
{
	obs_sceneitem_t *item = item_by_id(selected);
	struct rect r;
	if (!item || !item_rect(item, &r, NULL))
		return false;
	const float reach = 9 * per_pixel();
	for (int i = 0; i < 9; i++) {
		const float x = r.x + r.w * (float)(i % 3) / 2, y = r.y + r.h * (float)(i / 3) / 2;
		if (i != 4 && fabsf(at->x - x) <= reach && fabsf(at->y - y) <= reach) {
			*hx = i % 3 - 1;
			*hy = i / 3 - 1;
			return true;
		}
	}
	return false;
}

static void drag_begin(int px, int py)
{
	memset(&drag, 0, sizeof(drag));
	if (!scene)
		return;
	drag.from = to_canvas(px, py);
	drag.px = px;
	drag.py = py;
	obs_sceneitem_t *item;
	if (find_handle(&drag.from, &drag.hx, &drag.hy)) {
		item = item_by_id(selected);
		drag.id = selected;
		item_rect(item, &drag.box, NULL);
		drag.mode = drag.hx && drag.hy ? RESIZE : CROP;
		return;
	}
	struct hit h = {.at = drag.from, .want = selected};
	obs_scene_enum_items(scene, test_item, &h);
	drag.under = h.id;
	if (!h.want_hit)
		selected = h.id;
	item = item_by_id(selected);
	if (item) {
		drag.id = selected;
		item_rect(item, &drag.box, NULL);
		struct vec2 pos;
		obs_sceneitem_get_pos(item, &pos);
		drag.sx = pos.x; /* vi tri goc, co the khac goc tren trai neu nguon bi xoay */
		drag.sy = pos.y;
		drag.mode = MOVE;
	}
	publish_overlay(-1, -1);
}

struct edges {
	obs_sceneitem_t *skip;
	float x[MAX_ROWS * 2 + 3], y[MAX_ROWS * 2 + 3];
	int n;
};

static bool add_edges(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	struct edges *e = param;
	struct rect r;
	if (item != e->skip && obs_sceneitem_visible(item) && item_rect(item, &r, NULL) && e->n < MAX_ROWS * 2) {
		e->x[e->n] = r.x;
		e->y[e->n++] = r.y;
		e->x[e->n] = r.x + r.w;
		e->y[e->n++] = r.y + r.h;
	}
	return true;
}

/* cac duong de hit vao: mep va giua man doc, mep cac nguon khac. Phan tu 0 la duong giua */
static void collect_edges(struct edges *e, obs_sceneitem_t *skip)
{
	e->skip = skip;
	e->x[0] = CW / 2;
	e->x[1] = 0;
	e->x[2] = CW;
	e->y[0] = CH / 2;
	e->y[1] = 0;
	e->y[2] = CH;
	e->n = 3;
	obs_scene_enum_items(scene, add_edges, e);
}

/* lech can bu de `v` trung duong gan nhat; `middle`: chi xet duong giua, nguoc lai bo duong giua */
static bool snap_to(const float *lines, int n, float v, bool middle, float *best, float *offset, float *guide)
{
	bool found = false;
	for (int i = middle ? 0 : 1; i < (middle ? 1 : n); i++) {
		const float d = lines[i] - v;
		if (fabsf(d) < *best) {
			*best = fabsf(d);
			*offset = d;
			*guide = lines[i];
			found = true;
		}
	}
	return found;
}

static void drag_move(int px, int py)
{
	if (drag.mode == IDLE)
		return;
	if (!drag.moved && abs(px - drag.px) < 3 && abs(py - drag.py) < 3)
		return;
	obs_sceneitem_t *item = item_by_id(drag.id);
	if (!item) {
		drag.mode = IDLE;
		return;
	}
	if (!drag.moved && drag.mode == CROP) {
		if (!normalize(item, &drag.box, &drag.sx, &drag.sy)) {
			say("Nguồn này chưa có hình nên chưa cắt được cạnh.");
			drag.mode = IDLE;
			return;
		}
		obs_sceneitem_get_crop(item, &drag.crop);
	}
	drag.moved = true;
	const struct vec2 at = to_canvas(px, py);
	float dx = at.x - drag.from.x, dy = at.y - drag.from.y, gx = -1, gy = -1;
	const float reach = GetKeyState(VK_CONTROL) < 0 ? 0 : 8 * per_pixel();
	const struct rect b = drag.box;
	struct edges *e = malloc(sizeof(*e));
	collect_edges(e, item);

	if (drag.mode == MOVE) {
		if (GetKeyState(VK_SHIFT) < 0) { /* giu thang hang */
			if (fabsf(dx) > fabsf(dy))
				dy = 0;
			else
				dx = 0;
		}
		float best = reach, off = 0;
		snap_to(e->x, e->n, b.x + dx, false, &best, &off, &gx);
		snap_to(e->x, e->n, b.x + b.w + dx, false, &best, &off, &gx);
		snap_to(e->x, e->n, b.x + b.w / 2 + dx, true, &best, &off, &gx);
		dx += off;
		best = reach;
		off = 0;
		snap_to(e->y, e->n, b.y + dy, false, &best, &off, &gy);
		snap_to(e->y, e->n, b.y + b.h + dy, false, &best, &off, &gy);
		snap_to(e->y, e->n, b.y + b.h / 2 + dy, true, &best, &off, &gy);
		dy += off;
		struct vec2 pos;
		vec2_set(&pos, drag.sx + dx, drag.sy + dy);
		obs_sceneitem_set_pos(item, &pos);
	} else if (drag.mode == RESIZE) {
		const float ax = drag.hx > 0 ? b.x : b.x + b.w, ay = drag.hy > 0 ? b.y : b.y + b.h;
		float s = fmaxf((b.w + dx * (float)drag.hx) / b.w, (b.h + dy * (float)drag.hy) / b.h);
		s = fmaxf(s, MIN_SIZE / fminf(b.w, b.h));
		float best = reach, off = 0;
		if (snap_to(e->x, e->n, ax + (float)drag.hx * b.w * s, false, &best, &off, &gx))
			s += off * (float)drag.hx / b.w;
		best = reach;
		off = 0;
		if (gx < 0 && snap_to(e->y, e->n, ay + (float)drag.hy * b.h * s, false, &best, &off, &gy))
			s += off * (float)drag.hy / b.h;
		s = fmaxf(s, 0.02f);
		const struct rect r = {drag.hx > 0 ? ax : ax - b.w * s, drag.hy > 0 ? ay : ay - b.h * s, b.w * s,
				       b.h * s};
		set_rect(item, &r);
	} else {
		/* keo canh = cat hinh; keo nguoc ra thi lay lai phan da cat */
		struct obs_sceneitem_crop c = drag.crop;
		struct rect r = b;
		int *const side = crop_side(&c, turn_of(item), drag.hx, drag.hy);
		const float had = (float)*side;
		float best = reach, off = 0;
		if (drag.hx) {
			const float edge = drag.hx > 0 ? b.x + b.w : b.x;
			snap_to(e->x, e->n, edge + dx, false, &best, &off, &gx);
			const float cut = roundf(fclamp(-(dx + off) * (float)drag.hx / drag.sx, -had,
							(b.w - MIN_SIZE) / drag.sx));
			*side = (int)(had + cut);
			r.w = b.w - cut * drag.sx;
			if (drag.hx < 0)
				r.x = b.x + cut * drag.sx;
		} else {
			const float edge = drag.hy > 0 ? b.y + b.h : b.y;
			snap_to(e->y, e->n, edge + dy, false, &best, &off, &gy);
			const float cut = roundf(fclamp(-(dy + off) * (float)drag.hy / drag.sy, -had,
							(b.h - MIN_SIZE) / drag.sy));
			*side = (int)(had + cut);
			r.h = b.h - cut * drag.sy;
			if (drag.hy < 0)
				r.y = b.y + cut * drag.sy;
		}
		obs_sceneitem_set_crop(item, &c);
		set_rect(item, &r);
	}
	free(e);
	obs_sceneitem_force_update_transform(item);
	publish_overlay(gx, gy);
}

static void drag_end(void)
{
	if (drag.mode == MOVE && !drag.moved && drag.under)
		selected = drag.under;
	if (drag.moved)
		changed();
	drag.mode = IDLE;
	publish_overlay(-1, -1);
}
