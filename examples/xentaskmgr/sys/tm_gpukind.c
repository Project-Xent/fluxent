#include <windows.h>

#include "tm_app.h"

#include <stdbool.h>

typedef struct DxcAdapter DxcAdapter;

typedef struct DxcAdapterVtbl {
	HRESULT(STDMETHODCALLTYPE *QueryInterface)(DxcAdapter *, REFIID, void **);
	ULONG(STDMETHODCALLTYPE *AddRef)(DxcAdapter *);
	ULONG(STDMETHODCALLTYPE *Release)(DxcAdapter *);
	bool(STDMETHODCALLTYPE *IsValid)(DxcAdapter *);
	bool(STDMETHODCALLTYPE *IsAttributeSupported)(DxcAdapter *, GUID const *);
	bool(STDMETHODCALLTYPE *IsPropertySupported)(DxcAdapter *, UINT32);
	HRESULT(STDMETHODCALLTYPE *GetProperty)(DxcAdapter *, UINT32, size_t, void *);
} DxcAdapterVtbl;

struct DxcAdapter {
	DxcAdapterVtbl const *v;
};

typedef struct DxcList DxcList;

typedef struct DxcListVtbl {
	HRESULT(STDMETHODCALLTYPE *QueryInterface)(DxcList *, REFIID, void **);
	ULONG(STDMETHODCALLTYPE *AddRef)(DxcList *);
	ULONG(STDMETHODCALLTYPE *Release)(DxcList *);
	HRESULT(STDMETHODCALLTYPE *GetAdapter)(DxcList *, UINT32, REFIID, void **);
	UINT32(STDMETHODCALLTYPE *GetAdapterCount)(DxcList *);
} DxcListVtbl;

struct DxcList {
	DxcListVtbl const *v;
};

typedef struct DxcFactory DxcFactory;

typedef struct DxcFactoryVtbl {
	HRESULT(STDMETHODCALLTYPE *QueryInterface)(DxcFactory *, REFIID, void **);
	ULONG(STDMETHODCALLTYPE *AddRef)(DxcFactory *);
	ULONG(STDMETHODCALLTYPE *Release)(DxcFactory *);
	HRESULT(STDMETHODCALLTYPE *CreateAdapterList)(DxcFactory *, UINT32, GUID const *, REFIID, void **);
	HRESULT(STDMETHODCALLTYPE *GetAdapterByLuid)(DxcFactory *, LUID const *, REFIID, void **);
} DxcFactoryVtbl;

struct DxcFactory {
	DxcFactoryVtbl const *v;
};

typedef struct FeatureConfig {
	ULONG id;
	ULONG bits;
	ULONG payload;
} FeatureConfig;

typedef HRESULT(WINAPI *CreateFactoryFn)(REFIID, void **);
typedef LONG(NTAPI *QueryFeatureFn)(ULONG, ULONG, ULONGLONG *, FeatureConfig *);

static GUID const k_iid_factory = {
  0x78ee5945, 0xc36e, 0x4b13, {0xa6, 0x69, 0x00, 0x5d, 0xd1, 0x1c, 0x0f, 0x06}
};
static GUID const k_iid_adapter = {
  0xf0db4c7f, 0xfe5a, 0x42a2, {0xbd, 0x62, 0xf2, 0xa6, 0xcf, 0x6f, 0xc8, 0x3e}
};
static GUID const k_iid_list = {
  0x526c7776, 0x40e9, 0x459b, {0xb7, 0x11, 0xf3, 0x2a, 0xd7, 0x6d, 0xfc, 0x28}
};
static GUID const k_attr_compute = {
  0x248e2800, 0xa793, 0x4724, {0xab, 0xaa, 0x23, 0xa6, 0xde, 0x1b, 0xe0, 0x90}
};
static GUID const k_hw_npu = {
  0xd46140c4, 0xadd7, 0x451b, {0x9e, 0x56, 0x06, 0xfe, 0x8c, 0x3b, 0x58, 0xed}
};
static GUID const k_hw_compute = {
  0xe0b195da, 0x58ef, 0x4a22, {0x90, 0xf1, 0x1f, 0x28, 0x16, 0x9c, 0xab, 0x8d}
};
static GUID const k_hw_media = {
  0x66bdb96a, 0x050b, 0x44c7, {0xa4, 0xfd, 0xd1, 0x44, 0xce, 0x0a, 0xb4, 0x43}
};

