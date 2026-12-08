/*
 * bugsplat.h - BugSplat native crash reporting, public C ABI (version 1).
 *
 * Design contract (see docs/ARCHITECTURE.md):
 *   - UTF-8 everywhere; all strings are copied on call and never retained.
 *   - Opaque handles; out-structs carry struct_size so the ABI can grow.
 *   - No exceptions cross this boundary; every fallible call returns bugsplat_result.
 *   - Everything after bugsplat_init() is thread-safe unless noted.
 *   - Capture, dump writing, the dialog and the upload all happen out of process
 *     (BugSplatMonitor + BugSplatReporter). A missing monitor or reporter is a
 *     packaging error reported by bugsplat_init(), never a silent degradation.
 *   - Attachments and attributes may be added, changed or removed at any time
 *     during the process lifetime; nothing is frozen at init.
 *
 * Copyright (c) 2026 BugSplat, LLC. MIT license.
 */
#ifndef BUGSPLAT_H
#define BUGSPLAT_H

#include <stddef.h>
#include <stdint.h>

#define BUGSPLAT_ABI_VERSION 1u
/* The SDK version these headers describe. The numeric parts compare in #if; the string keeps
 * any pre-release suffix. bugsplat_version_string() reports the loaded library's. */
#define BUGSPLAT_SDK_VERSION_MAJOR 10
#define BUGSPLAT_SDK_VERSION_MINOR 0
#define BUGSPLAT_SDK_VERSION_PATCH 0
#define BUGSPLAT_SDK_VERSION "10.0.0-dev"

/* ---- export / calling convention ----------------------------------------- */
#if defined(_WIN32)
#  define BUGSPLAT_CALL __cdecl
#  if defined(BUGSPLAT_STATIC)
#    define BUGSPLAT_API
#  elif defined(BUGSPLAT_EXPORTS)
#    define BUGSPLAT_API __declspec(dllexport)
#  else
#    define BUGSPLAT_API __declspec(dllimport)
#  endif
#else
#  define BUGSPLAT_CALL
#  if defined(BUGSPLAT_STATIC)
#    define BUGSPLAT_API
#  else
#    define BUGSPLAT_API __attribute__((visibility("default")))
#  endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ---- enums ---------------------------------------------------------------- */

/** Result of every fallible call. Values are stable across ABI version 1. */
typedef enum bugsplat_result {
  BUGSPLAT_OK = 0,
  BUGSPLAT_ERR_INVALID_ARGUMENT = 1,
  BUGSPLAT_ERR_ALREADY_INITIALIZED = 2,
  BUGSPLAT_ERR_NOT_INITIALIZED = 3,
  BUGSPLAT_ERR_MONITOR_NOT_FOUND = 4,   /**< BugSplatMonitor missing next to the app / in the framework. */
  BUGSPLAT_ERR_MONITOR_START_FAILED = 5,
  BUGSPLAT_ERR_REPORTER_NOT_FOUND = 6,  /**< BugSplatReporter missing (desktop platforms). */
  BUGSPLAT_ERR_IO = 7,
  BUGSPLAT_ERR_LIMIT_EXCEEDED = 8,      /**< 24 attachments, 64 attributes, 20 KB per value, 4 memory attachments of 16 MiB. */
  BUGSPLAT_ERR_UNSUPPORTED = 9,         /**< Not available on this platform / backend. */
  BUGSPLAT_ERR_NETWORK = 10,
  BUGSPLAT_ERR_HTTP = 11,               /**< See bugsplat_upload_result.http_status. */
  BUGSPLAT_ERR_REJECTED = 12,           /**< Server refused the report (size limit, throttling). */
  BUGSPLAT_ERR_CANCELLED = 13,          /**< User chose not to send. */
  BUGSPLAT_ERR_INTERNAL = 14,
  /** Windows: BugSplatMonitor runs below the application's integrity level (a uiAccess
   *  application), so crashes must go through Windows Error Reporting, and BugSplatWer.dll is
   *  missing or not on the RuntimeExceptionHelperModules allow-list. BugSplat.log names the
   *  registry value to add. */
  BUGSPLAT_ERR_WER_HELPER_REQUIRED = 15
} bugsplat_result;

/** What happens to a report once it exists in the store. */
typedef enum bugsplat_upload_policy {
  BUGSPLAT_UPLOAD_DIALOG = 0,  /**< Show the BugSplat dialog, then upload (desktop) / prompt next launch (mobile). */
  BUGSPLAT_UPLOAD_QUIET = 1,   /**< Upload without UI. */
  BUGSPLAT_UPLOAD_MANUAL = 2   /**< Leave reports pending; the app drains them with bugsplat_pending_reports(). */
} bugsplat_upload_policy;

