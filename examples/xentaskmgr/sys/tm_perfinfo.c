#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <initguid.h>
#include <d3d12.h>
#include <devguid.h>
#include <devpkey.h>
#include <setupapi.h>
#include <winioctl.h>
#include <wlanapi.h>

#include "tm_app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef UINT D3DKMT_HANDLE;

typedef struct KmtOpen {
	LUID          luid;
	D3DKMT_HANDLE h;
} KmtOpen;

typedef struct KmtQuery {
	D3DKMT_HANDLE h;
	int           type;
	void         *data;
	UINT          size;
} KmtQuery;

typedef struct KmtSegGroup {
	UINT32    phys;
	ULONGLONG legacy [3];
	ULONGLONG local, nonlocal, nonbudget;
} KmtSegGroup;

typedef struct KmtPerfData {
	UINT32    phys;
	ULONGLONG mem_freq, max_mem_freq, max_mem_freq_oc, mem_bw, pcie_bw;
	ULONG     fan, power, temp;
	UCHAR     pso;
} KmtPerfData;

enum
{
	KMT_SEGMENT_GROUP = 42,
	KMT_PERF_DATA     = 62,
};

typedef LONG(WINAPI *KmtOpenFn)(KmtOpen *);
typedef LONG(WINAPI *KmtQueryFn)(KmtQuery *);
typedef LONG(WINAPI *KmtCloseFn)(D3DKMT_HANDLE *);

static struct {
	KmtOpenFn  open;
	KmtQueryFn query;
	KmtCloseFn close;
	bool       loaded;
} g_kmt;

static void w2u(wchar_t const *ws, char *out, int cap) {
	out [0] = 0;
	if (ws && ws [0]) WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, cap, NULL, NULL);
}

static bool kmt_load(void) {
	if (g_kmt.loaded) return g_kmt.query != NULL;
	g_kmt.loaded = true;
	HMODULE g    = GetModuleHandleW(L"gdi32.dll");
	if (!g) return false;
	g_kmt.open  = ( KmtOpenFn ) ( void * ) GetProcAddress(g, "D3DKMTOpenAdapterFromLuid");
	g_kmt.close = ( KmtCloseFn ) ( void * ) GetProcAddress(g, "D3DKMTCloseAdapter");
	g_kmt.query
	  = g_kmt.open && g_kmt.close ? ( KmtQueryFn ) ( void * ) GetProcAddress(g, "D3DKMTQueryAdapterInfo") : NULL;
	return g_kmt.query != NULL;
}

static bool kmt_query(LUID luid, int type, void *data, UINT size) {
	if (!kmt_load()) return false;
	KmtOpen o = {luid, 0};
	if (g_kmt.open(&o) != 0) return false;
	KmtQuery q  = {o.h, type, data, size};
	bool     ok = g_kmt.query(&q) == 0;
	g_kmt.close(&o.h);
	return ok;
}

bool tm_info_gpu_temp(LUID luid, int *out) {
	KmtPerfData pd = {0};
	if (!kmt_query(luid, KMT_PERF_DATA, &pd, sizeof(pd)) || pd.temp == 0) return false;
	*out = ( int ) (pd.temp / 10u);
	return true;
}

static void gpu_feature_level(IUnknown *adapter, TmPerfGpu *g) {
	ID3D12Device *dev = NULL;
	if (FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, ( void ** ) &dev)) || !dev) return;
	D3D_FEATURE_LEVEL const levels [] = {
	  D3D_FEATURE_LEVEL_12_2, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1,
	  D3D_FEATURE_LEVEL_11_0};
	D3D12_FEATURE_DATA_FEATURE_LEVELS fl = {5, levels, D3D_FEATURE_LEVEL_11_0};
	ID3D12Device_CheckFeatureSupport(dev, D3D12_FEATURE_FEATURE_LEVELS, &fl, sizeof(fl));
	ID3D12Device_Release(dev);
	int major = ( int ) fl.MaxSupportedFeatureLevel >> 12, minor = (( int ) fl.MaxSupportedFeatureLevel >> 8) & 0xf;
	snprintf(g->dx_ver, sizeof(g->dx_ver), "12 (FL %d.%d)", major, minor);
}

