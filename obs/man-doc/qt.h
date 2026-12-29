/* Cau noi toi thieu tu C sang Qt6 ma OBS dang nap san.
 *
 * Plugin bien dich bang C nen khong dung duoc header C++ cua Qt. Cac ham duoi day lay theo ten
 * xuat khau trong Qt6*.dll cua OBS luc chay; thieu bat ky ham nao thi qt_load() tra ve false va
 * plugin khong tao khung, chu khong lam OBS dung.
 *
 * Quy uoc goi cua MSVC x64: con tro `this` la tham so dau; ham tra ve doi tuong co ham tao thi
 * nhan them con tro ket qua, dung sau `this` (hoac dung dau neu la ham tinh).
 */
#pragma once
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef void QObj; /* bat ky doi tuong Qt nao */
typedef struct { void *d; const void *ptr; int64_t size; } QStr;
typedef struct { int x, y; } QPt;
typedef struct { _Alignas(16) char raw[64]; } QVar;

#define QT_FUNCS(X) \
	X(Widgets, QWidget_new, void, (QObj *, QObj *parent, int flags), "??0QWidget@@QEAA@PEAV0@V?$QFlags@W4WindowType@Qt@@@@@Z") \
	X(Widgets, winId, uintptr_t, (QObj *), "?winId@QWidget@@QEBA_KXZ") \
	X(Widgets, setAttribute, void, (QObj *, int attr, bool on), "?setAttribute@QWidget@@QEAAXW4WidgetAttribute@Qt@@_N@Z") \
	X(Widgets, setMinimumSize, void, (QObj *, int, int), "?setMinimumSize@QWidget@@QEAAXHH@Z") \
	X(Widgets, setMaximumHeight, void, (QObj *, int), "?setMaximumHeight@QWidget@@QEAAXH@Z") \
	X(Widgets, setVisible, void, (QObj *, bool), "?setVisible@QWidget@@UEAAX_N@Z") \
	X(Widgets, setEnabled, void, (QObj *, bool), "?setEnabled@QWidget@@QEAAX_N@Z") \
	X(Widgets, resize, void, (QObj *, const QPt *), "?resize@QWidget@@QEAAXAEBVQSize@@@Z") \
	X(Widgets, setToolTip, void, (QObj *, const QStr *), "?setToolTip@QWidget@@QEAAXAEBVQString@@@Z") \
	X(Widgets, setStyleSheet, void, (QObj *, const QStr *), "?setStyleSheet@QWidget@@QEAAXAEBVQString@@@Z") \
	X(Widgets, setContextMenuPolicy, void, (QObj *, int), "?setContextMenuPolicy@QWidget@@QEAAXW4ContextMenuPolicy@Qt@@@Z") \
	X(Widgets, addAction, QObj *, (QObj *, const QStr *), "?addAction@QWidget@@QEAAPEAVQAction@@AEBVQString@@@Z") \
	X(Widgets, sig_contextMenu, void, (void), "?customContextMenuRequested@QWidget@@QEAAXAEBVQPoint@@@Z") \
	X(Widgets, meta_QWidget, void, (void), "?staticMetaObject@QWidget@@2UQMetaObject@@B") \
	X(Widgets, QVBoxLayout_new, void, (QObj *, QObj *parent), "??0QVBoxLayout@@QEAA@PEAVQWidget@@@Z") \
	X(Widgets, QHBoxLayout_new, void, (QObj *), "??0QHBoxLayout@@QEAA@XZ") \
	X(Widgets, addWidget, void, (QObj *, QObj *w, int stretch, int align), "?addWidget@QBoxLayout@@QEAAXPEAVQWidget@@HV?$QFlags@W4AlignmentFlag@Qt@@@@@Z") \
	X(Widgets, addLayout, void, (QObj *, QObj *l, int stretch), "?addLayout@QBoxLayout@@QEAAXPEAVQLayout@@H@Z") \
	X(Widgets, setSpacing, void, (QObj *, int), "?setSpacing@QBoxLayout@@UEAAXH@Z") \
	X(Widgets, setMargins, void, (QObj *, int, int, int, int), "?setContentsMargins@QLayout@@QEAAXHHHH@Z") \
	X(Widgets, QPushButton_new, void, (QObj *, const QStr *, QObj *parent), "??0QPushButton@@QEAA@AEBVQString@@PEAVQWidget@@@Z") \
	X(Widgets, button_setText, void, (QObj *, const QStr *), "?setText@QAbstractButton@@QEAAXAEBVQString@@@Z") \
	X(Widgets, sig_clicked, void, (void), "?clicked@QAbstractButton@@QEAAX_N@Z") \
	X(Widgets, meta_QAbstractButton, void, (void), "?staticMetaObject@QAbstractButton@@2UQMetaObject@@B") \
	X(Widgets, QLabel_new, void, (QObj *, const QStr *, QObj *parent, int flags), "??0QLabel@@QEAA@AEBVQString@@PEAVQWidget@@V?$QFlags@W4WindowType@Qt@@@@@Z") \
	X(Widgets, label_setText, void, (QObj *, const QStr *), "?setText@QLabel@@QEAAXAEBVQString@@@Z") \
	X(Widgets, label_setWordWrap, void, (QObj *, bool), "?setWordWrap@QLabel@@QEAAX_N@Z") \
	X(Widgets, QListWidget_new, void, (QObj *, QObj *parent), "??0QListWidget@@QEAA@PEAVQWidget@@@Z") \
	X(Widgets, list_clear, void, (QObj *), "?clear@QListWidget@@QEAAXXZ") \
	X(Widgets, list_insert, void, (QObj *, int row, QObj *item), "?insertItem@QListWidget@@QEAAXHPEAVQListWidgetItem@@@Z") \
	X(Widgets, list_item, QObj *, (QObj *, int row), "?item@QListWidget@@QEBAPEAVQListWidgetItem@@H@Z") \
	X(Widgets, list_row, int, (QObj *), "?currentRow@QListWidget@@QEBAHXZ") \
	X(Widgets, list_setRow, void, (QObj *, int), "?setCurrentRow@QListWidget@@QEAAXH@Z") \
	X(Widgets, sig_itemChanged, void, (void), "?itemChanged@QListWidget@@QEAAXPEAVQListWidgetItem@@@Z") \
	X(Widgets, sig_rowChanged, void, (void), "?currentRowChanged@QListWidget@@QEAAXH@Z") \
	X(Widgets, sig_doubleClicked, void, (void), "?itemDoubleClicked@QListWidget@@QEAAXPEAVQListWidgetItem@@@Z") \
	X(Widgets, meta_QListWidget, void, (void), "?staticMetaObject@QListWidget@@2UQMetaObject@@B") \
	X(Widgets, QListWidgetItem_new, void, (QObj *, const QStr *, QObj *list, int type), "??0QListWidgetItem@@QEAA@AEBVQString@@PEAVQListWidget@@H@Z") \
	X(Widgets, item_setFlags, void, (QObj *, int), "?setFlags@QListWidgetItem@@QEAAXV?$QFlags@W4ItemFlag@Qt@@@@@Z") \
	X(Widgets, item_setData, void, (QObj *, int role, const QVar *), "?setData@QListWidgetItem@@UEAAXHAEBVQVariant@@@Z") \
	X(Widgets, item_data, QVar *, (QObj *, QVar *ret, int role), "?data@QListWidgetItem@@UEBA?AVQVariant@@H@Z") \
	X(Widgets, QMenu_new, void, (QObj *, QObj *parent), "??0QMenu@@QEAA@PEAVQWidget@@@Z") \
	X(Widgets, menu_addMenu, QObj *, (QObj *, const QStr *), "?addMenu@QMenu@@QEAAPEAV1@AEBVQString@@@Z") \
	X(Widgets, menu_addSeparator, QObj *, (QObj *), "?addSeparator@QMenu@@QEAAPEAVQAction@@XZ") \
	X(Widgets, menu_exec, QObj *, (QObj *, const QPt *, QObj *at), "?exec@QMenu@@QEAAPEAVQAction@@AEBVQPoint@@PEAV2@@Z") \
	X(Widgets, setWindowTitle, void, (QObj *, const QStr *), "?setWindowTitle@QWidget@@QEAAXAEBVQString@@@Z") \
	X(Widgets, setAccessibleName, void, (QObj *, const QStr *), "?setAccessibleName@QWidget@@QEAAXAEBVQString@@@Z") \
	X(Widgets, setFixedWidth, void, (QObj *, int), "?setFixedWidth@QWidget@@QEAAXH@Z") \
	X(Widgets, QDialog_new, void, (QObj *, QObj *parent, int flags), "??0QDialog@@QEAA@PEAVQWidget@@V?$QFlags@W4WindowType@Qt@@@@@Z") \
	X(Widgets, dialog_exec, int, (QObj *), "?exec@QDialog@@UEAAHXZ") \
	X(Widgets, dialog_done, void, (QObj *, int), "?done@QDialog@@UEAAXH@Z") \
	X(Widgets, QLineEdit_new, void, (QObj *, QObj *parent), "??0QLineEdit@@QEAA@PEAVQWidget@@@Z") \
	X(Widgets, line_text, QStr *, (QObj *, QStr *ret), "?text@QLineEdit@@QEBA?AVQString@@XZ") \
	X(Widgets, line_setText, void, (QObj *, const QStr *), "?setText@QLineEdit@@QEAAXAEBVQString@@@Z") \
	X(Widgets, QCheckBox_new, void, (QObj *, const QStr *, QObj *parent), "??0QCheckBox@@QEAA@AEBVQString@@PEAVQWidget@@@Z") \
	X(Widgets, isChecked, bool, (QObj *), "?isChecked@QAbstractButton@@QEBA_NXZ") \
	X(Widgets, setChecked, void, (QObj *, bool), "?setChecked@QAbstractButton@@QEAAX_N@Z") \
	X(Widgets, setDefault, void, (QObj *, bool), "?setDefault@QPushButton@@QEAAX_N@Z") \
	X(Widgets, setSelectionMode, void, (QObj *, int), "?setSelectionMode@QAbstractItemView@@QEAAXW4SelectionMode@1@@Z") \
	X(Widgets, item_isSelected, bool, (QObj *), "?isSelected@QListWidgetItem@@QEBA_NXZ") \
	X(Widgets, sig_selectionChanged, void, (void), "?itemSelectionChanged@QListWidget@@QEAAXXZ") \
	X(Core, QVariant_text, void, (QVar *, const QStr *), "??0QVariant@@QEAA@AEBVQString@@@Z") \
	X(Core, setProperty, bool, (QObj *, const char *, const QVar *), "?setProperty@QObject@@QEAA_NPEBDAEBVQVariant@@@Z") \
	X(Core, property, QVar *, (QObj *, QVar *ret, const char *), "?property@QObject@@QEBA?AVQVariant@@PEBD@Z") \
	X(Core, utf16, const wchar_t *, (const QStr *), "?utf16@QString@@QEBAPEBGXZ") \
	X(Gui, cursor_pos, QPt *, (QPt *ret), "?pos@QCursor@@SA?AVQPoint@@XZ") \
	X(Gui, action_setEnabled, void, (QObj *, bool), "?setEnabled@QAction@@QEAAX_N@Z") \
	X(Core, QString_new, void, (QStr *, const wchar_t *, int64_t), "??0QString@@QEAA@PEBVQChar@@_J@Z") \
	X(Core, QString_free, void, (QStr *), "??1QString@@QEAA@XZ") \
	X(Core, QVariant_new, void, (QVar *, int), "??0QVariant@@QEAA@H@Z") \
	X(Core, QVariant_free, void, (QVar *), "??1QVariant@@QEAA@XZ") \
	X(Core, QVariant_toInt, int, (const QVar *, bool *ok), "?toInt@QVariant@@QEBAHPEA_N@Z") \
	X(Core, blockSignals, bool, (QObj *, bool), "?blockSignals@QObject@@QEAA_N_N@Z") \
	X(Core, deleteLater, void, (QObj *), "?deleteLater@QObject@@QEAAXXZ") \
	X(Core, connectImpl, void *, (void *ret, const QObj *sender, void **signal, const QObj *receiver, void **slot, void *slotObj, int type, const int *types, const void *meta), \
	  "?connectImpl@QObject@@CA?AVConnection@QMetaObject@@PEBV1@PEAPEAX01PEAVQSlotObjectBase@QtPrivate@@W4ConnectionType@Qt@@PEBHPEBU3@@Z") \
	X(Core, Connection_free, void, (void *), "??1Connection@QMetaObject@@QEAA@XZ")

