#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include <windows.h>
#include <cd2d.h>
#include <wincodec.h>

#include "render/flux_image.h"
#include "render/flux_image_decode.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum
{
	IMAGE_PENDING,
	IMAGE_SIZED,
	IMAGE_READY,
	IMAGE_FAILED,
};

#define IMAGE_GPU_MAX_BYTES (64u * 1024u * 1024u)
#define IMAGE_GPU_MAX_COUNT 128u

struct FluxImage {
	char *source;
	LONG volatile state;
	float             w;
	float             h;
	FluxImagePixels   px;
	double            duration;
	void             *device;
	ID2D1Bitmap1    **bitmaps;
	ID2D1SvgDocument *svg;
	uint64_t          last_tick;
	size_t            gpu_bytes;
	bool              gpu_resident;
	bool              is_memory;
	bool              retired;
	uint8_t          *mem_bgra;
	uint32_t          mem_w;
	uint32_t          mem_h;
	uint32_t          mem_gen;
	uint32_t          bmp_gen;
};

static SRWLOCK             g_lock = SRWLOCK_INIT;
static FluxImage         **g_images;
static int                 g_count;
static int                 g_cap;
static IWICImagingFactory *g_wic;
static uint64_t            g_gpu_tick;
static size_t              g_gpu_bytes;
static uint32_t            g_gpu_count;
static SRWLOCK             g_wake_lock = SRWLOCK_INIT;
static void                (*g_wake)(void *ctx);
static void               *g_wake_ctx;

static LONG                image_state(FluxImage const *im) {
	return InterlockedCompareExchange(( LONG volatile * ) &im->state, 0, 0);
}

static void image_wake(void) {
	AcquireSRWLockShared(&g_wake_lock);
	if (g_wake) g_wake(g_wake_ctx);
	ReleaseSRWLockShared(&g_wake_lock);
}

void flux_image_onwake(void (*fn)(void *ctx), void *ctx) {
	AcquireSRWLockExclusive(&g_wake_lock);
	g_wake     = fn;
	g_wake_ctx = ctx;
	ReleaseSRWLockExclusive(&g_wake_lock);
}

static void image_load(FluxImage *im, IWICImagingFactory *wic, wchar_t const *path) {
	if (flux_image_probe(wic, path, &im->w, &im->h)) {
		InterlockedExchange(&im->state, IMAGE_SIZED);
		image_wake();
	}
	FluxImagePixels px;
	bool            ok = flux_image_decode(wic, path, &px);
	if (ok) {
		im->px = px;
		im->w  = px.w;
		im->h  = px.h;
		for (int i = 0; i < px.nframe; i++) im->duration += px.frames [i].delay;
	}
	InterlockedExchange(&im->state, ok ? IMAGE_READY : IMAGE_FAILED);
	image_wake();
}

static IWICImagingFactory *image_acquire_wic(void) {
	AcquireSRWLockExclusive(&g_lock);
	if (!g_wic)
		CoCreateInstance(
		  &CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, ( void ** ) &g_wic
		);
	IWICImagingFactory *wic = g_wic;
	if (wic) IWICImagingFactory_AddRef(wic);
	ReleaseSRWLockExclusive(&g_lock);
	return wic;
}

static void CALLBACK image_work(PTP_CALLBACK_INSTANCE instance, void *ctx) {
	( void ) instance;
	FluxImage          *im  = ( FluxImage * ) ctx;
	HRESULT             co  = CoInitializeEx(NULL, COINIT_MULTITHREADED);
	IWICImagingFactory *wic = SUCCEEDED(co) ? image_acquire_wic() : NULL;
	wchar_t             path [MAX_PATH * 2];
	bool                ok = wic && MultiByteToWideChar(CP_UTF8, 0, im->source, -1, path, MAX_PATH * 2) > 0;
	if (ok) image_load(im, wic, path);
	else {
		InterlockedExchange(&im->state, IMAGE_FAILED);
		image_wake();
	}
	if (wic) IWICImagingFactory_Release(wic);
	if (SUCCEEDED(co)) CoUninitialize();
}

