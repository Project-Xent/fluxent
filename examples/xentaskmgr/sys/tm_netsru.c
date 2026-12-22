#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <objbase.h>

#include "tm_app.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

typedef struct SruVal {
	uint16_t id;
	uint16_t pad [3];
	uint64_t a;
	uint64_t b;
} SruVal;

typedef struct SruRec {
	uint8_t  head [0x28];
	void    *owner;
	uint16_t nval;
	uint16_t pad [3];
	SruVal  *vals;
} SruRec;

typedef struct SruSet {
	uint32_t count;
	uint32_t pad;
	SruRec  *recs;
} SruSet;

typedef HRESULT(WINAPI *SruCallback)(void *ctx, SruSet *set);
typedef HRESULT(WINAPI *SruRegisterFn)(DWORD, SYSTEMTIME const *, DWORD, void *, SruCallback, void **, void **);

typedef struct NetBytes {
	uint32_t pid;
	uint64_t bytes;
} NetBytes;

static CRITICAL_SECTION g_lock;
static NetBytes         g_cum [TM_MAX_PROC_ROWS];
static int              g_ncum;
static uint64_t         g_total_acc;
static uint64_t         g_total;
static int              g_kinds;
static bool             g_fresh;
static bool             g_admin;
static bool             g_started;

static uint64_t         wrap_add(uint64_t acc, uint64_t v) { return acc + v >= v ? acc + v : 0; }

static uint64_t         clip_add(uint64_t acc, uint64_t v, uint64_t overflow) {
	uint64_t s = acc + (v > INT64_MAX ? ( uint64_t ) INT64_MAX : v);
	return s > INT64_MAX ? overflow : s;
}

static uint64_t rec_bytes(SruRec const *r, uint32_t *pid) {
	uint64_t bytes = 0;
	for (uint16_t v = 0; v < r->nval; v++) {
		SruVal const *x  = &r->vals [v];
		bool          io = x->id == 3 || x->id == 4;
		bytes            = io ? wrap_add(bytes, x->a) : bytes;
		if (x->id == 6) *pid = ( uint32_t ) x->a;
	}
	return bytes;
}

static void credit_pid(uint32_t pid, uint64_t bytes) {
	for (int i = 0; i < g_ncum; i++)
		if (g_cum [i].pid == pid) {
			g_cum [i].bytes = clip_add(g_cum [i].bytes, bytes, 1);
			return;
		}
}

static uint64_t credit_set(SruSet const *set) {
	uint64_t unowned = 0;
	for (uint32_t i = 0; i < set->count; i++) {
		uint32_t pid   = 0;
		uint64_t bytes = rec_bytes(&set->recs [i], &pid);
		bool     owned = set->recs [i].owner != 0;
		unowned        = owned ? unowned : wrap_add(unowned, bytes);
		if (owned && bytes) credit_pid(pid, bytes);
	}
	return unowned;
}

static HRESULT WINAPI on_stats(void *ctx, SruSet *set) {
	( void ) ctx;
	if (!set) return S_OK;
	EnterCriticalSection(&g_lock);
	uint64_t unowned = credit_set(set);
	if (unowned) g_total_acc = clip_add(g_total_acc, unowned, INT64_MAX);
	g_kinds |= g_admin ? 3 : 1;
	if (g_kinds == 3) {
		g_fresh = true;
		g_kinds = 0;
	}
	LeaveCriticalSection(&g_lock);
	return S_OK;
}

static bool is_admin(void) {
	SID_IDENTIFIER_AUTHORITY nt  = SECURITY_NT_AUTHORITY;
	PSID                     sid = NULL;
	BOOL                     yes = FALSE;
	if (!AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &sid))
		return false;
	if (!CheckTokenMembership(NULL, sid, &yes)) yes = FALSE;
	FreeSid(sid);
	return yes;
}

