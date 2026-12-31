/* Tieng Monitor cua nguon chi co o man doc */

/* OBS phat tieng Monitor cua moi nguon dang hien, ke ca khi chi hien o man doc: nguoi dung se nghe
 * hai tieng chong nhau. Vi vay nguon chi co o man doc bi tat Monitor, den khi man chinh dung no. */
#define MAX_QUIET 128
static struct quiet {
	char uuid[40];
	int kind;     /* kieu Monitor truoc khi tat */
	bool allowed; /* nguoi dung tu bat lai Monitor: ton trong, khong tat nua */
} quiet[MAX_QUIET];
static int quiet_count;

struct sources {
	obs_source_t *s[512];
	int n;
	bool multiview; /* co AOE Multiview dang phat: plugin do tu lo tieng, dung bat lai giua chung */
};

static bool in_set(const struct sources *set, const obs_source_t *src)
{
	for (int i = 0; i < set->n; i++)
		if (set->s[i] == src)
			return true;
	return false;
}

static void collect_active(obs_source_t *parent, obs_source_t *src, void *param)
{
	UNUSED_PARAMETER(parent);
	struct sources *set = param;
	const char *id = obs_source_get_unversioned_id(src);
	if (id && strcmp(id, "aoe_multiview_frame") == 0)
		set->multiview = true;
	if (set->n < 512 && (obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) && !in_set(set, src) &&
	    (src = obs_source_get_ref(src)) != NULL)
		set->s[set->n++] = src;
}

static void free_set(struct sources *set)
{
	for (int i = 0; i < set->n; i++)
		obs_source_release(set->s[i]);
	free(set);
}

static void set_monitor(const char *uuid, int kind)
{
	obs_source_t *src = obs_get_source_by_uuid(uuid);
	if (src)
		set_monitor_kind(src, kind);
	obs_source_release(src);
}

static void restore_monitor(void)
{
	while (quiet_count)
		if (!quiet[--quiet_count].allowed)
			set_monitor(quiet[quiet_count].uuid, quiet[quiet_count].kind);
}

static void watch_monitor(void)
{
	struct sources *on_main = calloc(1, sizeof(*on_main)), *here = calloc(1, sizeof(*here));
	for (uint32_t i = 0; i < MAX_CHANNELS; i++) {
		obs_source_t *out = obs_get_output_source(i);
		if (out) {
			collect_active(NULL, out, on_main);
			obs_source_enum_active_tree(out, collect_active, on_main);
		}
		obs_source_release(out);
	}
	obs_source_enum_active_tree(obs_scene_get_source(scene), collect_active, here);

	for (int i = quiet_count - 1; i >= 0; i--) {
		obs_source_t *src = obs_get_source_by_uuid(quiet[i].uuid);
		const bool main_has = src && in_set(on_main, src);
		if (src && !main_has && in_set(here, src)) {
			if (monitor_kind(src))
				quiet[i].allowed = true;
		} else if (!main_has || !on_main->multiview) {
			if (src && !quiet[i].allowed)
				set_monitor_kind(src, quiet[i].kind);
			quiet[i] = quiet[--quiet_count];
		}
		obs_source_release(src);
	}
	for (int i = 0; i < here->n; i++) {
		obs_source_t *src = here->s[i];
		const char *uuid = obs_source_get_uuid(src);
		if (in_set(on_main, src) || !monitor_kind(src) || quiet_count >= MAX_QUIET)
			continue;
		bool known = false;
		for (int k = 0; k < quiet_count; k++)
			known |= strcmp(quiet[k].uuid, uuid) == 0;
		if (known)
			continue;
		snprintf(quiet[quiet_count].uuid, sizeof(quiet[0].uuid), "%s", uuid);
		quiet[quiet_count].kind = monitor_kind(src);
		quiet[quiet_count++].allowed = false;
		set_monitor_kind(src, 0);
	}
	free_set(on_main);
	free_set(here);
}