static uint32_t pack_premul_bgra(uint8_t const *s, FluxPixelFormat fmt) {
	uint32_t r = fmt == FLUX_PIXEL_RGBA8 || fmt == FLUX_PIXEL_RGBA8_PREMUL ? s [0] : s [2];
	uint32_t g = s [1];
	uint32_t b = fmt == FLUX_PIXEL_RGBA8 || fmt == FLUX_PIXEL_RGBA8_PREMUL ? s [2] : s [0];
	uint32_t a = s [3];
	if ((fmt == FLUX_PIXEL_BGRA8 || fmt == FLUX_PIXEL_RGBA8) && a < 255u) {
		r = (r * a + 127u) / 255u;
		g = (g * a + 127u) / 255u;
		b = (b * a + 127u) / 255u;
	}
	return b | (g << 8u) | (r << 16u) | (a << 24u);
}

static void convert_pixels_row(uint32_t *dst, uint8_t const *src, uint32_t w, FluxPixelFormat fmt) {
	for (uint32_t x = 0u; x < w; x++) dst [x] = pack_premul_bgra(src + ( size_t ) x * 4u, fmt);
}

static uint8_t *convert_pixels_bgra(void const *pixels, uint32_t w, uint32_t h, uint32_t stride, FluxPixelFormat fmt) {
	if (!pixels || w == 0u || h == 0u || ( unsigned ) fmt > FLUX_PIXEL_RGBA8_PREMUL) return NULL;
	if (w > UINT32_MAX / 4u || ( size_t ) w * 4u > SIZE_MAX / ( size_t ) h) return NULL;
	uint32_t min_stride = w * 4u;
	if (stride == 0u) stride = min_stride;
	if (stride < min_stride) return NULL;
	uint8_t *out = ( uint8_t * ) malloc(( size_t ) min_stride * ( size_t ) h);
	if (!out) return NULL;
	for (uint32_t y = 0u; y < h; y++)
		convert_pixels_row(
		  ( uint32_t * ) (out + ( size_t ) y * min_stride), ( uint8_t const * ) pixels + ( size_t ) y * stride, w, fmt
		);
	return out;
}

static FluxImage *image_find_locked(char const *source) {
	for (int i = 0; i < g_count; i++)
		if (g_images [i]->source && strcmp(g_images [i]->source, source) == 0) return g_images [i];
	return NULL;
}

static FluxImage *image_alloc_slot(char const *source) {
	for (int i = 0; i < g_count; i++) {
		FluxImage *im = g_images [i];
		if (!im->retired) continue;
		char *dup = _strdup(source);
		if (!dup) return NULL;
		memset(im, 0, sizeof(*im));
		im->source = dup;
		return im;
	}
	if (g_count == g_cap) {
		int         cap  = g_cap ? g_cap * 2 : 32;
		FluxImage **next = ( FluxImage ** ) realloc(g_images, sizeof(*next) * ( size_t ) cap);
		if (!next) return NULL;
		g_images = next;
		g_cap    = cap;
	}
	FluxImage *im = ( FluxImage * ) calloc(1, sizeof(*im));
	if (!im || !(im->source = _strdup(source))) {
		free(im);
		return NULL;
	}
	g_images [g_count++] = im;
	return im;
}

static FluxImage *image_add(char const *source) {
	FluxImage *im = image_alloc_slot(source);
	if (!im) return NULL;
	if (!TrySubmitThreadpoolCallback(image_work, im, NULL)) im->state = IMAGE_FAILED;
	return im;
}

FluxImage *flux_image_get(char const *source) {
	if (!source || !source [0]) return NULL;
	AcquireSRWLockExclusive(&g_lock);
	FluxImage *found = image_find_locked(source);
	if (!found && strncmp(source, "mem://", 6) != 0) found = image_add(source);
	ReleaseSRWLockExclusive(&g_lock);
	return found;
}