static bool device_matches(HDEVINFO h, SP_DEVINFO_DATA *dd, unsigned ven, unsigned dev) {
	wchar_t     ids [512] = {0};
	DEVPROPTYPE t;
	if (!SetupDiGetDevicePropertyW(h, dd, &DEVPKEY_Device_HardwareIds, &t, ( BYTE * ) ids, sizeof(ids) - 4, NULL, 0))
		return false;
	wchar_t want [32];
	swprintf(want, 32, L"VEN_%04X&DEV_%04X", ven, dev);
	return wcsstr(ids, want) != NULL;
}

static void gpu_driver_date(HDEVINFO h, SP_DEVINFO_DATA *dd, TmPerfGpu *g) {
	FILETIME    ft;
	DEVPROPTYPE t;
	SYSTEMTIME  st;
	if (!SetupDiGetDevicePropertyW(h, dd, &DEVPKEY_Device_DriverDate, &t, ( BYTE * ) &ft, sizeof(ft), NULL, 0)) return;
	if (!FileTimeToSystemTime(&ft, &st)) return;
	wchar_t buf [24];
	if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &st, NULL, buf, 24, NULL))
		w2u(buf, g->driver_date, 24);
}

static ULONGLONG gpu_physical_memory(HDEVINFO h, SP_DEVINFO_DATA *dd) {
	HKEY key = SetupDiOpenDevRegKey(h, dd, DICS_FLAG_GLOBAL, 0, DIREG_DRV, KEY_READ);
	if (key == INVALID_HANDLE_VALUE) return 0;
	ULONGLONG v = 0;
	DWORD     n = sizeof(v);
	if (RegQueryValueExW(key, L"HardwareInformation.qwMemorySize", NULL, NULL, ( BYTE * ) &v, &n) != ERROR_SUCCESS)
		v = 0;
	RegCloseKey(key);
	return v;
}

static void gpu_device_props(HDEVINFO h, SP_DEVINFO_DATA *dd, double ded_gb, TmPerfGpu *g) {
	wchar_t     buf [256];
	DEVPROPTYPE t;
	if (SetupDiGetDevicePropertyW(h, dd, &DEVPKEY_Device_DriverVersion, &t, ( BYTE * ) buf, sizeof(buf), NULL, 0))
		w2u(buf, g->driver_ver, sizeof(g->driver_ver));
	if (SetupDiGetDevicePropertyW(h, dd, &DEVPKEY_Device_LocationInfo, &t, ( BYTE * ) buf, sizeof(buf), NULL, 0))
		w2u(buf, g->location, sizeof(g->location));
	gpu_driver_date(h, dd, g);
	double phys = ( double ) gpu_physical_memory(h, dd) / (1024.0 * 1024.0 * 1024.0);
	if (phys > ded_gb) g->ded_total_gb = phys, g->reserved_mb = (phys - ded_gb) * 1024.0;
}

static void gpu_setupapi(unsigned ven, unsigned dev, double ded_gb, TmPerfGpu *g) {
	HDEVINFO h = SetupDiGetClassDevsW(&GUID_DEVCLASS_DISPLAY, NULL, NULL, DIGCF_PRESENT);
	if (h == INVALID_HANDLE_VALUE) return;
	SP_DEVINFO_DATA dd = {.cbSize = sizeof(dd)};
	for (DWORD i = 0; SetupDiEnumDeviceInfo(h, i, &dd); i++) {
		if (!device_matches(h, &dd, ven, dev)) continue;
		gpu_device_props(h, &dd, ded_gb, g);
		break;
	}
	SetupDiDestroyDeviceInfoList(h);
}

void tm_info_gpu(void *adapter, LUID luid, unsigned ven, unsigned dev, TmPerfGpu *g) {
	KmtSegGroup sg = {0};
	g->dedicated   = kmt_query(luid, KMT_SEGMENT_GROUP, &sg, sizeof(sg)) ? sg.nonlocal > 0 : g->ded_total_gb > 0.5;
	gpu_setupapi(ven, dev, g->ded_total_gb, g);
	gpu_feature_level(( IUnknown * ) adapter, g);
	g->has_temp = tm_info_gpu_temp(luid, &g->temp_c);
}

