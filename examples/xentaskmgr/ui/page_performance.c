#include "tm_app.h"
#include "tm_theme.h"

#include <math.h>
#include <stdio.h>

typedef struct PerfDevEntry {
	TmPerfKind kind;
	int        idx;
} PerfDevEntry;

static int collect_perf_devices(TmSnapshot const *s, PerfDevEntry *out, int cap) {
	if (!s || cap < 2) return 0;
	int n     = 0;
	out [n++] = (PerfDevEntry) {PERF_CPU, 0};
	out [n++] = (PerfDevEntry) {PERF_MEM, 0};
	for (int i = 0; i < s->ndisk && n < cap; i++) out [n++] = (PerfDevEntry) {PERF_DISK, i};
	for (int i = 0; i < s->nnic && n < cap; i++) out [n++] = (PerfDevEntry) {PERF_NET, i};
	for (int i = 0; i < s->ngpu && n < cap; i++) out [n++] = (PerfDevEntry) {PERF_GPU, i};
	return n;
}

static char const *fmt_mb(XtkUi *ui, double mb) {
	if (mb < 1024.0) return xtk_fmt(ui, "%.0f MB", mb);
	if (mb < 1024.0 * 1024.0) return xtk_fmt(ui, "%.1f GB", mb / 1024.0);
	return xtk_fmt(ui, "%.1f TB", mb / (1024.0 * 1024.0));
}

static char const *fmt_disk_rate(XtkUi *ui, double mb_s) {
	if (mb_s < 1.0) return xtk_fmt(ui, "%.0f KB/s", mb_s * 1024.0);
	return xtk_fmt(ui, "%.1f MB/s", mb_s);
}

static char const *kbps_unit(double kbps) { return kbps < 1000.0 ? "Kbps" : kbps < 1e6 ? "Mbps" : "Gbps"; }

static char const *kbps_num(XtkUi *ui, double kbps) {
	if (kbps <= 0.0) return "0";
	double v = kbps < 1000.0 ? kbps : kbps < 1e6 ? kbps / 1000.0 : kbps / 1e6;
	return xtk_fmt(ui, "%.1f", v);
}

static char const *fmt_kbps(XtkUi *ui, double kbps) {
	return xtk_fmt(ui, "%s %s", kbps_num(ui, kbps), kbps_unit(kbps));
}

static char const *fmt_send_recv(XtkUi *ui, double s, double r) {
	if (kbps_unit(s) == kbps_unit(r))
		return xtk_fmt(ui, "S: %s R: %s %s", kbps_num(ui, s), kbps_num(ui, r), kbps_unit(r));
	return xtk_fmt(ui, "S: %s R: %s", fmt_kbps(ui, s), fmt_kbps(ui, r));
}

static float hist_max(float const *a, float const *b) {
	float mx = 0.0f;
	for (int i = 0; i < TM_HIST_LEN; i++) mx = fmaxf(mx, fmaxf(a [i], b ? b [i] : 0.0f));
	return mx;
}

typedef struct Scale {
	float       vmax;
	char const *label;
} Scale;

static Scale pick_scale(float mx, Scale const *steps, int n) {
	for (int i = 0; i < n - 1; i++)
		if (mx <= steps [i].vmax) return steps [i];
	return steps [n - 1];
}

static Scale net_scale(TmPerfNic const *nc) {
	static Scale const steps [] = {
	  {100.0f, "100 Kbps"},
	  {500.0f, "500 Kbps"},
	  {1e3f,   "1 Mbps"  },
	  {5e3f,   "5 Mbps"  },
	  {1e4f,   "10 Mbps" },
	  {1e5f,   "100 Mbps"},
	  {5e5f,   "500 Mbps"},
	  {1e6f,   "1 Gbps"  },
	  {1e7f,   "10 Gbps" },
	  {1e8f,   "100 Gbps"},
	};
	return pick_scale(hist_max(nc->send_hist, nc->recv_hist), steps, ( int ) (sizeof(steps) / sizeof(steps [0])));
}