/** How much of the process memory the dump carries. Size is enforced server-side at upload. */
typedef enum bugsplat_dump_type {
  BUGSPLAT_DUMP_NORMAL = 0,  /**< Threads, stacks, modules, exception (Crashpad default). */
  BUGSPLAT_DUMP_HEAP = 1,    /**< Plus private writable memory (CLR/GC/native heaps). */
  BUGSPLAT_DUMP_FULL = 2     /**< Every readable region. */
} bugsplat_dump_type;

/** Hang policy once the watchdog fires. */
typedef enum bugsplat_hang_policy {
  BUGSPLAT_HANG_REPORT = 0,                /**< Non-fatal: dump the live process, report, continue. */
  BUGSPLAT_HANG_REPORT_AND_TERMINATE = 1   /**< Fatal: report, offer Wait / Close, terminate on Close. */
} bugsplat_hang_policy;

/** What the in-process filter does after the monitor has written the dump. */
typedef enum bugsplat_crash_completion {
  BUGSPLAT_COMPLETION_EXIT = 0,
  BUGSPLAT_COMPLETION_TERMINATE = 1,
  BUGSPLAT_COMPLETION_CONTINUE_SEARCH = 2  /**< Let the next handler run (Windows). */
} bugsplat_crash_completion;

/** Structured (client-generated) report serialization. */
typedef enum bugsplat_report_format {
  BUGSPLAT_REPORT_XML = 0,   /**< BugSplat's existing bsCrashReport.xml schema. */
  BUGSPLAT_REPORT_JSON = 1   /**< 1:1 JSON mirror of the XML schema. */
} bugsplat_report_format;

/** Capability queries; answers depend on platform, backend and configuration. */
typedef enum bugsplat_capability {
  BUGSPLAT_CAP_OUT_OF_PROCESS = 1,
  BUGSPLAT_CAP_WER = 2,                 /**< Windows: BugSplatWer.dll registered and allow-listed. */
  BUGSPLAT_CAP_HANG_DETECTION = 3,
  BUGSPLAT_CAP_CRASH_DIALOG = 4,
  BUGSPLAT_CAP_ON_CRASH_CALLBACK = 5,   /**< Never on Apple platforms. */
  BUGSPLAT_CAP_FULL_MEMORY_DUMP = 6,    /**< Desktop only. */
  BUGSPLAT_CAP_DYNAMIC_ATTACHMENTS = 7,
  BUGSPLAT_CAP_CRASH_SIGNATURE = 8,
  BUGSPLAT_CAP_MEMORY_ATTACHMENTS = 9,  /**< bugsplat_add_memory_attachment() regions reach crash reports. */
  BUGSPLAT_CAP_BREADCRUMBS = 10,        /**< Breadcrumbs and log lines reach crash reports, not only in-process ones. */
  BUGSPLAT_CAP_REPLAY = 11      /**< bugsplat_replay_add_frame() frames reach crash reports, not only in-process ones. */
} bugsplat_capability;

typedef enum bugsplat_breadcrumb_level {
  BUGSPLAT_BREADCRUMB_DEBUG = 0,
  BUGSPLAT_BREADCRUMB_INFO = 1,
  BUGSPLAT_BREADCRUMB_WARNING = 2,
  BUGSPLAT_BREADCRUMB_ERROR = 3,
  BUGSPLAT_BREADCRUMB_FATAL = 4
} bugsplat_breadcrumb_level;

typedef enum bugsplat_log_level {
  BUGSPLAT_LOG_DEBUG = 0,
  BUGSPLAT_LOG_INFO = 1,
  BUGSPLAT_LOG_WARN = 2,
  BUGSPLAT_LOG_ERROR = 3
} bugsplat_log_level;

/* ---- opaque handles and out-structs -------------------------------------- */

typedef struct bugsplat_options bugsplat_options;
typedef struct bugsplat_report bugsplat_report;            /**< Structured report builder. */
typedef struct bugsplat_report_list bugsplat_report_list;  /**< Snapshot of pending reports. */