FluxImage *flux_image_createmem(
  char const *source, void const *pixels, uint32_t width, uint32_t height, uint32_t stride, FluxPixelFormat format
) {
	if (!source || !source [0]) return NULL;
	uint8_t *bgra = convert_pixels_bgra(pixels, width, height, stride, format);
	if (!bgra) return NULL;
	AcquireSRWLockExclusive(&g_lock);
	FluxImage *im = image_alloc_slot(source);
	if (!im) {
		ReleaseSRWLockExclusive(&g_lock);
		free(bgra);
		return NULL;
	}
	im->is_memory = true;
	im->mem_bgra  = bgra;
	im->mem_w     = width;
	im->mem_h     = height;
	im->mem_gen   = 1u;
	im->w         = ( float ) width;
	im->h         = ( float ) height;
	InterlockedExchange(&im->state, IMAGE_READY);
	ReleaseSRWLockExclusive(&g_lock);
	image_wake();
	return im;
}

bool flux_image_updatemem(
  char const *source, void const *pixels, uint32_t width, uint32_t height, uint32_t stride, FluxPixelFormat format
) {
	if (!source || !source [0]) return false;
	uint8_t *bgra = convert_pixels_bgra(pixels, width, height, stride, format);
	if (!bgra) return false;
	AcquireSRWLockExclusive(&g_lock);
	FluxImage *im = image_find_locked(source);
	if (!im || !im->is_memory) {
		ReleaseSRWLockExclusive(&g_lock);
		free(bgra);
		return false;
	}
	free(im->mem_bgra);
	im->mem_bgra = bgra;
	im->mem_w    = width;
	im->mem_h    = height;
	im->w        = ( float ) width;
	im->h        = ( float ) height;
	im->mem_gen  = im->mem_gen + 1u ? im->mem_gen + 1u : 1u;
	InterlockedExchange(&im->state, IMAGE_READY);
	ReleaseSRWLockExclusive(&g_lock);
	image_wake();
	return true;
}

bool flux_image_size(FluxImage const *im, float *w, float *h) {
	LONG state = im ? image_state(im) : IMAGE_FAILED;
	if (state != IMAGE_SIZED && state != IMAGE_READY) return false;
	*w = im->w;
	*h = im->h;
	return true;
}

bool     flux_image_ready(FluxImage const *im) { return im && image_state(im) == IMAGE_READY; }

uint64_t flux_image_stamp(char const *source) {
	if (!source || !source [0]) return 0u;
	AcquireSRWLockShared(&g_lock);
	FluxImage const *im    = image_find_locked(source);
	uint64_t         stamp = im ? (( uint64_t ) im->mem_gen << 32u) | (( uint32_t ) image_state(im) + 1u) : 0u;
	ReleaseSRWLockShared(&g_lock);
	return stamp;
}

bool flux_image_animated(FluxImage const *im) { return flux_image_ready(im) && im->px.nframe > 1; }

bool flux_image_failed(FluxImage const *im) { return !im || image_state(im) == IMAGE_FAILED; }

bool flux_image_playing(FluxImage const *im, double seconds) {
	return flux_image_animated(im) && im->duration > 0.0 && (!im->px.plays || seconds < im->duration * im->px.plays);
}

uint32_t flux_image_frame(FluxImage const *im, double seconds) {
	if (!flux_image_animated(im) || im->duration <= 0.0) return 0u;
	if (!flux_image_playing(im, seconds)) return ( uint32_t ) (im->px.nframe - 1);
	double at = fmod(seconds, im->duration);
	for (int i = 0; i < im->px.nframe; i++) {
		at -= im->px.frames [i].delay;
		if (at < 0.0) return ( uint32_t ) i;
	}
	return ( uint32_t ) (im->px.nframe - 1);
}

static void image_release_gpu(FluxImage *im) {
	int n = im->is_memory ? 1 : im->px.nframe;
	for (int i = 0; im->bitmaps && i < n; i++)
		if (im->bitmaps [i]) ID2D1Bitmap1_Release(im->bitmaps [i]);
	free(im->bitmaps);
	if (im->svg) ID2D1SvgDocument_Release(im->svg);
	im->bitmaps = NULL;
	im->svg     = NULL;
	im->device  = NULL;
	im->bmp_gen = 0u;
	if (im->gpu_resident) {
		g_gpu_bytes = g_gpu_bytes >= im->gpu_bytes ? g_gpu_bytes - im->gpu_bytes : 0u;
		if (g_gpu_count > 0u) g_gpu_count--;
		im->gpu_resident = false;
	}
	im->gpu_bytes = 0u;
}