static struct {
#define X(dll, name, ret, args, sym) ret(*name) args;
	QT_FUNCS(X)
#undef X
	void *(*alloc)(size_t); /* cung bo nho voi operator delete cua Qt */
} qt;

/* tra ve NULL neu du, hoac ten ham bi thieu */
static const char *qt_load(void)
{
	HMODULE Widgets = GetModuleHandleW(L"Qt6Widgets.dll"), Gui = GetModuleHandleW(L"Qt6Gui.dll"),
		Core = GetModuleHandleW(L"Qt6Core.dll"), crt = GetModuleHandleW(L"ucrtbase.dll");
	if (!Widgets || !Gui || !Core || !crt)
		return "Qt6";
	FARPROC f;
#define X(dll, name, ret, args, sym) \
	f = GetProcAddress(dll, sym); \
	if (!f) \
		return #name; \
	memcpy(&qt.name, &f, sizeof(f));
	QT_FUNCS(X)
#undef X
	f = GetProcAddress(crt, "malloc");
	if (!f)
		return "malloc";
	memcpy(&qt.alloc, &f, sizeof(f));
	return NULL;
}

/* Cac lop dung o day chi 32-64 byte; cap du de khong phu thuoc kich thuoc chinh xac */
static QObj *qt_new(void)
{
	return memset(qt.alloc(256), 0, 256);
}