static char const *smbios_form_factor(BYTE v) {
	static char const *const names [] = {
	  "",
	  "Other",
	  "Unknown",
	  "SIMM",
	  "SIP",
	  "Chip",
	  "DIP",
	  "ZIP",
	  "Proprietary card",
	  "DIMM",
	  "TSOP",
	  "Row of chips",
	  "RIMM",
	  "SODIMM",
	  "SRIMM",
	  "FB-DIMM",
	  "Die",
	};
	return v < sizeof(names) / sizeof(names [0]) ? names [v] : "";
}

static char const *smbios_mem_type(BYTE v) {
	static char const *const names [] = {
	  [0x12] = "DDR",
	  [0x13] = "DDR2",
	  [0x18] = "DDR3",
	  [0x1a] = "DDR4",
	  [0x1b] = "LPDDR",
	  [0x1c] = "LPDDR2",
	  [0x1d] = "LPDDR3",
	  [0x1e] = "LPDDR4",
	  [0x22] = "DDR5",
	  [0x23] = "LPDDR5",
	};
	return v < sizeof(names) / sizeof(names [0]) && names [v] ? names [v] : "";
}

static void smbios_memory_device(BYTE const *p, TmPerfMem *m) {
	BYTE len = p [1];
	if (len < 0x15) return;
	m->slots_total++;
	WORD size = *( WORD const * ) (p + 0x0c);
	if (size == 0 || size == 0xffff) return;
	m->slots_used++;
	snprintf(m->form_factor, sizeof(m->form_factor), "%s", smbios_form_factor(p [0x0e]));
	snprintf(m->mem_type, sizeof(m->mem_type), "%s", smbios_mem_type(p [0x12]));
	WORD speed = len > 0x21 ? *( WORD const * ) (p + 0x20) : 0;
	if (!speed) speed = *( WORD const * ) (p + 0x15);
	if (speed > m->speed_mts) m->speed_mts = speed;
}

static BYTE const *smbios_next(BYTE const *p, BYTE const *end) {
	BYTE const *q = p + p [1];
	while (q + 1 < end && (q [0] || q [1])) q++;
	return q + 2;
}

static void smbios_tables(BYTE const *p, BYTE const *end, TmPerfMem *m) {
	for (; p + 4 < end && p [0] != 127; p = smbios_next(p, end))
		if (p [0] == 17) smbios_memory_device(p, m);
}

static void smbios_walk(TmPerfMem *m) {
	UINT  n   = GetSystemFirmwareTable('RSMB', 0, NULL, 0);
	BYTE *buf = n > 8 ? malloc(n) : NULL;
	if (!buf) return;
	if (GetSystemFirmwareTable('RSMB', 0, buf, n) == n) smbios_tables(buf + 8, buf + n, m);
	free(buf);
}

void tm_info_memory(TmPerfMem *m) {
	m->slots_used = m->slots_total = m->speed_mts = 0;
	smbios_walk(m);
	ULONGLONG      kb = 0;
	MEMORYSTATUSEX ms = {.dwLength = sizeof(ms)};
	if (!GetPhysicallyInstalledSystemMemory(&kb) || !GlobalMemoryStatusEx(&ms)) return;
	m->installed_gb = ( double ) kb / (1024.0 * 1024.0);
	double total    = ( double ) ms.ullTotalPhys;
	m->reserved_mb  = (( double ) kb * 1024.0 - total) / (1024.0 * 1024.0);
}

typedef struct VolPart {
	uint64_t offset;
	char     letter;
} VolPart;

typedef struct DiskVols {
	VolPart parts [26];
	int     n;
	double  formatted_gb;
	bool    system, pagefile;
} DiskVols;