/** Filled by every upload. Free info_url with bugsplat_upload_result_free(). */
typedef struct bugsplat_upload_result {
  uint32_t struct_size;      /**< Set to sizeof(bugsplat_upload_result) before the call. */
  bugsplat_result result;
  int32_t http_status;       /**< Last HTTP status, 0 if none. */
  int64_t crash_id;          /**< 0 until the server accepted the report. */
  int64_t stack_key_id;      /**< 0 while the server is still processing. */
  char* info_url;            /**< Support-response URL, NULL if none; owned by the caller. */
} bugsplat_upload_result;

#define BUGSPLAT_UPLOAD_RESULT_INIT { (uint32_t)sizeof(bugsplat_upload_result), BUGSPLAT_OK, 0, 0, 0, NULL }

/**
 * Best-effort in-process crash callback. Runs on the faulting thread in the
 * crashing process where a hook exists (Windows, Linux, Android); never on
 * Apple platforms. Must be async-signal-safe; must not allocate, lock or call
 * back into bugsplat_*. Put state in attributes ahead of time instead.
 */
typedef void (BUGSPLAT_CALL *bugsplat_on_crash_fn)(void* user_data);
typedef void (BUGSPLAT_CALL *bugsplat_log_fn)(bugsplat_log_level level, const char* message, void* user_data);

/* ---- options -------------------------------------------------------------- */

BUGSPLAT_API bugsplat_options* BUGSPLAT_CALL bugsplat_options_new(const char* database,
                                                                    const char* app_name,
                                                                    const char* app_version);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_free(bugsplat_options* options);

BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_upload_policy(bugsplat_options*, bugsplat_upload_policy);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_store_dir(bugsplat_options*, const char* path);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_monitor_path(bugsplat_options*, const char* path);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_reporter_path(bugsplat_options*, const char* path);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_theme_dir(bugsplat_options*, const char* path);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_crash_type_id(bugsplat_options*, int32_t crash_type_id);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_dump_type(bugsplat_options*, bugsplat_dump_type);
/** Windows only: raw MINIDUMP_TYPE flags for the DbgHelp dump; overrides set_dump_type. */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_minidump_flags(bugsplat_options*, uint32_t minidump_type);
/** timeout_ms = 0 disables hang detection. */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_hang_detection(bugsplat_options*, int32_t timeout_ms, bugsplat_hang_policy);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_crash_completion(bugsplat_options*, bugsplat_crash_completion);
/** Windows only: guard SetUnhandledExceptionFilter against later replacement. Default on. */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_protect_exception_filter(bugsplat_options*, int enabled);
/** Open the support-response URL after a successful interactive upload. Default on (desktop), off (mobile). */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_open_support_url(bugsplat_options*, int enabled);
/** Compute crashSignature/crashHash before upload. Default on. */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_crash_signature(bugsplat_options*, int enabled);
/**
 * Hosts with their own signal handlers (.NET, Mono, JVM): defer to the previous handler first.
 * Linux and Android; on macOS it installs handlers for SIGSEGV, SIGBUS, SIGILL and SIGFPE that
 * send the fault to the monitor from the faulting thread (docs/platforms/macos.md).
 */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_chain_previous_signal_handlers(bugsplat_options*, int enabled);
/**
 * macOS hosts whose runtime takes its own faults on thread-level Mach exception ports (CoreCLR):
 * send a hardware fault to the monitor where it happens, not when the process dies of it. Not
 * for a host whose signal handler recovers from faults (Mono), whose faults would be reported as
 * crashes. Default off. See docs/platforms/macos.md and docs/ABI-CHANGES.md.
 */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_mach_fault_exceptions(bugsplat_options*, int enabled);
/**
 * macOS only: also hand a crash to Apple's crash reporter (ReportCrash) after the monitor has
 * dumped it, so macOS shows its "<App> quit unexpectedly" dialog and writes its .ips crash log
 * as well. Default off: the user sees BugSplat's dialog only. A no-op on other platforms and on
 * iOS/tvOS. See docs/platforms/macos.md and docs/ABI-CHANGES.md.
 */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_system_crash_reporter(bugsplat_options*, int enabled);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_on_crash(bugsplat_options*, bugsplat_on_crash_fn, void* user_data);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_logger(bugsplat_options*, bugsplat_log_fn, void* user_data);

