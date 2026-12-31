/* Tu an theo scene cua man chinh; giu scene gan nhat */

/* Rieng nguon "ca man chinh" thi khong an ma giu lai scene gan nhat truoc do, xem update_hold().
 *
 * Moi nguon o man doc co the kem danh sach scene: khi man chinh dang phat mot trong cac scene do thi
 * nguon tu an, roi di thi tu hien. Danh sach nam trong private settings cua nguon nen OBS tu luu.
 * AUTO_HIDDEN phan biet "plugin da an" voi "nguoi dung tu an", de chi hien lai cai minh da an. */
#define HIDE_LIST "man_doc_an_theo_scene"
#define AUTO_HIDDEN "man_doc_da_tu_an"

static char on_air[3][256]; /* ten scene dang phat; khi dang chuyen canh thi gom ca hai scene */

/* so sanh theo ten, vi Studio Mode phat ban sao cua scene: khac uuid nhung cung ten */
static bool airing(const char *uuid)
{
	obs_source_t *src = obs_get_source_by_uuid(uuid);
	const char *name = src ? obs_source_get_name(src) : NULL;
	bool yes = false;
	for (int i = 0; name && i < 3; i++)
		yes |= *on_air[i] && strcmp(on_air[i], name) == 0;
	obs_source_release(src);
	return yes;
}

static int hide_count(obs_sceneitem_t *item)
{
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_array_t *list = obs_data_get_array(d, HIDE_LIST);
	int n = 0;
	for (size_t i = 0; i < obs_data_array_count(list); i++) {
		obs_data_t *one = obs_data_array_item(list, i);
		obs_source_t *src = obs_get_source_by_uuid(obs_data_get_string(one, "uuid"));
		n += src != NULL; /* scene da bi xoa thi khong tinh */
		obs_source_release(src);
		obs_data_release(one);
	}
	obs_data_array_release(list);
	obs_data_release(d);
	return n;
}

static bool is_main_picture(obs_sceneitem_t *item)
{
	const char *kind = obs_source_get_unversioned_id(obs_sceneitem_get_source(item));
	return kind && strcmp(kind, MAIN_ID) == 0;
}

static bool apply_hide(obs_scene_t *s, obs_sceneitem_t *item, void *unused)
{
	UNUSED_PARAMETER(s);
	UNUSED_PARAMETER(unused);
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_array_t *list = obs_data_get_array(d, HIDE_LIST);
	bool hide = false;
	const bool whole = is_main_picture(item);
	for (size_t i = 0; i < obs_data_array_count(list) && !hide && !whole; i++) {
		obs_data_t *one = obs_data_array_item(list, i);
		hide = airing(obs_data_get_string(one, "uuid"));
		obs_data_release(one);
	}
	if (hide && obs_sceneitem_visible(item)) {
		obs_data_set_bool(d, AUTO_HIDDEN, true);
		obs_sceneitem_set_visible(item, false);
	} else if (!hide && obs_data_get_bool(d, AUTO_HIDDEN)) {
		obs_data_set_bool(d, AUTO_HIDDEN, false);
		obs_sceneitem_set_visible(item, true);
	}
	obs_data_array_release(list);
	obs_data_release(d);
	return true;
}

static bool collect_dark(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	char(*names)[256] = param;
	if (!is_main_picture(item))
		return true;
	obs_data_t *d = obs_sceneitem_get_private_settings(item);
	obs_data_array_t *list = obs_data_get_array(d, HIDE_LIST);
	int n = 0;
	while (n < MAX_DARK && *names[n])
		n++;
	for (size_t i = 0; i < obs_data_array_count(list) && n < MAX_DARK; i++) {
		obs_data_t *one = obs_data_array_item(list, i);
		obs_source_t *src = obs_get_source_by_uuid(obs_data_get_string(one, "uuid"));
		if (src)
			snprintf(names[n++], 256, "%s", obs_source_get_name(src));
		obs_source_release(src);
		obs_data_release(one);
	}
	obs_data_array_release(list);
	obs_data_release(d);
	return true;
}

static struct {
	obs_source_t *parent, *child; /* nguon "ca man chinh" va scene dang giu cho no, deu giu tham chieu */
	char past[16][40];            /* uuid cac scene da phat, moi nhat dung dau */
} hold;