void flux_image_freemem(char const *source) {
	if (!source || !source [0]) return;
	AcquireSRWLockExclusive(&g_lock);
	FluxImage *im    = image_find_locked(source);
	bool       found = im && im->is_memory;
	if (found) {
		image_release_gpu(im);
		free(im->mem_bgra);
		im->mem_bgra = NULL;
		free(im->source);
		im->source  = NULL;
		im->retired = true;
		InterlockedExchange(&im->state, IMAGE_FAILED);
	}
	ReleaseSRWLockExclusive(&g_lock);
	if (found) image_wake();
}

static void image_evict_lru(FluxImage const *keep) {
	while (g_gpu_bytes > IMAGE_GPU_MAX_BYTES || g_gpu_count >= IMAGE_GPU_MAX_COUNT) {
		int      victim      = -1;
		uint64_t oldest_tick = UINT64_MAX;
		for (int i = 0; i < g_count; i++) {
			FluxImage *cand = g_images [i];
			if (!cand || cand == keep || !cand->gpu_resident) continue;
			if (cand->last_tick < oldest_tick) {
				oldest_tick = cand->last_tick;
				victim      = i;
			}
		}
		if (victim < 0) break;
		image_release_gpu(g_images [victim]);
	}
}

static void image_gpu_account(FluxImage *im, size_t added_bytes) {
	AcquireSRWLockExclusive(&g_lock);
	if (!im->gpu_resident) {
		image_evict_lru(im);
		im->gpu_resident  = true;
		g_gpu_count      += 1u;
	}
	im->gpu_bytes += added_bytes;
	g_gpu_bytes   += added_bytes;
	im->last_tick  = ++g_gpu_tick;
	image_evict_lru(im);
	ReleaseSRWLockExclusive(&g_lock);
}

static void image_bind(FluxImage *im, ID2D1DeviceContext *dc) {
	ID2D1Device *dev = NULL;
	ID2D1DeviceContext_GetDevice(dc, &dev);
	void *key = dev ? ( void * ) dev : ( void * ) dc;
	if (dev) ID2D1Device_Release(dev);

	AcquireSRWLockExclusive(&g_lock);
	im->last_tick = ++g_gpu_tick;
	if (im->device != key || (im->is_memory && im->bmp_gen != im->mem_gen)) {
		image_release_gpu(im);
		im->device = key;
	}
	ReleaseSRWLockExclusive(&g_lock);
}

static ID2D1Bitmap1 *image_mem_bitmap(FluxImage *im, ID2D1DeviceContext *dc, D2D1_BITMAP_PROPERTIES1 const *props) {
	AcquireSRWLockShared(&g_lock);
	uint8_t *bgra = im->mem_bgra;
	uint32_t w    = im->mem_w;
	uint32_t h    = im->mem_h;
	uint32_t gen  = im->mem_gen;
	bool     ok   = bgra && w > 0u && h > 0u && !im->retired;
	HRESULT  hr
	  = ok ? ID2D1DeviceContext_CreateBitmap1(dc, (D2D1_SIZE_U) {w, h}, bgra, w * 4u, props, &im->bitmaps [0]) : E_FAIL;
	ReleaseSRWLockShared(&g_lock);
	if (FAILED(hr) || !im->bitmaps [0]) return NULL;
	im->bmp_gen = gen;
	image_gpu_account(im, ( size_t ) w * ( size_t ) h * 4u);
	return im->bitmaps [0];
}

