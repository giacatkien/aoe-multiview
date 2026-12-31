/* Man Doc 9:16 - plugin OBS: them mot man hinh doc canh man chinh, lay nguon tu man chinh sang,
 * ghi hinh va dua ra camera ao rieng.
 *
 * Man doc la mot "canvas" phu cua OBS (co tu OBS 32) voi dung mot scene. OBS tu luu canvas, scene
 * va vi tri nguon theo bo scene; plugin chi luu thiet lap va phim tat cua minh.
 *
 * Phan luong: moi viec chay tren luong giao dien (UI), rieng draw_preview() chay tren luong
 * do hoa. `lock` bao ve `shared`, thu duy nhat hai luong dung chung. Khi giu `lock`, luong UI
 * khong goi ham nao cua OBS co the phai cho luong do hoa.
 */
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/stat.h>
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <util/dstr.h>
#include <graphics/matrix4.h>
#include "../../obs-compat.h"

OBS_DECLARE_MODULE()

/* Ca plugin la MOT ban dich: moi file .h chi duoc nap mot lan, dung theo thu tu duoi day, file sau dung duoc moi thu cua file truoc. */

/* Nen chung */
#include "base/qt.h"
#include "base/common.h"

/* Canvas doc va hinh, tieng cua no */
#include "canvas/main-picture.h"
#include "canvas/monitor.h"
#include "canvas/canvas.h"

/* Nguon nam trong man doc */
#include "items/rect.h"
#include "items/turn.h"
#include "items/place.h"
#include "items/by-scene.h"
#include "items/actions.h"

/* Dua ra: ghi hinh, camera ao */
#include "output/record.h"
#include "output/vcam.h"

/* Khung xem: ve, chuot, phim */
#include "view/space.h"
#include "view/draw.h"
#include "view/drag.h"
#include "view/menu.h"
#include "view/window.h"

/* Khung dieu khien trong OBS */
#include "dock/list.h"
#include "dock/add-dialog.h"
#include "dock/by-scene-dialog.h"
#include "dock/dock.h"

/* Thiet lap va vong doi */
#include "plugin/settings.h"
#include "plugin/events.h"
#include "plugin/test.h"

MODULE_EXPORT const char *obs_module_name(void)
{
	return TITLE;
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Thêm một màn hình dọc 9:16, lấy nguồn từ màn chính sang, ghi hình và phát ra camera ảo";
}

bool obs_module_load(void)
{
	if (!compat_load())
		return false;
	static struct obs_source_info picture = {
		.id = MAIN_ID,
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CAP_DISABLED | OBS_SOURCE_SRGB,
		.get_name = main_name,
		.create = main_create,
		.destroy = main_destroy,
		.get_width = main_width,
		.get_height = main_height,
		.video_render = main_render,
		.enum_active_sources = main_children,
		.enum_all_sources = main_children,
	};
	static struct obs_source_info setup = {
		.id = SETTINGS_ID,
		.type = OBS_SOURCE_TYPE_INPUT,
		.output_flags = OBS_SOURCE_CAP_DISABLED,
		.get_name = settings_name,
		.create = settings_create,
		.destroy = main_destroy,
		.update = settings_update,
		.get_defaults = settings_defaults,
		.get_properties = settings_properties,
	};
	InitializeCriticalSection(&lock);
	obs_register_source(&picture);
	obs_register_source(&setup);
	load_config();
	qt_ok = build_dock();
	if (qt_ok) {
		obs_frontend_add_tools_menu_item(TITLE, on_menu, NULL);
		obs_frontend_add_save_callback(on_save, NULL);
		obs_frontend_add_event_callback(on_event, NULL);
		timer = SetTimer(NULL, 0, 33, on_tick);
	}
#ifdef MD_TEST
	SetWindowsHookExW(WH_CBT, away, NULL, GetCurrentThreadId());
	proc_handler_add(obs_get_proc_handler(), "void man_doc(in string cmd)", on_test, NULL);
#endif
	info("phiên bản %s", MD_VERSION);
	return true;
}

void obs_module_unload(void)
{
	if (qt_ok) {
		obs_frontend_remove_event_callback(on_event, NULL);
		obs_frontend_remove_save_callback(on_save, NULL);
	}
	on_exit_cleanup();
	DeleteCriticalSection(&lock);
}