static Scale disk_scale(TmPerfDisk const *dk) {
	static Scale const steps [] = {
	  {10.0f,    "10 MB/s" },
	  {100.0f,   "100 MB/s"},
	  {250.0f,   "250 MB/s"},
	  {500.0f,   "500 MB/s"},
	  {1024.0f,  "1 GB/s"  },
	  {10240.0f, "10 GB/s" },
	};
	return pick_scale(hist_max(dk->read_hist, dk->write_hist), steps, ( int ) (sizeof(steps) / sizeof(steps [0])));
}

typedef struct PerfDevViewMeta {
	char const  *title;
	char const  *sub1;
	char const  *sub2;
	char const  *hdr_title;
	char const  *hdr_right;
	float const *v1;
	float const *v2;
} PerfDevViewMeta;

static PerfDevViewMeta disk_meta(XtkUi *ui, TmPerfDisk const *dk) {
	return (PerfDevViewMeta) {
	  .title     = dk->title,
	  .sub1      = dk->kind,
	  .sub2      = xtk_fmt(ui, "%.0f%%", dk->active_pct),
	  .hdr_title = dk->title,
	  .hdr_right = dk->model,
	  .v1        = dk->hist};
}

static PerfDevViewMeta net_meta(XtkUi *ui, TmPerfNic const *nc) {
	char const *t = nc->wifi ? "Wi-Fi" : "Ethernet";
	return (PerfDevViewMeta) {
	  .title     = t,
	  .sub1      = nc->name,
	  .sub2      = fmt_send_recv(ui, nc->send_kbps, nc->recv_kbps),
	  .hdr_title = t,
	  .hdr_right = nc->desc,
	  .v1        = nc->recv_hist,
	  .v2        = nc->send_hist};
}

static PerfDevViewMeta gpu_meta(XtkUi *ui, TmPerfGpu const *gp, int idx) {
	return (PerfDevViewMeta) {
	  .title = xtk_fmt(ui, "GPU %d", idx),
	  .sub1  = gp->name,
	  .sub2
	  = gp->has_temp ? xtk_fmt(ui, "%.0f%% (%d °C)", gp->util_pct, gp->temp_c) : xtk_fmt(ui, "%.0f%%", gp->util_pct),
	  .hdr_title = "GPU",
	  .hdr_right = gp->name,
	  .v1        = gp->hist};
}

static PerfDevViewMeta build_dev_meta(XtkUi *ui, TmSnapshot const *s, PerfDevEntry d) {
	switch (d.kind) {
	case PERF_CPU :
		return (PerfDevViewMeta) {
		  .title     = "CPU",
		  .sub1      = xtk_fmt(ui, "%.0f%% %.2f GHz", s->cpu.util_pct, s->cpu.freq_ghz),
		  .sub2      = "",
		  .hdr_title = "CPU",
		  .hdr_right = s->cpu.name,
		  .v1        = s->cpu.hist};
	case PERF_MEM :
		return (PerfDevViewMeta) {
		  .title     = "Memory",
		  .sub1      = xtk_fmt(ui, "%.1f/%.1f GB (%.0f%%)", s->mem.in_use_gb, s->mem.total_gb, s->mem.pct),
		  .sub2      = "",
		  .hdr_title = "Memory",
		  .hdr_right = xtk_fmt(ui, "%.1f GB %s", s->mem.installed_gb, s->mem.mem_type),
		  .v1        = s->mem.hist};
	case PERF_DISK : return disk_meta(ui, &s->disks [d.idx]);
	case PERF_NET  : return net_meta(ui, &s->nics [d.idx]);
	default        : return gpu_meta(ui, &s->gpus [d.idx], d.idx);
	}
}

