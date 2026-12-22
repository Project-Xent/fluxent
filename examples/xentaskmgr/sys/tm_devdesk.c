#ifndef NTDDI_VERSION
  #define NTDDI_VERSION 0x0a000000
#endif
#ifndef COBJMACROS
  #define COBJMACROS
#endif
#define CINTERFACE

#include "tm_app.h"

#include <windows.h>
#include <shobjidl.h>
#include <stdlib.h>

void tm_devdesk_apply(HWND hwnd) {
	static bool done;
	wchar_t     id [64];
	if (done || !hwnd || !IsWindowVisible(hwnd) || !GetEnvironmentVariableW(L"XENTASKMGR_DESKTOP", id, 64)) return;
	GUID target;
	if (FAILED(CLSIDFromString(id, &target))) {
		done = true;
		return;
	}
	IVirtualDesktopManager *vdm = NULL;
	if (FAILED(CoCreateInstance(
		  &CLSID_VirtualDesktopManager, NULL, CLSCTX_ALL, &IID_IVirtualDesktopManager, ( void ** ) &vdm
		)))
		return;
	done = SUCCEEDED(IVirtualDesktopManager_MoveWindowToDesktop(vdm, hwnd, &target));
	IVirtualDesktopManager_Release(vdm);
}