/* Initial values; every one of these can be changed later with the bugsplat_set_* calls. */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_key(bugsplat_options*, const char* key);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_user(bugsplat_options*, const char* user);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_email(bugsplat_options*, const char* email);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_user_description(bugsplat_options*, const char* description);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_notes(bugsplat_options*, const char* notes);
/**
 * Environment is a first-class report property like user and email. The SDK fills it in
 * automatically with the OS and hardware it runs on, e.g. "Windows 11 (10.0.26200) x64",
 * "macOS 14.5 (23F79) arm64", "Android 14 (API 34) arm64-v8a; Google Pixel 8". Set it here
 * (or later with bugsplat_set_environment) to override the detected value.
 */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_environment(bugsplat_options*, const char* environment);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_attribute(bugsplat_options*, const char* name, const char* value);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_add_attachment(bugsplat_options*, const char* path);
/** As bugsplat_add_memory_attachment() from bugsplat_init(); invalid ones and any past 4 are dropped (logged). */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_add_memory_attachment(bugsplat_options*, const char* file_name,
                                                                        const void* data, size_t size);
/**
 * The SDK built on this library (e.g. "unity", "5.2.0"), named in the headers of
 * bugsplat-breadcrumbs.bsb and bugsplat-replay.bsr; each is cut to 16 bytes. NULL or "" keeps
 * "native" and the library's version. Entries and frames added before bugsplat_init() are kept.
 */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_sdk(bugsplat_options*, const char* name, const char* version);
/**
 * Breadcrumbs are on by default. enabled = 0 turns them off from bugsplat_init(): entries already
 * added are dropped and later calls return BUGSPLAT_ERR_UNSUPPORTED. breadcrumb_slots and log_slots
 * (1..4096; 0 keeps the defaults of 128 and 256) are how many of the latest entries each lane keeps.
 */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_options_set_breadcrumbs(bugsplat_options*, int enabled, uint32_t breadcrumb_slots,
                                                                  uint32_t log_slots);

/* ---- lifecycle ------------------------------------------------------------ */

/** Takes ownership of options (even on failure). Once per process. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_init(bugsplat_options* options);
BUGSPLAT_API int BUGSPLAT_CALL bugsplat_is_initialized(void);
BUGSPLAT_API int BUGSPLAT_CALL bugsplat_has_capability(bugsplat_capability capability);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_shutdown(void);

/* ---- dynamic metadata: any time, any thread ------------------------------- */

BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_key(const char* key);
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_user(const char* user);
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_email(const char* email);
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_user_description(const char* description);
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_notes(const char* notes);
/** Overrides the auto-detected environment; NULL restores detection. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_environment(const char* environment);
/** The environment string the SDK detected or was given; valid until the next set/shutdown. NULL before init. */
BUGSPLAT_API const char* BUGSPLAT_CALL bugsplat_get_environment(void);
/** value == NULL removes the attribute. Captured at the instant of the crash. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_attribute(const char* name, const char* value);
/** The file is copied into the report by the monitor right after the dump. Not callable from on_crash. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_add_attachment(const char* path);
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_remove_attachment(const char* path);
/**
 * Copies [data, data + size) raw into every report written from now on, as a file named file_name,
 * at the moment the report is written (the crash, a capture, bugsplat_report_post); nothing is
 * copied now. The memory must stay valid until bugsplat_remove_memory_attachment() and is read
 * without synchronisation, so its contents must be self-validating. file_name is a base name of
 * [A-Za-z0-9._-], at most 63 bytes; adding a name again replaces its region. At most 4 regions of
 * at most 16 MiB each (BUGSPLAT_ERR_LIMIT_EXCEEDED), separate from the 24 file attachments.
 * bugsplat-breadcrumbs.bsb is the SDK's own (BUGSPLAT_ERR_INVALID_ARGUMENT).
 * BUGSPLAT_ERR_UNSUPPORTED where bugsplat_has_capability(BUGSPLAT_CAP_MEMORY_ATTACHMENTS) is 0.
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_add_memory_attachment(const char* file_name, const void* data, size_t size);
/** Removing a name that is not registered returns BUGSPLAT_OK. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_remove_memory_attachment(const char* file_name);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_set_quiet_mode(int enabled);
/**
 * The dump type of crash and capture reports from now on, replacing the one the options gave.
 * Windows: raw flags from bugsplat_options_set_minidump_flags still take precedence, and a hang
 * report the window probe writes keeps the options' type. See docs/ABI-CHANGES.md.
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_dump_type(bugsplat_dump_type dump_type);
/**
 * Tags the next out-of-process dump of this process with a report kind (NULL or "" clears it).
 * Kinds ending in "-duplicate" (e.g. "managed-duplicate", set by the .NET binding after it has
 * posted the managed exception itself) are discarded by BugSplatMonitor instead of reported.
 * Added in ABI 1.1; see docs/ABI-CHANGES.md.
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_set_next_report_kind(const char* report_kind);

/* ---- breadcrumbs and replay: any thread, also before bugsplat_init() */