static XtkEl *perf_sidebar_row(XtkUi *ui, void *env, int index) {
	TmModel const *m = env;
	PerfDevEntry   devs [32];
	int            ndev = collect_perf_devices(m->snap, devs, 32);
	if (index < 0 || index >= ndev) return xtk_row(ui, (XtkStackDesc) {0}, NULL);
	PerfDevEntry    d  = devs [index];
	PerfDevViewMeta vm = build_dev_meta(ui, m->snap, d);
	XentDl *spark      = tm_chart_sparkline(vm.v1, vm.v2, TM_HIST_LEN, tm_perf_color(d.kind), 64.0f, 44.0f, m->is_dark);
	XtkEl  *thumb      = xtk_sized(xtk_canvas(ui, (XtkCanvasDesc) {.dl = spark}, NULL), 64.0f, 44.0f);
	if (spark) xent_dl_free(spark);

	XtkEl *col = xtk_column(
	  ui, (XtkStackDesc) {.gap = 1.0f, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		xtk_text(ui, vm.title, (XtkTextDesc) {.size = 13.0f, .weight = XTK_FONT_SEMI_BOLD, .nowrap = true}),
		xtk_text(
		  ui, vm.sub1,
		  (XtkTextDesc) {
			.size = 11.5f, .color = tm_muted_fg(m->is_dark), .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS}
		),
		vm.sub2 [0]
		  ? xtk_text(ui, vm.sub2, (XtkTextDesc) {.size = 11.5f, .color = tm_muted_fg(m->is_dark), .nowrap = true})
		  : NULL
	  )
	);
	return xtk_sized(
	  xtk_row(
		ui,
		(XtkStackDesc) {
		  .gap = 10.0f, .padding = {8.0f, 6.0f, 8.0f, 6.0f},
               .align = XENT_FLEX_ALIGN_CENTER
    },
		xtk_kids(thumb, xtk_grow(col, 1.0f))
	  ),
	  NAN, 60.0f
	);
}

static XtkEl *stat_pair(XtkUi *ui, char const *k, char const *v, bool big, bool dark) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 1.0f},
	  xtk_kids(
		xtk_text(ui, k, (XtkTextDesc) {.size = 11.5f, .color = tm_muted_fg(dark)}),
		xtk_text(
		  ui, v, (XtkTextDesc) {.size = big ? 18.0f : 13.0f, .weight = big ? XTK_FONT_SEMI_BOLD : XTK_FONT_REGULAR}
		)
	  )
	);
}

static XtkEl *kv_line(XtkUi *ui, char const *k, char const *v, bool dark) {
	return xtk_row(
	  ui, (XtkStackDesc) {.gap = 12.0f, .align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN},
	  xtk_kids(
		xtk_text(ui, k, (XtkTextDesc) {.size = 12.0f, .color = tm_muted_fg(dark)}),
		xtk_text(ui, v, (XtkTextDesc) {.size = 12.5f, .weight = XTK_FONT_SEMI_BOLD})
	  )
	);
}

static XtkEl *kv_block(XtkUi *ui, XtkEl **kids) {
	return xtk_sized(xtk_column(ui, (XtkStackDesc) {.gap = 4.0f, .align = XENT_FLEX_ALIGN_STRETCH}, kids), 260.0f, NAN);
}

static XtkEl *stats_and_kv(XtkUi *ui, XtkEl *left, XtkEl *right) {
	return xtk_row(ui, (XtkStackDesc) {.gap = 28.0f, .align = XENT_FLEX_ALIGN_START}, xtk_kids(left, right));
}

static char const *uptime_fmt(XtkUi *ui, uint64_t sec) {
	return xtk_fmt(
	  ui, "%llu:%02llu:%02llu:%02llu", sec / 86400ull, (sec % 86400ull) / 3600ull, (sec % 3600ull) / 60ull, sec % 60ull
	);
}