static ID2D1Bitmap1 *
image_wic_bitmap(FluxImage *im, ID2D1DeviceContext *dc, uint32_t frame, D2D1_BITMAP_PROPERTIES1 const *props) {
	IWICBitmapSource *src = ( IWICBitmapSource * ) im->px.frames [frame].bitmap;
	if (SUCCEEDED(ID2D1DeviceContext_CreateBitmapFromWicBitmap1(dc, src, props, &im->bitmaps [frame]))
	    && im->bitmaps [frame])
	{
		size_t bytes = ( size_t ) (im->w > 1.0f ? im->w : 1.0f) * ( size_t ) (im->h > 1.0f ? im->h : 1.0f) * 4u;
		image_gpu_account(im, bytes);
	}
	return im->bitmaps [frame];
}

static ID2D1Bitmap1 *image_bitmap(FluxImage *im, ID2D1DeviceContext *dc, uint32_t frame) {
	if (!im->is_memory && im->px.nframe <= 0) return NULL;
	int n = im->is_memory ? 1 : im->px.nframe;
	if (!im->bitmaps) im->bitmaps = ( ID2D1Bitmap1 ** ) calloc(( size_t ) n, sizeof(*im->bitmaps));
	if (!im->bitmaps) return NULL;
	frame = (im->is_memory || frame >= ( uint32_t ) im->px.nframe) ? 0u : frame;
	if (im->bitmaps [frame]) return im->bitmaps [frame];
	D2D1_BITMAP_PROPERTIES1 props = {
	  {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED},
      96.0f, 96.0f, D2D1_BITMAP_OPTIONS_NONE, NULL
    };
	return im->is_memory ? image_mem_bitmap(im, dc, &props) : image_wic_bitmap(im, dc, frame, &props);
}

static FluxRect image_dest(FluxRect b, float w, float h, XentImageFit fit) {
	if (w <= 0.0f || h <= 0.0f || fit == XENT_IMAGE_FIT_FILL) return b;
	float sx = b.w / w, sy = b.h / h, s = 1.0f;
	if (fit == XENT_IMAGE_FIT_UNIFORM) s = fminf(sx, sy);
	else if (fit == XENT_IMAGE_FIT_UNIFORM_TO_FILL) s = fmaxf(sx, sy);
	return (FluxRect) {b.x + (b.w - w * s) * 0.5f, b.y + (b.h - h * s) * 0.5f, w * s, h * s};
}

static void image_snap(ID2D1DeviceContext *dc, float *dx, float *dy) {
	D2D_MATRIX_3X2_F m;
	float            dpi_x = 96.0f, dpi_y = 96.0f;
	ID2D1DeviceContext_GetTransform(dc, &m);
	ID2D1DeviceContext_GetDpi(dc, &dpi_x, &dpi_y);
	float sx = m._11 * dpi_x / 96.0f, ox = m._31 * dpi_x / 96.0f;
	float sy = m._22 * dpi_y / 96.0f, oy = m._32 * dpi_y / 96.0f;
	for (int i = 0; i < 4 && sx != 0.0f && sy != 0.0f; i++) {
		dx [i] = (roundf(dx [i] * sx + ox) - ox) / sx;
		dy [i] = (roundf(dy [i] * sy + oy) - oy) / sy;
	}
}