typedef struct KindEntry {
	LUID luid;
	int  kind;
} KindEntry;

static DxcFactory *g_factory;
static bool        g_factory_tried;
static KindEntry   g_kinds [16];
static int         g_nkinds;

static DxcFactory *factory(void) {
	if (g_factory_tried) return g_factory;
	g_factory_tried     = true;
	HMODULE         dll = LoadLibraryExW(L"dxcore.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
	CreateFactoryFn create
	  = dll ? ( CreateFactoryFn ) ( void * ) GetProcAddress(dll, "DXCoreCreateAdapterFactory") : NULL;
	if (create && FAILED(create(&k_iid_factory, ( void ** ) &g_factory))) g_factory = NULL;
	return g_factory;
}

static int query_kind(LUID luid) {
	DxcFactory *f = factory();
	DxcAdapter *a = NULL;
	if (!f || FAILED(f->v->GetAdapterByLuid(f, &luid, &k_iid_adapter, ( void ** ) &a)) || !a) return TM_GPU_KIND_GPU;
	int kind = TM_GPU_KIND_GPU;
	if (a->v->IsAttributeSupported(a, &k_hw_npu) || a->v->IsAttributeSupported(a, &k_hw_compute))
		kind = TM_GPU_KIND_NPU;
	else if (a->v->IsAttributeSupported(a, &k_hw_media)) kind = TM_GPU_KIND_MEDIA;
	a->v->Release(a);
	return kind;
}

int tm_gpu_adapter_kind(LUID luid) {
	for (int i = 0; i < g_nkinds; i++)
		if (g_kinds [i].luid.LowPart == luid.LowPart && g_kinds [i].luid.HighPart == luid.HighPart)
			return g_kinds [i].kind;
	int kind = query_kind(luid);
	if (g_nkinds < ( int ) (sizeof(g_kinds) / sizeof(g_kinds [0]))) g_kinds [g_nkinds++] = (KindEntry) {luid, kind};
	return kind;
}

static LUID g_order [16];
static int  g_norder = -1;

static void load_order(void) {
	DxcFactory *f = factory();
	DxcList    *l = NULL;
	g_norder      = 0;
	if (!f || FAILED(f->v->CreateAdapterList(f, 1, &k_attr_compute, &k_iid_list, ( void ** ) &l)) || !l) return;
	UINT32 n = l->v->GetAdapterCount(l);
	for (UINT32 i = 0; i < n && g_norder < 16; i++) {
		DxcAdapter *a = NULL;
		if (FAILED(l->v->GetAdapter(l, i, &k_iid_adapter, ( void ** ) &a)) || !a) continue;
		if (SUCCEEDED(a->v->GetProperty(a, 0, sizeof(LUID), &g_order [g_norder]))) g_norder++;
		a->v->Release(a);
	}
	l->v->Release(l);
}

int tm_gpu_order(LUID luid) {
	if (g_norder < 0) load_order();
	for (int i = 0; i < g_norder; i++)
		if (g_order [i].LowPart == luid.LowPart && g_order [i].HighPart == luid.HighPart) return i;
	return 16;
}

bool tm_gpu_power_split(void) {
	static int cached = -1;
	if (cached >= 0) return cached != 0;
	QueryFeatureFn q
	  = ( QueryFeatureFn ) ( void * ) GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlQueryFeatureConfiguration");
	ULONGLONG     stamp = 0;
	// taskmgr gates its GPU+NPU power-usage term on this WIL feature id; EnabledState 2 means enabled
	FeatureConfig cfg   = {0};
	cached              = q && q(0x3653e78, 1, &stamp, &cfg) == 0 && ((cfg.bits >> 4) & 3) == 2;
	return cached != 0;
}