static XtkEl *cpu_detail_stats(XtkUi *ui, TmModel const *m, TmPerfCpu const *c) {
	bool   dk   = m->is_dark;
	XtkEl *left = xtk_column(
	  ui, (XtkStackDesc) {.gap = 10.0f},
	  xtk_kids(
		xtk_row(
		  ui, (XtkStackDesc) {.gap = 24.0f},
		  xtk_kids(
			stat_pair(ui, "Utilization", xtk_fmt(ui, "%.0f%%", c->util_pct), true, dk),
			stat_pair(ui, "Speed", xtk_fmt(ui, "%.2f GHz", c->freq_ghz), true, dk)
		  )
		),
		xtk_row(
		  ui, (XtkStackDesc) {.gap = 20.0f},
		  xtk_kids(
			stat_pair(ui, "Processes", xtk_fmt(ui, "%u", c->procs), true, dk),
			stat_pair(ui, "Threads", xtk_fmt(ui, "%u", c->threads), true, dk),
			stat_pair(ui, "Handles", xtk_fmt(ui, "%u", c->handles), true, dk)
		  )
		),
		stat_pair(ui, "Up time", uptime_fmt(ui, c->uptime_sec), true, dk)
	  )
	);
	XtkEl *right = kv_block(
	  ui, xtk_kids(
			kv_line(ui, "Base speed:", xtk_fmt(ui, "%.2f GHz", c->base_ghz), dk),
			kv_line(ui, "Sockets:", xtk_fmt(ui, "%u", c->sockets), dk),
			kv_line(ui, "Cores:", xtk_fmt(ui, "%u", c->cores), dk),
			kv_line(ui, "Logical processors:", xtk_fmt(ui, "%u", c->logical), dk),
			kv_line(ui, "Virtualization:", c->virtualized ? "Enabled" : "Disabled", dk),
			kv_line(ui, "L1 cache:", xtk_fmt(ui, "%u KB", c->l1_kb), dk),
			kv_line(ui, "L2 cache:", xtk_fmt(ui, "%.1f MB", ( double ) c->l2_kb / 1024.0), dk),
			kv_line(ui, "L3 cache:", xtk_fmt(ui, "%.1f MB", ( double ) c->l3_kb / 1024.0), dk)
		  )
	);
	return stats_and_kv(ui, left, right);
}

static XtkEl *mem_detail_stats(XtkUi *ui, TmModel const *m, TmPerfMem const *mm) {
	bool   dk   = m->is_dark;
	XtkEl *left = xtk_row(
	  ui, (XtkStackDesc) {.gap = 24.0f, .wrap = XENT_FLEX_WRAP},
	  xtk_kids(
		stat_pair(
		  ui, "In use (Compressed)", xtk_fmt(ui, "%.1f GB (%s)", mm->in_use_gb, fmt_mb(ui, mm->compressed_gb * 1024.0)),
		  true, dk
		),
		stat_pair(ui, "Available", xtk_fmt(ui, "%.1f GB", mm->avail_gb), true, dk),
		stat_pair(ui, "Committed", xtk_fmt(ui, "%.1f/%.1f GB", mm->committed_gb, mm->commit_limit_gb), true, dk),
		stat_pair(ui, "Cached", xtk_fmt(ui, "%.1f GB", mm->cached_gb), true, dk),
		stat_pair(ui, "Paged pool", fmt_mb(ui, mm->paged_mb), false, dk),
		stat_pair(ui, "Non-paged pool", fmt_mb(ui, mm->nonpaged_mb), false, dk)
	  )
	);
	XtkEl *right = kv_block(
	  ui, xtk_kids(
			kv_line(ui, "Speed:", xtk_fmt(ui, "%u MT/s", mm->speed_mts), dk),
			kv_line(ui, "Slots used:", xtk_fmt(ui, "%u of %u", mm->slots_used, mm->slots_total), dk),
			kv_line(ui, "Form factor:", mm->form_factor, dk),
			kv_line(ui, "Hardware reserved:", fmt_mb(ui, mm->reserved_mb), dk)
		  )
	);
	return stats_and_kv(ui, xtk_grow(left, 1.0f), right);
}

