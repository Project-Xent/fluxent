#ifndef TM_TYPES_H
#define TM_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#define TM_HIST_LEN      60
#define TM_MAX_CORES     64
#define TM_MAX_DISKS     8
#define TM_MAX_NICS      8
#define TM_MAX_GPUS      4
#define TM_MAX_PROC_ROWS 1024
#define TM_MAX_GROUPS    512
#define TM_MAX_SERVICES  1024
#define TM_MAX_STARTUPS  256
#define TM_MAX_USERS     32
#define TM_MAX_HIST_APPS 1024
#define TM_PSEUDO_ROWS   3
#define TM_PID_NONE      0xffffffffu

typedef enum TmPageId
{
	PAGE_PROCESSES = 0,
	PAGE_PERFORMANCE,
	PAGE_HISTORY,
	PAGE_STARTUP,
	PAGE_USERS,
	PAGE_DETAILS,
	PAGE_SERVICES,
	PAGE_SETTINGS,
	PAGE_COUNT,
} TmPageId;

typedef enum TmPerfKind
{
	PERF_CPU = 0,
	PERF_MEM,
	PERF_DISK,
	PERF_NET,
	PERF_GPU,
} TmPerfKind;

typedef enum TmSpeedMode
{
	SPEED_HIGH = 0,
	SPEED_NORMAL,
	SPEED_LOW,
	SPEED_PAUSED,
} TmSpeedMode;

typedef struct TmProcInfo {
	uint32_t pid;
	uint32_t parent_pid;
	uint32_t session_id;
	uint32_t threads;
	uint32_t handles;
	char     name [96];
	char     disp_name [128];
	char     win_title [128];
	char     publisher [96];
	char     user [64];
	char     status [24];
	char     platform [16];
	char     uac [24];
	char     exe_path [260];
	char     cmdline [2048];
	double   cpu_pct;
	double   cpu_sec;
	uint64_t mem_ws;
	uint64_t mem_private;
	uint64_t mem_pws;
	double   disk_mb_s;
	double   net_mbps;
	uint64_t net_bytes;
	double   gpu_pct;
	char     gpu_engine [40];
	char     isolation [16];
	double   disk_pct;
	double   mem_pct;
	double   net_pct;
	uint64_t d_cpu;
	uint64_t cpu_delta;
	int64_t  ws_delta;
	uint64_t d_disk;
	uint64_t d_net;
	double   gpu_main;
	double   gpu_npu;
	double   power;
	double   power_trend;
	uint64_t create_time;
	char     aumid [128];
	char     app_name [128];
	bool     has_window;
	bool     has_visible;
	bool     has_desc;
	bool     critical;
	bool     eco_mode;
	bool     suspended;
	bool     is_64bit;
} TmProcInfo;

typedef struct TmPerfCpu {
	char     name [128];
	double   util_pct;
	double   idle_pct;
	double   intr_pct;
	double   transient_pct;
	double   busy_time;
	double   idle_time;
	double   intr_time;
	double   freq_ghz;
	double   base_ghz;
	uint32_t sockets;
	uint32_t cores;
	uint32_t logical;
	bool     virtualized;
	uint32_t l1_kb;
	uint32_t l2_kb;
	uint32_t l3_kb;
	uint32_t procs;
	uint32_t threads;
	uint32_t handles;
	uint64_t uptime_sec;
	float    hist [TM_HIST_LEN];
	float    core_hist [TM_MAX_CORES][TM_HIST_LEN];
	float    core_pct [TM_MAX_CORES];
} TmPerfCpu;

typedef struct TmPerfMem {
	double   total_gb;
	double   in_use_gb;
	double   avail_gb;
	double   committed_gb;
	double   commit_limit_gb;
	double   cached_gb;
	double   paged_mb;
	double   nonpaged_mb;
	double   pct;
	double   compressed_gb;
	double   installed_gb;
	double   reserved_mb;
	uint32_t speed_mts;
	uint32_t slots_used;
	uint32_t slots_total;
	char     form_factor [24];
	char     mem_type [16];
	float    hist [TM_HIST_LEN];
} TmPerfMem;