static bool volume_extent(wchar_t const *vol, int *disk, uint64_t *off) {
	wchar_t path [MAX_PATH];
	swprintf(path, MAX_PATH, L"%ls", vol);
	size_t len = wcslen(path);
	if (len && path [len - 1] == L'\\') path [len - 1] = 0;
	HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE) return false;
	VOLUME_DISK_EXTENTS ext = {0};
	DWORD               ret = 0;
	bool ok = DeviceIoControl(h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, NULL, 0, &ext, sizeof(ext), &ret, NULL)
	       && ext.NumberOfDiskExtents > 0;
	CloseHandle(h);
	if (ok) *disk = ( int ) ext.Extents [0].DiskNumber, *off = ( uint64_t ) ext.Extents [0].StartingOffset.QuadPart;
	return ok;
}

static char volume_letter(wchar_t const *vol) {
	wchar_t names [512] = {0};
	DWORD   n           = 0;
	if (!GetVolumePathNamesForVolumeNameW(vol, names, 512, &n)) return 0;
	for (wchar_t const *p = names; *p; p += wcslen(p) + 1)
		if (p [1] == L':' && p [2] == L'\\' && p [3] == 0) return ( char ) towupper(p [0]);
	return 0;
}

static bool pagefile_on(char letter) {
	static wchar_t files [1024];
	static DWORD   loaded;
	if (!loaded) {
		DWORD n = sizeof(files) - 4;
		loaded  = 1;
		RegGetValueW(
		  HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management",
		  L"ExistingPageFiles", RRF_RT_REG_MULTI_SZ, NULL, files, &n
		);
	}
	for (wchar_t const *p = files; *p; p += wcslen(p) + 1) {
		wchar_t const *c = wcschr(p, L':');
		if (c && c > p && towupper(c [-1]) == ( wchar_t ) letter) return true;
	}
	return false;
}

static void add_volume(DiskVols *dv, wchar_t const *vol, uint64_t off) {
	ULARGE_INTEGER total = {0};
	if (GetDiskFreeSpaceExW(vol, NULL, &total, NULL))
		dv->formatted_gb += ( double ) total.QuadPart / (1024.0 * 1024.0 * 1024.0);
	char letter = volume_letter(vol);
	if (!letter || dv->n >= 26) return;
	wchar_t sys [MAX_PATH] = {0};
	GetSystemWindowsDirectoryW(sys, MAX_PATH);
	dv->system          = dv->system || towupper(sys [0]) == ( wchar_t ) letter;
	dv->pagefile        = dv->pagefile || pagefile_on(letter);
	dv->parts [dv->n++] = (VolPart) {off, letter};
}

static int cmp_part(void const *a, void const *b) {
	uint64_t x = (( VolPart const * ) a)->offset, y = (( VolPart const * ) b)->offset;
	return x < y ? -1 : x > y;
}

static void collect_disk_volumes(int disk, DiskVols *dv) {
	wchar_t vol [MAX_PATH];
	HANDLE  f = FindFirstVolumeW(vol, MAX_PATH);
	if (f == INVALID_HANDLE_VALUE) return;
	do {
		int      d   = -1;
		uint64_t off = 0;
		if (volume_extent(vol, &d, &off) && d == disk) add_volume(dv, vol, off);
	}
	while (FindNextVolumeW(f, vol, MAX_PATH));
	FindVolumeClose(f);
	qsort(dv->parts, ( size_t ) dv->n, sizeof(dv->parts [0]), cmp_part);
}

void tm_info_disk(int disk, TmPerfDisk *d) {
	DiskVols dv = {0};
	collect_disk_volumes(disk, &dv);
	int k = 0;
	for (int i = 0; i < dv.n && k + 4 < ( int ) sizeof(d->letters); i++)
		k += snprintf(d->letters + k, sizeof(d->letters) - ( size_t ) k, i ? " %c:" : "%c:", dv.parts [i].letter);
	d->letters [k]  = 0;
	d->formatted_gb = dv.formatted_gb;
	d->system_disk  = dv.system;
	d->pagefile     = dv.pagefile;
}