static XtkEl *disk_detail_stats(XtkUi *ui, TmModel const *m, TmPerfDisk const *d) {
	bool   dk   = m->is_dark;
	XtkEl *left = xtk_row(
	  ui, (XtkStackDesc) {.gap = 24.0f, .wrap = XENT_FLEX_WRAP},
	  xtk_kids(
		stat_pair(ui, "Active time", xtk_fmt(ui, "%.0f%%", d->active_pct), true, dk),
		stat_pair(ui, "Average response time", xtk_fmt(ui, "%.1f ms", d->avg_resp_ms), true, dk),
		stat_pair(ui, "Read speed", fmt_disk_rate(ui, d->read_mb_s), true, dk),
		stat_pair(ui, "Write speed", fmt_disk_rate(ui, d->write_mb_s), true, dk)
	  )
	);
	XtkEl *right = kv_block(
	  ui, xtk_kids(
			kv_line(ui, "Capacity:", fmt_mb(ui, d->cap_gb * 1024.0), dk),
			kv_line(ui, "Formatted:", fmt_mb(ui, d->formatted_gb * 1024.0), dk),
			kv_line(ui, "System disk:", d->system_disk ? "Yes" : "No", dk),
			kv_line(ui, "Page file:", d->pagefile ? "Yes" : "No", dk), kv_line(ui, "Type:", d->kind, dk)
		  )
	);
	return stats_and_kv(ui, xtk_grow(left, 1.0f), right);
}

static XtkEl *net_detail_stats(XtkUi *ui, TmModel const *m, TmPerfNic const *n) {
	bool   dk   = m->is_dark;
	XtkEl *left = xtk_row(
	  ui, (XtkStackDesc) {.gap = 28.0f},
	  xtk_kids(
		stat_pair(ui, "Send", fmt_kbps(ui, n->send_kbps), true, dk),
		stat_pair(ui, "Receive", fmt_kbps(ui, n->recv_kbps), true, dk)
	  )
	);
	XtkEl *right = kv_block(
	  ui, xtk_kids(
			kv_line(ui, "Adapter name:", n->name, dk), n->wifi ? kv_line(ui, "SSID:", n->ssid, dk) : NULL,
			n->dns [0] ? kv_line(ui, "DNS name:", n->dns, dk) : NULL, kv_line(ui, "Connection type:", n->conn_type, dk),
			kv_line(ui, "IPv4 address:", n->ipv4, dk), kv_line(ui, "IPv6 address:", n->ipv6, dk),
			n->wifi ? kv_line(ui, "Signal strength:", xtk_fmt(ui, "%d%%", n->signal), dk) : NULL
		  )
	);
	return stats_and_kv(ui, xtk_grow(left, 1.0f), right);
}

static char const *gpu_mem_text(XtkUi *ui, double used, double total) {
	return xtk_fmt(ui, "%.1f/%.1f GB", used, total);
}