static QStr qstr(const char *utf8)
{
	QStr s;
	const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
	wchar_t *w = malloc(sizeof(wchar_t) * (size_t)(n > 0 ? n : 1));
	if (n > 0)
		MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, n);
	qt.QString_new(&s, w, n > 0 ? n - 1 : 0);
	free(w);
	return s;
}

/* goi mot ham nhan QString voi chuoi UTF-8 */
static void qt_text(void (*fn)(QObj *, const QStr *), QObj *obj, const char *utf8)
{
	QStr s = qstr(utf8);
	fn(obj, &s);
	qt.QString_free(&s);
}

static QObj *qt_button(const char *text, const char *tip, QObj *parent)
{
	QObj *b = qt_new();
	QStr s = qstr(text);
	qt.QPushButton_new(b, &s, parent);
	qt.QString_free(&s);
	qt_text(qt.setToolTip, b, tip);
	return b;
}

/* Nut chi co bieu tuong: giao dien cua OBS gan hinh theo "class", nen tu doi theo giao dien sang, toi */
static QObj *qt_icon_button(const char *icon, const char *name, const char *tip, QObj *parent)
{
	QObj *b = qt_button("", tip, parent);
	QStr s = qstr(icon);
	QVar v;
	qt.QVariant_text(&v, &s);
	qt.setProperty(b, "class", &v);
	qt.QVariant_free(&v);
	qt.QString_free(&s);
	qt_text(qt.setAccessibleName, b, name);
	return b;
}