static void sockaddr_text(SOCKET_ADDRESS const *sa, char *out, int cap) {
	wchar_t   buf [96] = {0};
	ULONG     n        = 96;
	SOCKADDR *s        = sa->lpSockaddr;
	if (s->sa_family == AF_INET) RtlIpv4AddressToStringExW(&(( SOCKADDR_IN * ) s)->sin_addr, 0, buf, &n);
	else
		RtlIpv6AddressToStringExW(
		  &(( SOCKADDR_IN6 * ) s)->sin6_addr, (( SOCKADDR_IN6 * ) s)->sin6_scope_id, 0, buf, &n
		);
	w2u(buf, out, cap);
}

static void adapter_addresses(IP_ADAPTER_ADDRESSES const *a, TmPerfNic *n) {
	snprintf(n->ipv4, sizeof(n->ipv4), "-");
	snprintf(n->ipv6, sizeof(n->ipv6), "-");
	bool v4 = false, v6 = false;
	for (IP_ADAPTER_UNICAST_ADDRESS const *u = a->FirstUnicastAddress; u; u = u->Next) {
		int fam = u->Address.lpSockaddr->sa_family;
		if (fam == AF_INET && !v4) sockaddr_text(&u->Address, n->ipv4, sizeof(n->ipv4)), v4 = true;
		if (fam == AF_INET6 && !v6) sockaddr_text(&u->Address, n->ipv6, sizeof(n->ipv6)), v6 = true;
	}
	w2u(a->DnsSuffix, n->dns, sizeof(n->dns));
}

static IP_ADAPTER_ADDRESSES *g_addrs;

void                         tm_info_nic_begin(void) {
	free(g_addrs);
	g_addrs   = NULL;
	ULONG len = 32768;
	for (int i = 0; i < 3; i++) {
		g_addrs = malloc(len);
		if (!g_addrs) return;
		ULONG r = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST, NULL, g_addrs, &len);
		if (r == NO_ERROR) return;
		free(g_addrs);
		g_addrs = NULL;
		if (r != ERROR_BUFFER_OVERFLOW) return;
	}
}

static char const *phy_name(DOT11_PHY_TYPE t) {
	static char const *const names [] = {
	  [4]  = "802.11a",
	  [5]  = "802.11b",
	  [6]  = "802.11g",
	  [7]  = "802.11n",
	  [8]  = "802.11ac",
	  [10] = "802.11ax",
	  [11] = "802.11be",
	};
	unsigned v = ( unsigned ) t;
	return v < sizeof(names) / sizeof(names [0]) && names [v] ? names [v] : "802.11";
}

static void wlan_info(GUID const *guid, TmPerfNic *n) {
	static HANDLE wl;
	DWORD         ver = 0;
	if (!wl && WlanOpenHandle(2, NULL, &ver, &wl) != ERROR_SUCCESS) return;
	WLAN_CONNECTION_ATTRIBUTES *ca = NULL;
	DWORD                       sz = 0;
	if (WlanQueryInterface(wl, guid, wlan_intf_opcode_current_connection, NULL, &sz, ( void ** ) &ca, NULL)
	    != ERROR_SUCCESS)
		return;
	DOT11_SSID const *s   = &ca->wlanAssociationAttributes.dot11Ssid;
	int               len = s->uSSIDLength < sizeof(n->ssid) - 1 ? ( int ) s->uSSIDLength : ( int ) sizeof(n->ssid) - 1;
	memcpy(n->ssid, s->ucSSID, ( size_t ) len);
	n->ssid [len] = 0;
	snprintf(n->conn_type, sizeof(n->conn_type), "%s", phy_name(ca->wlanAssociationAttributes.dot11PhyType));
	n->signal = ( int ) ca->wlanAssociationAttributes.wlanSignalQuality;
	WlanFreeMemory(ca);
}

void tm_info_nic(uint64_t luid, TmPerfNic *n) {
	snprintf(n->conn_type, sizeof(n->conn_type), n->wifi ? "802.11" : "Ethernet");
	n->ssid [0] = 0;
	for (IP_ADAPTER_ADDRESSES const *a = g_addrs; a; a = a->Next) {
		if (a->Luid.Value != luid) continue;
		adapter_addresses(a, n);
		break;
	}
	GUID guid;
	if (n->wifi && ConvertInterfaceLuidToGuid(&(NET_LUID) {.Value = luid}, &guid) == NO_ERROR) wlan_info(&guid, n);
}