static XtkEl *gpu_detail_stats(XtkUi *ui, TmModel const *m, TmPerfGpu const *g) {
	bool   dk    = m->is_dark;
	double total = g->shared_total_gb + (g->dedicated ? g->ded_total_gb : 0.0);
	double used  = g->shared_used_gb + (g->dedicated ? g->ded_used_gb : 0.0);
	XtkEl *left  = xtk_row(
	  ui, (XtkStackDesc) {.gap = 24.0f, .wrap = XENT_FLEX_WRAP},
	  xtk_kids(
		stat_pair(ui, "Utilization", xtk_fmt(ui, "%.0f%%", g->util_pct), true, dk),
		g->dedicated
		  ? stat_pair(ui, "Dedicated GPU memory", gpu_mem_text(ui, g->ded_used_gb, g->ded_total_gb), true, dk)
		  : NULL,
		stat_pair(ui, "Shared GPU memory", gpu_mem_text(ui, g->shared_used_gb, g->shared_total_gb), true, dk),
		stat_pair(ui, "GPU Memory", gpu_mem_text(ui, used, total), true, dk),
		g->has_temp ? stat_pair(ui, "Temperature", xtk_fmt(ui, "%d °C", g->temp_c), true, dk) : NULL
	  )
	);
	XtkEl *right = kv_block(
	  ui, xtk_kids(
			kv_line(ui, "Driver version:", g->driver_ver, dk), kv_line(ui, "Driver date:", g->driver_date, dk),
			kv_line(ui, "DirectX version:", g->dx_ver, dk), kv_line(ui, "Physical location:", g->location, dk),
			g->dedicated ? kv_line(ui, "Hardware reserved memory:", fmt_mb(ui, g->reserved_mb), dk) : NULL
		  )
	);
	return stats_and_kv(ui, xtk_grow(left, 1.0f), right);
}

static XtkEl *perf_detail_stats(XtkUi *ui, TmModel const *m, PerfDevEntry d) {
	TmSnapshot const *s = m->snap;
	switch (d.kind) {
	case PERF_CPU  : return cpu_detail_stats(ui, m, &s->cpu);
	case PERF_MEM  : return mem_detail_stats(ui, m, &s->mem);
	case PERF_DISK : return disk_detail_stats(ui, m, &s->disks [d.idx]);
	case PERF_NET  : return net_detail_stats(ui, m, &s->nics [d.idx]);
	default        : return gpu_detail_stats(ui, m, &s->gpus [d.idx]);
	}
}

typedef struct ChartSpec {
	char const  *title;
	char const  *max_label;
	float const *v1;
	float const *v2;
	float        vmax;
	float        h;
} ChartSpec;

static XtkEl *muted(XtkUi *ui, char const *t, bool dark) {
	return xtk_text(ui, t, (XtkTextDesc) {.size = 11.5f, .color = tm_muted_fg(dark), .nowrap = true});
}

static XtkEl *labeled_chart(XtkUi *ui, TmModel const *m, TmPerfKind kind, ChartSpec c, float w, bool footer) {
	XentDl *dl
	  = tm_chart_scaled(c.v1, c.v2, TM_HIST_LEN, tm_perf_color(kind), w, c.h, m->snap->seq, m->is_dark, c.vmax);
	XtkEl *canvas = xtk_sized(xtk_canvas(ui, (XtkCanvasDesc) {.dl = dl}, NULL), w, c.h);
	if (dl) xent_dl_free(dl);
	XtkStackDesc between = {.justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN};
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 4.0f, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		xtk_row(ui, between, xtk_kids(muted(ui, c.title, m->is_dark), muted(ui, c.max_label, m->is_dark))), canvas,
		footer ? xtk_row(ui, between, xtk_kids(muted(ui, "60 seconds", m->is_dark), muted(ui, "0", m->is_dark))) : NULL
	  )
	);
}

static XtkEl *cpu_chart(XtkUi *ui, TmModel const *m, float cw, float ch) {
	if (!m->cpu_logical_view)
		return labeled_chart(
		  ui, m, PERF_CPU, (ChartSpec) {"% Utilization", "100%", m->snap->cpu.hist, NULL, 100.0f, ch}, cw, true
		);
	XentDl *dl = tm_chart_cpu_grid(&m->snap->cpu, tm_perf_color(PERF_CPU), cw, ch, m->snap->seq, m->is_dark);
	XtkEl  *cv = xtk_sized(xtk_canvas(ui, (XtkCanvasDesc) {.dl = dl}, NULL), cw, ch);
	if (dl) xent_dl_free(dl);
	return cv;
}