static QObj *qt_action(QObj *menu, const char *text, bool enabled)
{
	/* '&' trong ten nguon se bi QMenu hieu la phim tat */
	char safe[600];
	size_t n = 0;
	for (; *text && n < sizeof(safe) - 2; text++) {
		if (*text == '&')
			safe[n++] = '&';
		safe[n++] = *text;
	}
	safe[n] = 0;
	QStr s = qstr(safe);
	QObj *a = qt.addAction(menu, &s);
	qt.QString_free(&s);
	if (!enabled)
		qt.action_setEnabled(a, false);
	return a;
}

/* bo cuc bo nho cua QtPrivate::QSlotObjectBase trong Qt 6 */
struct qt_slot {
	volatile LONG ref;
	void (*impl)(int which, struct qt_slot *self, QObj *receiver, void **args, bool *ret);
	void (*fn)(void **args);
};

static void qt_slot_impl(int which, struct qt_slot *self, QObj *receiver, void **args, bool *ret)
{
	(void)receiver;
	(void)ret;
	if (which == 0)
		free(self);
	else if (which == 1)
		self->fn(args);
}

static void qt_connect(QObj *sender, void (*signal)(void), void (*meta)(void), void (*fn)(void **args))
{
	struct qt_slot *slot = malloc(sizeof(*slot));
	slot->ref = 1;
	slot->impl = qt_slot_impl;
	slot->fn = fn;
	void *sig[2] = {NULL, NULL}, *conn[2] = {NULL, NULL}, *m;
	memcpy(&sig[0], &signal, sizeof(signal));
	memcpy(&m, &meta, sizeof(meta));
	qt.connectImpl(conn, sender, sig, sender, NULL, slot, 0, NULL, m);
	qt.Connection_free(conn);
}

/* QObject::parent(): doc truc tiep QObjectData{vptr, q_ptr, parent} */
static QObj *qt_parent(QObj *obj)
{
	void **d = ((void **)obj)[1];
	return d[2];
}
