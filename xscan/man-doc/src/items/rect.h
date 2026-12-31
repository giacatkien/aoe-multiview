/* Khung cua tung nguon: do, dat, lap day, vua khit */

struct rect {
	float x, y, w, h;
};

static obs_sceneitem_t *item_by_id(int64_t id)
{
	return scene && id ? obs_scene_find_sceneitem_by_id(scene, id) : NULL;
}

static bool about(float a, float b, float slack)
{
	return fabsf(a - b) <= slack;
}

static bool same_rect(const struct rect *a, const struct rect *b)
{
	return about(a->x, b->x, 1) && about(a->y, b->y, 1) && about(a->w, b->w, 1) && about(a->h, b->h, 1);
}

/* so lan xoay 90 do theo chieu kim dong ho, 0 den 3; goc le thi lay goc vuong gan nhat */
static int turn_of(obs_sceneitem_t *item)
{
	return (int)lroundf(obs_sceneitem_get_rot(item) / 90) & 3;
}

/* `r`: khung om sat nguon nhu dang thay tren man doc; `quad`: bon goc that, theo thu tu goc cua hinh goc.
 * Tra ve true neu nguon thang hang (xoay 0, 90, 180, 270 do va khong lat): khi do keo goc, keo canh duoc */
static bool item_rect(obs_sceneitem_t *item, struct rect *r, struct vec2 quad[4])
{
	static const float px[4] = {0, 1, 1, 0}, py[4] = {0, 0, 1, 1};
	static const float cosine[4] = {1, 0, -1, 0}, sine[4] = {0, 1, 0, -1};
	struct vec2 own[4], *q = quad ? quad : own;
	struct matrix4 m;
	obs_sceneitem_get_box_transform(item, &m);
	for (int i = 0; i < 4; i++)
		vec2_set(&q[i], m.t.x + px[i] * m.x.x + py[i] * m.y.x, m.t.y + px[i] * m.x.y + py[i] * m.y.y);
	r->x = fminf(fminf(q[0].x, q[1].x), fminf(q[2].x, q[3].x));
	r->y = fminf(fminf(q[0].y, q[1].y), fminf(q[2].y, q[3].y));
	r->w = fmaxf(fmaxf(q[0].x, q[1].x), fmaxf(q[2].x, q[3].x)) - r->x;
	r->h = fmaxf(fmaxf(q[0].y, q[1].y), fmaxf(q[2].y, q[3].y)) - r->y;
	const float c = cosine[turn_of(item)], s = sine[turn_of(item)];
	return about(m.x.y * c, m.x.x * s, 0.01f) && about(m.y.x * c, -m.y.y * s, 0.01f) &&
	       m.x.x * c + m.x.y * s > 0 && m.y.y * c - m.y.x * s > 0;
}

/* dat nguon vao khung `r` nhu dang thay, giu nguyen goc xoay. OBS xoay quanh goc tren trai cua hinh goc,
 * nen goc do nam o goc nao cua khung la tuy so lan xoay */
static void set_rect(obs_sceneitem_t *item, const struct rect *r)
{
	const int turn = turn_of(item);
	struct vec2 pos, size, one;
	vec2_set(&pos, turn == 1 || turn == 2 ? r->x + r->w : r->x, turn >= 2 ? r->y + r->h : r->y);
	vec2_set(&size, turn & 1 ? r->h : r->w, turn & 1 ? r->w : r->h);
	vec2_set(&one, 1, 1);
	obs_sceneitem_defer_update_begin(item);
	if (obs_sceneitem_get_bounds_type(item) == OBS_BOUNDS_NONE) {
		obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
		obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
		obs_sceneitem_set_scale(item, &one);
	}
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_set_bounds(item, &size);
	obs_sceneitem_defer_update_end(item);
	obs_sceneitem_force_update_transform(item);
}

static void set_mode(obs_sceneitem_t *item, enum obs_bounds_type type, const struct rect *r)
{
	obs_sceneitem_set_bounds_type(item, type);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
	obs_sceneitem_set_bounds_crop(item, type == OBS_BOUNDS_SCALE_OUTER);
	obs_sceneitem_set_rot(item, 90.0f * (float)turn_of(item));
	set_rect(item, r);
}