static XtkEl *cpu_chart_menu(XtkUi *ui, XtkEl *chart) {
	XtkMenuItemDesc const cmenu [] = {
	  {"Overall utilization", NULL, false, xtk_msg_i(MSG_PERF_CPU_MODE, 0)},
	  {"Logical processors",  NULL, false, xtk_msg_i(MSG_PERF_CPU_MODE, 1)},
	};
	return xtk_context_menu(ui, chart, cmenu, 2);
}

static XtkEl *disk_charts(XtkUi *ui, TmModel const *m, TmPerfDisk const *d, float cw, float ch) {
	Scale sc = disk_scale(d);
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 8.0f, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		labeled_chart(
		  ui, m, PERF_DISK, (ChartSpec) {"Active time", "100%", d->hist, NULL, 100.0f, ch * 0.6f}, cw, true
		),
		labeled_chart(
		  ui, m, PERF_DISK,
		  (ChartSpec) {"Disk transfer rate", sc.label, d->read_hist, d->write_hist, sc.vmax, ch * 0.35f}, cw, true
		)
	  )
	);
}

static XtkEl *gpu_engine_chart(XtkUi *ui, TmModel const *m, TmPerfGpu const *g, int k, float w, float h) {
	return labeled_chart(
	  ui, m, PERF_GPU,
	  (ChartSpec) {g->eng_name [k], xtk_fmt(ui, "%.0f%%", g->eng_pct [k]), g->eng_hist [k], NULL, 100.0f, h}, w, false
	);
}

static XtkEl *gpu_charts(XtkUi *ui, TmModel const *m, TmPerfGpu const *g, float cw, float ch) {
	float  ew = (cw - 12.0f) / 2.0f, eh = ch * 0.3f, mh = ch * 0.14f;
	XtkEl *eng [4] = {0};
	for (int k = 0; k < g->neng; k++) eng [k] = gpu_engine_chart(ui, m, g, k, ew, eh);
	XtkStackDesc pair = {.gap = 12.0f};
	XtkEl       *ded  = g->dedicated ? labeled_chart(
										 ui, m, PERF_GPU,
										 (ChartSpec) {
										   "Dedicated GPU memory usage", xtk_fmt(ui, "%.1f GB", g->ded_total_gb), g->ded_hist,
										   NULL, ( float ) g->ded_total_gb, mh},
										 cw, false
									   )
	                                 : NULL;
	XtkEl       *shr  = labeled_chart(
	  ui, m, PERF_GPU,
	  (ChartSpec) {
		"Shared GPU memory usage", xtk_fmt(ui, "%.1f GB", g->shared_total_gb), g->shared_hist, NULL,
		( float ) g->shared_total_gb, mh},
	  cw, false
	);
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 8.0f, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(xtk_row(ui, pair, xtk_kids(eng [0], eng [1])), xtk_row(ui, pair, xtk_kids(eng [2], eng [3])), ded, shr)
	);
}

static XtkEl *perf_charts(XtkUi *ui, TmModel const *m, PerfDevEntry cur, float cw, float ch) {
	TmSnapshot const *s = m->snap;
	switch (cur.kind) {
	case PERF_CPU : return cpu_chart_menu(ui, cpu_chart(ui, m, cw, ch));
	case PERF_MEM :
		return labeled_chart(
		  ui, m, PERF_MEM,
		  (ChartSpec) {"Memory usage", xtk_fmt(ui, "%.1f GB", s->mem.total_gb), s->mem.hist, NULL, 100.0f, ch}, cw, true
		);
	case PERF_DISK : return disk_charts(ui, m, &s->disks [cur.idx], cw, ch);
	case PERF_NET  : {
		TmPerfNic const *n  = &s->nics [cur.idx];
		Scale            sc = net_scale(n);
		return labeled_chart(
		  ui, m, PERF_NET, (ChartSpec) {"Throughput", sc.label, n->recv_hist, n->send_hist, sc.vmax, ch}, cw, true
		);
	}
	default : return gpu_charts(ui, m, &s->gpus [cur.idx], cw, ch);
	}
}