/*
 * Every report carries the latest breadcrumbs and log lines as bugsplat-breadcrumbs.bsb (left out
 * while nothing has been added), and the
 * latest frames of an active recording as bugsplat-replay.bsr: crashes, captures and hangs where
 * bugsplat_has_capability() reports BUGSPLAT_CAP_BREADCRUMBS / BUGSPLAT_CAP_REPLAY, and
 * structured reports, ASan reports and feedback everywhere. Entries added before bugsplat_init()
 * are kept. Strings are UTF-8 and copied; text that does not fit a slot (512 bytes in all) is cut.
 * A repeat of the lane's latest entry (same level, category, message and data) is folded into it
 * with a count. Not callable from a crash handler or on_crash. The two blobs use two of the memory
 * attachment table's entries, not the application's four.
 */

/** A breadcrumb in the "default" category at info level. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_add_breadcrumb(const char* message);
/**
 * category may be NULL ("default"; at most 64 bytes are kept). data_json is NULL or a compact JSON
 * object of string, number and boolean values, e.g. {"sku":"gems_100"}; it is dropped rather than
 * cut when it does not fit. BUGSPLAT_ERR_INVALID_ARGUMENT for a NULL message, an unknown level or
 * data_json that is not an object.
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_add_breadcrumb_ex(const char* category, bugsplat_breadcrumb_level level,
                                                                       const char* message, const char* data_json);
/**
 * A line from the application's logger, kept apart from breadcrumbs; category is its channel.
 * data_json is NULL or an object, as for bugsplat_add_breadcrumb_ex().
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_add_log_line(const char* category, bugsplat_breadcrumb_level level,
                                                                  const char* message, const char* data_json);
/**
 * The clock every breadcrumb and frame is stamped with, Unix microseconds UTC: the wall clock read
 * once, at the first use, plus monotonic time since. Engines that write their own replay ring
 * stamp frames with it so they line up with breadcrumbs.
 */
BUGSPLAT_API int64_t BUGSPLAT_CALL bugsplat_session_clock_us(void);
/**
 * Starts a replay recording: a ring of the latest slot_count frames (1..120, default 20)
 * of at most slot_capacity bytes each (4 KiB..1 MiB, a multiple of 64, default 96 KiB; 16 MiB in
 * all), captured every interval_ms (default 1000). max_width and max_height describe the frames
 * (0 if unknown). 0 picks a default. Calling it again starts a new recording. May wait for a
 * report being written; call it from a thread that can.
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_replay_begin(uint32_t slot_count, uint32_t slot_capacity, uint32_t interval_ms,
                                                                  uint32_t max_width, uint32_t max_height);
/**
 * Adds one encoded JPEG frame, replacing the oldest. capture_time_us is bugsplat_session_clock_us()
 * read when the frame was captured, before readback and encoding, so the frame lines up with
 * breadcrumbs; 0 means now, and so does a value that cannot come from that clock (negative or
 * later than now). BUGSPLAT_ERR_LIMIT_EXCEEDED when it is larger than a slot (re-encode it
 * smaller or skip it), BUGSPLAT_ERR_NOT_INITIALIZED without an active recording.
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_replay_add_frame(const void* jpeg, size_t size, uint32_t width, uint32_t height,
                                                                      int64_t capture_time_us);
/** Stops the recording; reports no longer carry it. May wait as bugsplat_replay_begin() does. */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_replay_end(void);

/* ---- reports that do not end the process ---------------------------------- */

/** Dump the live process out of process (Crashpad DumpWithoutCrash); flows like a crash. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_capture_report(void);
/**
 * bugsplat_capture_report() for a failure the host is about to end the process over, such as an
 * unhandled exception a managed runtime reports before it aborts: the report is stored with
 * reportKind "crash", not "capture". This call does not end the process. See docs/ABI-CHANGES.md.
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_capture_crash_report(void);

/**
 * Windows family only. Run the crash pipeline for an exception the host caught itself, in its own
 * top-level filter, __except block or fatal-error callback (exception_pointers is an
 * EXCEPTION_POINTERS*): the dump is written out of process and the report lands in the store
 * exactly as for an unhandled exception; the call does not return until that has happened.
 * Crashpad backend: on_crash and the crash completion mode apply as for an unhandled exception,
 * so with EXIT and TERMINATE the call never returns; with CONTINUE_SEARCH it returns BUGSPLAT_OK
 * and the next dump of this process is discarded as a re-report (see docs/API.md).
 * BUGSPLAT_ERR_NOT_INITIALIZED before bugsplat_init(), BUGSPLAT_ERR_INVALID_ARGUMENT for NULL or a
 * missing record, BUGSPLAT_ERR_UNSUPPORTED where the backend has no such entry point.
 */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_handle_exception(void* exception_pointers);