static void set_hold(obs_source_t *parent, obs_source_t *child)
{
	if (!parent || !child)
		parent = child = NULL;
	if (parent == hold.parent && child == hold.child)
		return;
	obs_source_t *old_parent = hold.parent, *old = hold.child;
	if (child && !obs_source_add_active_child(parent, child)) /* them truoc, bo sau: scene khong bi ngat */
		parent = child = NULL;
	hold.parent = obs_source_get_ref(parent);
	hold.child = obs_source_get_ref(child);
	EnterCriticalSection(&lock);
	shared.hold = hold.child;
	LeaveCriticalSection(&lock);
	if (old)
		obs_source_remove_active_child(old_parent, old);
	obs_source_release(old);
	obs_source_release(old_parent);
}

static void forget_scenes(void)
{
	set_hold(NULL, NULL);
	memset(hold.past, 0, sizeof(hold.past));
	memset(on_air, 0, sizeof(on_air));
}

static void remember_scene(const char *uuid)
{
	int i = 0;
	if (!uuid || !*uuid)
		return;
	while (i < 15 && strcmp(hold.past[i], uuid) != 0)
		i++;
	memmove(hold.past[1], hold.past[0], sizeof(hold.past[0]) * (size_t)i);
	snprintf(hold.past[0], sizeof(hold.past[0]), "%s", uuid);
}

static bool find_main_picture(obs_scene_t *s, obs_sceneitem_t *item, void *param)
{
	UNUSED_PARAMETER(s);
	if (is_main_picture(item))
		*(obs_source_t **)param = obs_sceneitem_get_source(item);
	return true;
}

/* Scene gan nhat khong bi an luon duoc giu san, ke ca luc no dang phat o man chinh, de khi man chinh roi di
 * thi no chay tiep lien mach chu khong bi tat roi bat lai */
static void update_hold(char dark[][256], int n_dark)
{
	obs_source_t *parent = NULL, *pick_src = NULL;
	obs_scene_enum_items(scene, find_main_picture, &parent);
	for (int i = 0; parent && n_dark && i < 16 && !pick_src; i++) {
		obs_source_t *src = *hold.past[i] ? obs_get_source_by_uuid(hold.past[i]) : NULL;
		bool ok = src && !obs_source_removed(src) && obs_scene_from_source(src);
		for (int k = 0; ok && k < n_dark; k++)
			ok = strcmp(dark[k], obs_source_get_name(src)) != 0;
		if (ok)
			pick_src = src;
		else
			obs_source_release(src);
	}
	set_hold(parent, pick_src);
	if (pick_src) {
		/* OBS luu kem bo scene, de mo lai dung luc dang o scene bi an van co hinh */
		obs_data_t *d = obs_source_get_settings(parent);
		obs_data_set_string(d, "gan_nhat", obs_source_get_uuid(pick_src));
		obs_data_release(d);
	}
	obs_source_release(pick_src);
}

/* khong goi changed(): luu xuong dia sau moi lan chuyen scene se lam khung giao dien khung lai. Lan luu
 * nao cua OBS cung ghi du ca hai trang thai, va attach() xet lai tu dau khi mo */
/* chi xet lai khi scene dang phat thay doi, nen nguoi dung van bat tat tay duoc giua chung */
static void watch_scenes(bool force)
{
	char now[3][256] = {{0}};
	obs_source_t *out = obs_get_output_source(0), *src[3] = {obs_frontend_get_current_scene(), NULL, NULL};
	if (out && obs_source_get_type(out) == OBS_SOURCE_TYPE_TRANSITION) {
		src[1] = obs_transition_get_source(out, OBS_TRANSITION_SOURCE_A);
		src[2] = obs_transition_get_source(out, OBS_TRANSITION_SOURCE_B);
	}
	for (int i = 0; i < 3; i++) {
		if (src[i])
			snprintf(now[i], sizeof(now[i]), "%s", obs_source_get_name(src[i]));
		if (i == 0 && src[0] && strcmp(hold.past[0], obs_source_get_uuid(src[0])) != 0)
			remember_scene(obs_source_get_uuid(src[0]));
		obs_source_release(src[i]);
	}
	obs_source_release(out);
	if (hold.child && obs_source_removed(hold.child))
		force = true;
	if (!force && memcmp(now, on_air, sizeof(now)) == 0)
		return;
	memcpy(on_air, now, sizeof(now));
	if (!scene)
		return;
	obs_scene_enum_items(scene, apply_hide, NULL);
	static char names[MAX_DARK][256];
	memset(names, 0, sizeof(names));
	obs_scene_enum_items(scene, collect_dark, names);
	EnterCriticalSection(&lock);
	memcpy(shared.dark, names, sizeof(names));
	for (shared.n_dark = 0; shared.n_dark < MAX_DARK && *names[shared.n_dark];)
		shared.n_dark++;
	const int n_dark = shared.n_dark;
	LeaveCriticalSection(&lock);
	update_hold(names, n_dark);
}