static void image_draw_nine(ID2D1DeviceContext *dc, ID2D1Bitmap *bmp, FluxRect d, FluxImage const *im, XentInsets n) {
	float k      = fminf(1.0f, fminf(d.w / fmaxf(n.left + n.right, 1e-3f), d.h / fmaxf(n.top + n.bottom, 1e-3f)));
	float sx [4] = {0.0f, n.left, im->w - n.right, im->w};
	float sy [4] = {0.0f, n.top, im->h - n.bottom, im->h};
	float dx [4] = {d.x, d.x + n.left * k, d.x + d.w - n.right * k, d.x + d.w};
	float dy [4] = {d.y, d.y + n.top * k, d.y + d.h - n.bottom * k, d.y + d.h};
	image_snap(dc, dx, dy);
	for (int cell = 0; cell < 9; cell++) {
		int i = cell % 3, j = cell / 3;
		if (sx [i + 1] <= sx [i] || sy [j + 1] <= sy [j] || dx [i + 1] <= dx [i] || dy [j + 1] <= dy [j]) continue;
		D2D1_RECT_F dst = {dx [i], dy [j], dx [i + 1], dy [j + 1]};
		D2D1_RECT_F src = {sx [i], sy [j], sx [i + 1], sy [j + 1]};
		ID2D1DeviceContext_DrawBitmap(dc, bmp, &dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
	}
}

static ID2D1SvgDocument *image_svg(FluxImage *im, ID2D1DeviceContext5 *dc5) {
	if (im->svg) return im->svg;
	HGLOBAL  mem    = GlobalAlloc(GMEM_MOVEABLE, im->px.svg_len);
	void    *at     = mem ? GlobalLock(mem) : NULL;
	IStream *stream = NULL;
	if (!at) {
		if (mem) GlobalFree(mem);
		return NULL;
	}
	memcpy(at, im->px.svg, im->px.svg_len);
	GlobalUnlock(mem);
	if (FAILED(CreateStreamOnHGlobal(mem, TRUE, &stream))) {
		GlobalFree(mem);
		return NULL;
	}
	if (SUCCEEDED(ID2D1DeviceContext5_CreateSvgDocument(dc5, stream, (D2D_SIZE_F) {im->w, im->h}, &im->svg)) && im->svg)
		image_gpu_account(im, im->px.svg_len);
	IStream_Release(stream);
	return im->svg;
}

static bool image_draw_svg(FluxImage *im, ID2D1DeviceContext *dc, FluxRect d) {
	ID2D1DeviceContext5 *dc5 = NULL;
	if (FAILED(ID2D1DeviceContext_QueryInterface(dc, &IID_ID2D1DeviceContext5, ( void ** ) &dc5))) return false;
	ID2D1SvgDocument *svg = image_svg(im, dc5);
	if (svg) {
		D2D_MATRIX_3X2_F o, m;
		float            sx = d.w / im->w, sy = d.h / im->h;
		ID2D1DeviceContext_GetTransform(dc, &o);
		m._11 = sx * o._11;
		m._12 = sx * o._12;
		m._21 = sy * o._21;
		m._22 = sy * o._22;
		m._31 = d.x * o._11 + d.y * o._21 + o._31;
		m._32 = d.x * o._12 + d.y * o._22 + o._32;
		ID2D1DeviceContext_SetTransform(dc, &m);
		ID2D1DeviceContext5_DrawSvgDocument(dc5, svg);
		ID2D1DeviceContext_SetTransform(dc, &o);
	}
	ID2D1DeviceContext5_Release(dc5);
	return svg != NULL;
}

bool flux_image_draw(
  void *device_context, char const *source, uint32_t frame, FluxRect bounds, XentImageFit fit, XentInsets nine
) {
	FluxImage          *im = flux_image_get(source);
	ID2D1DeviceContext *dc = ( ID2D1DeviceContext * ) device_context;
	if (!dc || !flux_image_ready(im)) return false;
	image_bind(im, dc);
	FluxRect d = image_dest(bounds, im->w, im->h, fit);
	if (im->px.svg) return image_draw_svg(im, dc, d);
	ID2D1Bitmap *bmp = ( ID2D1Bitmap * ) image_bitmap(im, dc, frame);
	if (!bmp) return false;
	if (nine.left > 0.0f || nine.top > 0.0f || nine.right > 0.0f || nine.bottom > 0.0f) {
		image_draw_nine(dc, bmp, d, im, nine);
		return true;
	}
	D2D1_RECT_F dst = {d.x, d.y, d.x + d.w, d.y + d.h};
	ID2D1DeviceContext_DrawBitmap(dc, bmp, &dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, NULL);
	return true;
}

void *flux_image_bitmap(void *device_context, char const *source, float *w, float *h) {
	FluxImage *im = flux_image_get(source);
	if (!device_context || !flux_image_ready(im) || im->px.svg) return NULL;
	image_bind(im, device_context);
	*w = im->w;
	*h = im->h;
	return image_bitmap(im, ( ID2D1DeviceContext * ) device_context, 0u);
}