/* kich thuoc hinh sau khi cat, nhu dang thay (xoay ngang thi rong va cao doi cho); false neu luong chua ket
 * noi nen chua biet */
static bool picture_size(obs_sceneitem_t *item, float *w, float *h)
{
	struct obs_sceneitem_crop c;
	obs_source_t *src = obs_sceneitem_get_source(item);
	obs_sceneitem_get_crop(item, &c);
	*w = (float)obs_source_get_width(src) - (float)(c.left + c.right);
	*h = (float)obs_source_get_height(src) - (float)(c.top + c.bottom);
	if (turn_of(item) & 1) {
		const float swap = *w;
		*w = *h;
		*h = swap;
	}
	return *w >= 2 && *h >= 2;
}

/* Canh dang thay o phia (hx, hy) la canh nao cua hinh goc: tra ve cho ghi so diem anh cat o canh do */
static int *crop_side(struct obs_sceneitem_crop *c, int turn, int hx, int hy)
{
	int *const side[4] = {&c->top, &c->right, &c->bottom, &c->left}; /* theo chieu kim dong ho */
	const int seen = hy < 0 ? 0 : hx > 0 ? 1 : hy > 0 ? 2 : 3;
	return side[(seen - turn) & 3];
}

/* Dua ve dang "khung om sat hinh, phan bi cat ghi ro bang so diem anh", de keo canh la cat hinh.
 * sx, sy: mot diem anh cua nguon bang bao nhieu diem tren man doc */
static bool normalize(obs_sceneitem_t *item, struct rect *r, float *sx, float *sy)
{
	float w, h;
	if (!item_rect(item, r, NULL) || !picture_size(item, &w, &h))
		return false;
	*sx = r->w / w;
	*sy = r->h / h;
	const enum obs_bounds_type type = obs_sceneitem_get_bounds_type(item);
	if (type == OBS_BOUNDS_NONE || type == OBS_BOUNDS_STRETCH)
		return true;
	if (type == OBS_BOUNDS_SCALE_OUTER && obs_sceneitem_get_bounds_crop(item)) {
		struct obs_sceneitem_crop c;
		const float s = fmaxf(*sx, *sy);
		const int cut_x = (int)lroundf((w - r->w / s) / 2), cut_y = (int)lroundf((h - r->h / s) / 2);
		obs_sceneitem_get_crop(item, &c);
		const int turn = turn_of(item);
		*crop_side(&c, turn, -1, 0) += cut_x;
		*crop_side(&c, turn, 1, 0) += cut_x;
		*crop_side(&c, turn, 0, -1) += cut_y;
		*crop_side(&c, turn, 0, 1) += cut_y;
		obs_sceneitem_set_crop(item, &c);
		*sx = *sy = s;
	} else {
		const float s = fminf(*sx, *sy);
		r->x += (r->w - w * s) / 2;
		r->y += (r->h - h * s) / 2;
		r->w = w * s;
		r->h = h * s;
		*sx = *sy = s;
	}
	set_mode(item, OBS_BOUNDS_SCALE_INNER, r);
	return true;
}

/* khung lon nhat giu dung ti le hinh, dat giua man doc */
static struct rect fit_rect(obs_sceneitem_t *item)
{
	float w, h;
	if (!picture_size(item, &w, &h))
		return (struct rect){0, 0, CW, CH};
	const float s = fminf(CW / w, CH / h);
	return (struct rect){(CW - w * s) / 2, (CH - h * s) / 2, w * s, h * s};
}

static void fit_item(obs_sceneitem_t *item, bool cover)
{
	const struct rect all = {0, 0, CW, CH};
	const struct obs_sceneitem_crop none = {0, 0, 0, 0};
	obs_sceneitem_set_crop(item, &none);
	if (cover) {
		set_mode(item, OBS_BOUNDS_SCALE_OUTER, &all);
	} else {
		const struct rect r = fit_rect(item);
		set_mode(item, OBS_BOUNDS_SCALE_INNER, &r);
	}
	changed();
}