typedef struct TmPerfDisk {
	uint32_t index;
	char     title [48];
	char     model [96];
	char     kind [24];
	char     letters [40];
	double   cap_gb;
	double   formatted_gb;
	double   active_pct;
	double   read_mb_s;
	double   write_mb_s;
	double   avg_resp_ms;
	bool     system_disk;
	bool     pagefile;
	float    hist [TM_HIST_LEN];
	float    read_hist [TM_HIST_LEN];
	float    write_hist [TM_HIST_LEN];
} TmPerfDisk;

typedef struct TmPerfNic {
	char   name [64];
	char   desc [128];
	bool   wifi;
	double send_kbps;
	double recv_kbps;
	double link_mbps;
	char   ipv4 [32];
	char   ipv6 [64];
	char   dns [64];
	char   ssid [40];
	char   conn_type [16];
	int    signal;
	float  send_hist [TM_HIST_LEN];
	float  recv_hist [TM_HIST_LEN];
} TmPerfNic;

typedef struct TmPerfGpu {
	char   name [128];
	double util_pct;
	double ded_used_gb;
	double ded_total_gb;
	double shared_used_gb;
	double shared_total_gb;
	int    temp_c;
	bool   has_temp;
	bool   dedicated;
	double reserved_mb;
	char   driver_ver [40];
	char   driver_date [24];
	char   dx_ver [24];
	char   location [64];
	int    neng;
	char   eng_name [4][24];
	double eng_pct [4];
	float  eng_hist [4][TM_HIST_LEN];
	float  ded_hist [TM_HIST_LEN];
	float  shared_hist [TM_HIST_LEN];
	float  hist [TM_HIST_LEN];
} TmPerfGpu;

typedef struct TmPerfDevice {
	TmPerfKind kind;
	uint32_t   sub_idx;
} TmPerfDevice;

typedef struct TmServiceInfo {
	char     name [96];
	char     desc [160];
	char     group [64];
	char     status [24];
	uint32_t pid;
	bool     running;
} TmServiceInfo;

#define TM_STARTUP_PACKAGED 5

typedef struct TmStartupInfo {
	char    name [96];
	char    publisher [96];
	char    value_name [96];
	char    command [260];
	char    exe_path [260];
	char    impact [24];
	bool    enabled;
	uint8_t source;
} TmStartupInfo;

typedef struct TmUserInfo {
	uint32_t session_id;
	char     name [64];
	char     status [24];
	uint32_t proc_count;
	double   cpu_pct;
	uint64_t mem_ws;
	double   disk_mb_s;
	double   net_mbps;
} TmUserInfo;

typedef struct TmHistoryApp {
	char     name [128];
	char     exe_path [260];
	double   cpu_sec;
	uint64_t net_bytes;
	uint64_t notify_bytes;
	bool     packaged;
} TmHistoryApp;

typedef struct TmWindowInfo {
	uint32_t pid;
	char     title [128];
} TmWindowInfo;

#define TM_MAX_WINDOWS 256

typedef struct TmSnapshot {
	uint64_t       seq;
	double         total_cpu;
	double         total_mem;
	double         total_disk;
	double         total_net;
	double         hdr_cpu, hdr_mem, hdr_disk, hdr_net, hdr_gpu;
	TmProcInfo    *procs;
	int            nproc;
	int            npseudo;
	TmWindowInfo   windows [TM_MAX_WINDOWS];
	int            nwindow;
	TmPerfCpu      cpu;
	TmPerfMem      mem;
	TmPerfDisk     disks [TM_MAX_DISKS];
	int            ndisk;
	TmPerfNic      nics [TM_MAX_NICS];
	int            nnic;
	TmPerfGpu      gpus [TM_MAX_GPUS];
	int            ngpu;
	TmServiceInfo *services;
	int            nservice;
	TmStartupInfo *startups;
	int            nstartup;
	double         bios_sec;
	TmUserInfo     users [TM_MAX_USERS];
	int            nuser;
	TmHistoryApp  *history;
	int            nhistory;
	char           history_since [32];
} TmSnapshot;

typedef struct TmSettings {
	int  theme_mode;
	int  default_page;
	int  speed_mode;
	bool always_on_top;
	bool minimize_on_use;
	bool hide_when_min;
	bool full_account;
	bool show_all_history;
	bool confirm_eco;
	bool dump_abort_low_mem;
	bool dump_hypervisor;
	bool dump_nonessential;
	bool dump_user_pages;
} TmSettings;

#endif
