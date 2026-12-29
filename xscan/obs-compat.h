/* Ban XScan Studio (dua tren OBS 32.2) cua hai plugin, van dich voi ma nguon OBS 33.0.1. Dung chung cho ca hai.
 * Include sau obs-module.h va truoc OBS_DECLARE_MODULE().
 *
 * Copyright (C) 2026 giacatkien. GPL-2.0-or-later. */
#pragma once

/* OBS tu choi plugin ghi phien ban moi hon no. Bo cuc cac struct plugin dung giong nhau o 32.2 va 33.0;
 * nhung ham chi co o mot trong hai ban thi phai tim luc chay nhu ben duoi. */
#undef LIBOBS_API_VER
#define LIBOBS_API_VER MAKE_SEMANTIC_VERSION(32, 2, 0)

/* Nghe thu (Monitor): OBS 33 la bat / tat, OBS 32 co ba kieu (tat, chi nghe, vua nghe vua phat).
 * 0 = tat; so khac 0 la kieu dang dung, dua lai dung so do cho set_monitor_kind() de tra ve nhu cu. */
#define MONITOR_DEFAULT OBS_MONITORING_TYPE_MONITOR_AND_OUTPUT

static struct {
	bool (*get_enabled)(const obs_source_t *);
	void (*set_enabled)(obs_source_t *, bool);
	enum obs_monitoring_type (*get_type)(const obs_source_t *);
	void (*set_type)(obs_source_t *, enum obs_monitoring_type);
} compat;

static bool compat_load(void)
{
	const HMODULE obs = GetModuleHandleW(L"obs.dll");
	FARPROC f;
#define FIND(field, name)            \
	f = GetProcAddress(obs, name); \
	memcpy(&compat.field, &f, sizeof(f))
	FIND(get_enabled, "obs_source_get_monitoring_enabled");
	FIND(set_enabled, "obs_source_set_monitoring_enabled");
	FIND(get_type, "obs_source_get_monitoring_type");
	FIND(set_type, "obs_source_set_monitoring_type");
#undef FIND
	return (compat.get_enabled && compat.set_enabled) || (compat.get_type && compat.set_type);
}

static int monitor_kind(const obs_source_t *src)
{
	if (compat.get_enabled && compat.set_enabled)
		return compat.get_enabled(src) ? MONITOR_DEFAULT : 0;
	return (int)compat.get_type(src);
}

static void set_monitor_kind(obs_source_t *src, int kind)
{
	if (compat.get_enabled && compat.set_enabled)
		compat.set_enabled(src, kind != 0);
	else
		compat.set_type(src, (enum obs_monitoring_type)kind);
}