/** Structured report builder: for engines, script runtimes and managed code. */
BUGSPLAT_API bugsplat_report* BUGSPLAT_CALL bugsplat_report_new(bugsplat_report_format format);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_report_free(bugsplat_report*);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_report_set_platform(bugsplat_report*, const char* platform, const char* os);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_report_set_exception(bugsplat_report*, const char* code, const char* explanation);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_report_add_module(bugsplat_report*, const char* name, const char* path,
                                                            uint64_t base_address, uint64_t size,
                                                            const char* file_version, const char* product_version);
/** Returns the thread index to pass to bugsplat_report_add_frame. */
BUGSPLAT_API int32_t BUGSPLAT_CALL bugsplat_report_add_thread(bugsplat_report*, const char* thread_id, int is_crashing_thread);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_report_add_frame(bugsplat_report*, int32_t thread_index,
                                                           const char* function, const char* file, int32_t line,
                                                           const char* module, uint64_t address);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_report_add_register(bugsplat_report*, const char* name, const char* value);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_report_add_attachment(bugsplat_report*, const char* path);
/** Serializes, stores, applies the upload policy, uploads; blocks until done unless policy is MANUAL. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_report_post(bugsplat_report*, bugsplat_upload_result* out);

/** AddressSanitizer text report, as today's CreateAsanReport. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_post_asan_report(const char* asan_text, bugsplat_upload_result* out);

/** User feedback (crash type 36). attachments may be NULL when count is 0. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_post_feedback(const char* title, const char* description,
                                                                   const char* const* attachments, size_t attachment_count,
                                                                   bugsplat_upload_result* out);

/* ---- hang detection ------------------------------------------------------- */

/** For apps without a platform main loop the SDK can ping: call at least once per timeout. */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_heartbeat(void);
/** Watch the calling thread in addition to the main thread; name appears in the hang report. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_watch_thread(const char* name);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_unwatch_thread(void);

/* ---- pending reports: MANUAL policy, mobile drains, safety net ------------ */

BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_post_pending_reports_async(void);
BUGSPLAT_API bugsplat_report_list* BUGSPLAT_CALL bugsplat_pending_reports(void);
BUGSPLAT_API size_t BUGSPLAT_CALL bugsplat_report_list_count(const bugsplat_report_list*);
/** Folder path of the report; valid until the list is freed. */
BUGSPLAT_API const char* BUGSPLAT_CALL bugsplat_report_list_folder(const bugsplat_report_list*, size_t index);
/** The report's BugSplatCrashData.json text; valid until the list is freed. */
BUGSPLAT_API const char* BUGSPLAT_CALL bugsplat_report_list_json(const bugsplat_report_list*, size_t index);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_report_list_free(bugsplat_report_list*);
/** folder comes from bugsplat_report_list_folder(); any path that is not a report in this
 *  session's store is BUGSPLAT_ERR_INVALID_ARGUMENT. user/email/description may be NULL to keep
 *  the stored values. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_send_report(const char* folder, const char* user, const char* email,
                                                                 const char* description, bugsplat_upload_result* out);
/** Deletes the report. folder as for bugsplat_send_report(); nothing else is ever deleted. */
BUGSPLAT_API bugsplat_result BUGSPLAT_CALL bugsplat_discard_report(const char* folder);

/* ---- diagnostics and memory ---------------------------------------------- */

BUGSPLAT_API const char* BUGSPLAT_CALL bugsplat_version_string(void);   /**< BUGSPLAT_SDK_VERSION of the loaded library. */
BUGSPLAT_API uint32_t BUGSPLAT_CALL bugsplat_abi_version(void);
BUGSPLAT_API const char* BUGSPLAT_CALL bugsplat_log_file_path(void);    /**< NULL before init. */
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_free(void* p);
BUGSPLAT_API void BUGSPLAT_CALL bugsplat_upload_result_free(bugsplat_upload_result* result);

#ifdef __cplusplus
}  /* extern "C" */
#endif

#endif /* BUGSPLAT_H */