static XtkEl *build_perf_right_panel(XtkUi *ui, TmModel const *m, PerfDevEntry cur) {
	PerfDevViewMeta vm    = build_dev_meta(ui, m->snap, cur);
	float           nav_w = m->win_w >= 1008.0f ? 320.0f : 48.0f;
	float           cw    = m->win_w - nav_w - 305.0f;
	if (cw < 260.0f) cw = 260.0f;
	float ch = m->win_h - (cur.kind == PERF_CPU ? 372.0f : 330.0f);
	if (ch < 180.0f) ch = 180.0f;
	return xtk_grow(
	  xtk_column(
		ui, (XtkStackDesc) {.gap = 6.0f, .align = XENT_FLEX_ALIGN_STRETCH},
		xtk_kids(
		  xtk_row(
			ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN},
			xtk_kids(
			  xtk_text(ui, vm.hdr_title, (XtkTextDesc) {.size = 24.0f, .weight = XTK_FONT_SEMI_BOLD}),
			  xtk_text(ui, vm.hdr_right, (XtkTextDesc) {.size = 14.0f, .trim = XTK_TRIM_CHAR_ELLIPSIS})
			)
		  ),
		  perf_charts(ui, m, cur, cw, ch), perf_detail_stats(ui, m, cur)
		)
	  ),
	  1.0f
	);
}

XtkEl *tm_page_performance(XtkUi *ui, TmModel *m) {
	PerfDevEntry devs [32];
	int          ndev    = collect_perf_devices(m->snap, devs, 32);
	int          sel     = m->perf_sel >= 0 && m->perf_sel < ndev ? m->perf_sel : 0;

	XtkEl       *sidebar = xtk_sized(
	  xtk_column(
		ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_STRETCH, .fill = true},
		xtk_kids(xtk_grow(
		  xtk_list(
			ui,
			(XtkListDesc) {
			  .nitem    = ndev,
			  .itemh    = 62.0f,
			  .item     = perf_sidebar_row,
			  .env      = m,
			  .sel_mode = XTK_LIST_SELECT_SINGLE,
			  .sel      = sel,
			  .select   = xtk_msg(MSG_PERF_DEV)}
		  ),
		  1.0f
		))
	  ),
	  245.0f, NAN
	);
	XtkEl *right = (m->snap && ndev > 0) ? build_perf_right_panel(ui, m, devs [sel])
	                                     : xtk_text(ui, "Sampling hardware...", (XtkTextDesc) {0});
	XtkEl *head  = xtk_row(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN},
	  xtk_kids(
		xtk_text(ui, "Performance", (XtkTextDesc) {.size = 20.0f, .weight = XTK_FONT_SEMI_BOLD}),
		xtk_grow(
		  xtk_commandbar(
			ui, (XtkCommandBarDesc) {.flat = true, .labels = XTK_LABEL_RIGHT, .more = XTK_OVERFLOW_BUTTON_VISIBLE},
			xtk_kids(
			  xtk_appbarbutton(ui, "Run new task", (XtkAppBarDesc) {.icon = "Add", .click = xtk_msg(MSG_RUN_OPEN)})
			)
		  ),
		  1.0f
		)
	  )
	);
	return xtk_grow(
	  xtk_column(
		ui,
		(XtkStackDesc) {
		  .padding = {20.0f, 10.0f, 18.0f, 12.0f},
            .gap = 12.0f, .align = XENT_FLEX_ALIGN_STRETCH, .fill = true
    },
		xtk_kids(
		  head, xtk_grow(
				  xtk_row(
					ui, (XtkStackDesc) {.gap = 18.0f, .align = XENT_FLEX_ALIGN_STRETCH, .fill = true},
					xtk_kids(sidebar, right)
				  ),
				  1.0f
				)
		)
	  ),
	  1.0f
	);
}