static void start_once(void) {
	if (g_started) return;
	g_started = true;
	g_admin   = is_admin();
	InitializeCriticalSection(&g_lock);
	CoInitializeEx(NULL, COINIT_MULTITHREADED);
	HMODULE mod = LoadLibraryExW(L"srumapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!mod) return;
	SruRegisterFn reg = ( SruRegisterFn ) ( void * ) GetProcAddress(mod, "SruRegisterRealTimeStats");
	if (!reg) return;
	SYSTEMTIME st;
	GetSystemTime(&st);
	void *a = NULL, *b = NULL;
	reg(0, &st, g_admin ? 2 : 1, NULL, on_stats, &a, &b);
}

static uint64_t cum_of(NetBytes const *cum, int n, uint32_t pid) {
	for (int i = 0; i < n; i++)
		if (cum [i].pid == pid) return cum [i].bytes;
	return 0;
}

bool tm_net_take(TmSnapshot *out) {
	static NetBytes next [TM_MAX_PROC_ROWS];
	start_once();
	EnterCriticalSection(&g_lock);
	bool fresh = g_fresh;
	g_fresh    = false;
	if (fresh) {
		g_total     = g_total_acc / tm_interval_secs();
		g_total_acc = 0;
	}
	for (int i = 0; i < out->nproc; i++) {
		next [i]             = (NetBytes) {out->procs [i].pid, cum_of(g_cum, g_ncum, out->procs [i].pid)};
		out->procs [i].d_net = next [i].bytes;
	}
	memcpy(g_cum, next, ( size_t ) out->nproc * sizeof(next [0]));
	g_ncum = out->nproc;
	LeaveCriticalSection(&g_lock);
	return fresh;
}

uint64_t tm_net_total(void) { return g_total; }

enum
{
	MAX_LINKS   = 0x200,
	IF_PPP      = 23,
	IF_LOOPBACK = 24,
	IF_SLIP     = 28,
	IF_VIRTUAL  = 53,
	IF_TUNNEL   = 131,
	OID_SPEED   = 0x00010107,
};

typedef ULONG(WINAPI *NsiAllFn)(
  ULONG, void const *, ULONG, void const *, ULONG, void *, ULONG, void *, ULONG, void *, ULONG
);
typedef LONG(NTAPI *NtOpenFileFn)(HANDLE *, ACCESS_MASK, void *, void *, ULONG, ULONG);

typedef struct NtName {
	USHORT len;
	USHORT max;
	WCHAR *buf;
} NtName;

typedef struct NtAttrs {
	ULONG   len;
	HANDLE  root;
	NtName *name;
	ULONG   attrs;
	void   *sd;
	void   *qos;
} NtAttrs;

typedef struct Link {
	uint64_t luid;
	ULONG    index;
	uint64_t speed;
} Link;

static uint8_t const k_ndis_module [24] = {
  0x18, 0, 0, 0, 1, 0, 0, 0, 0x11, 0x4a, 0x00, 0xeb, 0x1a, 0x9b, 0xd4, 0x11, 0x91, 0x23, 0x00, 0x50, 0x04, 0x77, 0x59,
  0xbc};
static uint32_t const k_oids [15] = {
  0x00010107, 0x80010104, 0x80010114, 0x00020101, 0x00020102, 0x00020103, 0x00020104, 0x80020208, 0x80020201,
  0x80020207, 0x80ffffff, 0x80020213, 0x80020214, 0x80020215, 0x80010202};
static Link g_links [MAX_LINKS];
static int  g_nlinks;

static bool nsi_hidden(NET_LUID const *luid) {
	static NsiAllFn fn;
	static bool     tried;
	if (!tried) {
		tried     = true;
		HMODULE m = LoadLibraryExW(L"nsi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
		fn        = m ? ( NsiAllFn ) ( void * ) GetProcAddress(m, "NsiGetAllParameters") : NULL;
	}
	uint8_t rw [0x444] = {0};
	if (!fn || fn(1, k_ndis_module, 0, luid, 8, rw, sizeof(rw), NULL, 0, NULL, 0) != 0) return false;
	uint32_t v;
	memcpy(&v, rw + 0x440, sizeof(v));
	return v == 1;
}

static bool listed(IP_ADAPTER_ADDRESSES const *a) {
	ULONG t = a->IfType;
	if (a->IfIndex == ( ULONG ) -1 || t == IF_PPP || t == IF_LOOPBACK || t == IF_VIRTUAL || t == IF_TUNNEL)
		return false;
	if (nsi_hidden(&a->Luid)) return false;
	MIB_IF_ROW2 row = {.InterfaceIndex = a->IfIndex};
	return GetIfEntry2(&row) == NO_ERROR && row.AdminStatus == NET_IF_ADMIN_STATUS_UP;
}

static uint64_t parse_speed(uint8_t const *buf, DWORD got) {
	uint64_t speed = 0;
	for (DWORD off = 0; off + 8 <= got;) {
		uint32_t oid, len;
		memcpy(&oid, buf + off, sizeof(oid));
		memcpy(&len, buf + off + 4, sizeof(len));
		if (len > got - off - 8) break;
		if ((oid & 0x7fffffffu) == OID_SPEED && len >= 4) {
			uint32_t v;
			memcpy(&v, buf + off + 8, sizeof(v));
			speed = ( uint64_t ) v * 100u;
		}
		off += 8 + len;
	}
	return speed;
}

static HANDLE open_adapter(GUID const *guid) {
	static NtOpenFileFn fn;
	if (!fn) fn = ( NtOpenFileFn ) ( void * ) GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtOpenFile");
	WCHAR path [64] = L"\\Device\\";
	if (!fn || !StringFromGUID2(guid, path + 8, 56)) return NULL;
	NtName   name  = {( USHORT ) (wcslen(path) * sizeof(WCHAR)), ( USHORT ) sizeof(path), path};
	NtAttrs  attrs = {sizeof(attrs), NULL, &name, 0x40, NULL, NULL};
	uint64_t io [2];
	HANDLE   h = NULL;
	return fn(&h, 0x12019f, &attrs, io, 7, 0x20) >= 0 ? h : NULL;
}

static bool query_speed(MIB_IF_ROW2 const *row, uint64_t *out) {
	if (row->Type == IF_PPP || row->Type == IF_SLIP) return false;
	HANDLE h = open_adapter(&row->InterfaceGuid);
	if (!h) return false;
	uint8_t buf [0x2d0];
	DWORD   got = 0;
	BOOL    ok  = DeviceIoControl(h, 0x17003e, ( void * ) k_oids, sizeof(k_oids), buf, sizeof(buf), &got, NULL);
	CloseHandle(h);
	if (ok) *out = parse_speed(buf, got);
	return ok;
}

static bool usable_link(MIB_IF_ROW2 const *r) {
	uint8_t flags = *( uint8_t const * ) &r->InterfaceAndOperStatusFlags;
	return (flags & 0x34) == 0x04
	    && r->OperStatus == IfOperStatusUp
	    && r->AdminStatus == NET_IF_ADMIN_STATUS_UP
	    && r->MediaConnectState == MediaConnectStateConnected;
}

static uint64_t link_bytes(MIB_IF_ROW2 const *r, uint64_t speed) {
	uint64_t rx = r->ReceiveLinkSpeed >> 3, tx = speed >> 3, sum = rx + tx;
	switch (r->DirectionType) {
	case NET_IF_DIRECTION_SENDRECEIVE : return (sum >= tx ? sum : UINT64_MAX) >> 1;
	case NET_IF_DIRECTION_SENDONLY    : return tx;
	case NET_IF_DIRECTION_RECEIVEONLY : return rx;
	default                           : return 0;
	}
}

static IP_ADAPTER_ADDRESSES *adapters(void) {
	ULONG                 size = 16384;
	IP_ADAPTER_ADDRESSES *aa   = NULL;
	for (int tries = 0; tries < 4; tries++) {
		free(aa);
		aa      = malloc(size);
		ULONG r = aa ? GetAdaptersAddresses(AF_UNSPEC, 0, NULL, aa, &size) : ERROR_NOT_ENOUGH_MEMORY;
		if (r == NO_ERROR) return aa;
		if (r != ERROR_BUFFER_OVERFLOW) break;
	}
	free(aa);
	return NULL;
}

static IP_ADAPTER_ADDRESSES const *find_adapter(IP_ADAPTER_ADDRESSES const *aa, uint64_t luid) {
	for (; aa; aa = aa->Next)
		if (aa->Luid.Value == luid) return aa;
	return NULL;
}

static bool known_link(Link const *links, int n, uint64_t luid) {
	for (int i = 0; i < n; i++)
		if (links [i].luid == luid) return true;
	return false;
}

static void refresh_links(IP_ADAPTER_ADDRESSES const *aa) {
	static Link next [MAX_LINKS];
	int         n = 0;
	for (int i = 0; i < g_nlinks; i++) {
		IP_ADAPTER_ADDRESSES const *a = find_adapter(aa, g_links [i].luid);
		if (a && listed(a)) next [n++] = g_links [i];
	}
	for (IP_ADAPTER_ADDRESSES const *a = aa; a && n < MAX_LINKS; a = a->Next)
		if (!known_link(next, n, a->Luid.Value) && listed(a)) next [n++] = (Link) {a->Luid.Value, a->IfIndex, 0};
	memcpy(g_links, next, ( size_t ) n * sizeof(next [0]));
	g_nlinks = n;
}

double tm_net_capacity(void) {
	IP_ADAPTER_ADDRESSES *aa = adapters();
	if (!aa) return 0.0;
	refresh_links(aa);
	free(aa);
	uint64_t cap = 0;
	for (int i = 0; i < g_nlinks; i++) {
		MIB_IF_ROW2 row = {.InterfaceIndex = g_links [i].index};
		if (GetIfEntry2(&row) != NO_ERROR) continue;
		query_speed(&row, &g_links [i].speed);
		if (usable_link(&row)) cap = link_bytes(&row, g_links [i].speed);
	}
	return ( double ) (cap > INT64_MAX ? ( uint64_t ) INT64_MAX : cap);
}
