#include "command.h"

#include "capabilities/runtime.h"
#include "cli/json.h"
#include "clipboard/clipboard.h"
#include "compositor/focused_output.h"
#include "compositor/wayland_session.h"
#include "config/config.h"
#include "errors/taxonomy.h"
#include "overlay/overlay_protocol.h"
#include "preview/preview_result.h"
#include "runtime/capture_state.h"
#include "runtime/helper_resolution.h"
#include "runtime/paths.h"
#include "runtime/process_exec.h"
#include "runtime/recent_captures.h"
#include "runtime/save_destination.h"

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef struct {
  gint32 x;
  gint32 y;
  guint32 width;
  guint32 height;
} CaptureGeometry;

typedef struct {
  char *path;
  char *output_name;
  gboolean cleanup;
  CaptureGeometry local_geometry;
  guint32 surface_width;
  guint32 surface_height;
} FrozenSource;

static void frozen_source_clear(FrozenSource *source) {
  if (source->cleanup && source->path != NULL)
    (void)g_unlink(source->path);
  g_clear_pointer(&source->path, g_free);
  g_clear_pointer(&source->output_name, g_free);
}
G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(FrozenSource, frozen_source_clear)

G_DEFINE_AUTOPTR_CLEANUP_FUNC(ShaulaCaptureStateSession,
                              shaula_capture_state_session_release)

typedef struct {
  const char *mode;
  gboolean json;
  gboolean copy;
  gboolean copy_explicit;
  gboolean save;
  gboolean save_explicit;
  gboolean preview;
  gboolean preview_explicit;
  gboolean headless;
  gboolean dry_run;
  gboolean simulate_cancel;
  gboolean no_notify;
  const char *output;
  const char *output_name;
  const char *geometry_text;
  const char *aspect;
  const char *region_mode;
} CaptureOptions;

typedef enum {
  SELECTION_OK,
  SELECTION_CANCELLED,
  SELECTION_UNAVAILABLE,
  SELECTION_TIMEOUT,
  SELECTION_PROTOCOL_INVALID,
} SelectionStatus;

typedef enum {
  BACKEND_OK,
  BACKEND_CANCELLED,
  BACKEND_TIMEOUT,
  BACKEND_UNAVAILABLE,
  BACKEND_FAILED,
} BackendStatus;

static ShaulaJsonSpan json_span(const char *value) {
  return (ShaulaJsonSpan){.data = (const guint8 *)value,
                          .length = value != NULL ? strlen(value) : 0};
}

static ShaulaErrorSpan error_span(const char *value) {
  return (ShaulaErrorSpan){.data = value, .length = strlen(value)};
}

static ShaulaRuntimePathSpan path_span(const char *value) {
  return (ShaulaRuntimePathSpan){.data = value, .length = strlen(value)};
}

static const char *json_bool(gboolean value) { return value ? "true" : "false"; }

static char *json_string(const char *value) {
  ShaulaJsonOwnedBytes output = {0};
  if (shaula_json_string_escape(json_span(value != NULL ? value : ""),
                                &output) != SHAULA_JSON_STATUS_OK)
    return NULL;
  char *copy = g_strndup((const char *)output.data, output.length);
  shaula_json_owned_bytes_clear(&output);
  return copy;
}

static char *json_timestamp(void) {
  ShaulaJsonOwnedBytes output = {0};
  if (shaula_json_timestamp_from_unix_seconds((gint64)time(NULL), &output) !=
      SHAULA_JSON_STATUS_OK)
    return NULL;
  char *copy = g_strndup((const char *)output.data, output.length);
  shaula_json_owned_bytes_clear(&output);
  return copy;
}

/* Set once options are parsed; usage and config errors stay stdout-only. */
static gboolean notify_failures = FALSE;

/* Best-effort and detached, so it never delays or changes the capture JSON. */
static void notify_detached(const char *summary, const char *body,
                            gboolean error) {
  char *argv[] = {"notify-send",
                  "--app-name=Shaula",
                  error ? "--expire-time=5000" : "--expire-time=2500",
                  error ? "--urgency=normal" : "--transient",
                  (char *)summary,
                  (char *)body,
                  NULL};
  (void)g_spawn_async(NULL, argv, NULL,
                      G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL |
                          G_SPAWN_STDERR_TO_DEV_NULL,
                      NULL, NULL, NULL, NULL);
}

/*
 * Shortcut and launcher captures have no visible stdout, so a failure the user
 * did not cause must also reach the desktop. Cancelling or pressing the
 * shortcut twice is not a failure.
 */
static int capture_error(const char *command, const char *code,
                         const char *message, const char *details) {
  if (notify_failures && !g_str_equal(code, "ERR_CLI_USAGE") &&
      !g_str_equal(code, "ERR_SELECTION_CANCELLED") &&
      !g_str_equal(code, "ERR_CAPTURE_IN_PROGRESS"))
    notify_detached("Could not capture screenshot", message, TRUE);
  const ShaulaErrorSpec *spec = shaula_error_taxonomy_spec_for(error_span(code));
  ShaulaJsonOwnedBytes output = {0};
  if (shaula_json_basic_error_build(
          (gint64)time(NULL), json_span(command), json_span(code),
          json_span(message), spec->retryable,
          json_span(details != NULL ? details : "{}"), &output) ==
      SHAULA_JSON_STATUS_OK) {
    (void)fwrite(output.data, 1, output.length, stdout);
    shaula_json_owned_bytes_clear(&output);
  }
  return spec->exit_code;
}

static ShaulaCapabilitiesEnvironment capabilities_environment(void) {
  return (ShaulaCapabilitiesEnvironment){
      .compositor =
          {
              .shaula_compositor = g_getenv("SHAULA_COMPOSITOR"),
              .niri_socket = g_getenv("NIRI_SOCKET"),
              .xdg_current_desktop = g_getenv("XDG_CURRENT_DESKTOP"),
              .xdg_session_desktop = g_getenv("XDG_SESSION_DESKTOP"),
              .wayland_display = g_getenv("WAYLAND_DISPLAY"),
          },
      .capture_backend = g_getenv("SHAULA_CAPTURE_BACKEND"),
      .capture_force_portal = g_getenv("SHAULA_CAPTURE_FORCE_PORTAL"),
      .grim_available = g_getenv("SHAULA_GRIM_AVAILABLE"),
      .portal_available = g_getenv("SHAULA_PORTAL_AVAILABLE"),
      .portal_window_capable = g_getenv("SHAULA_PORTAL_WINDOW_CAPABLE"),
  };
}

static gboolean env_flag(const char *name) {
  const char *value = g_getenv(name);
  return value != NULL &&
         (g_str_equal(value, "1") || g_ascii_strcasecmp(value, "true") == 0 ||
          g_ascii_strcasecmp(value, "yes") == 0);
}

static ShaulaAfterModeConfig mode_defaults(const ShaulaConfig *config,
                                           const char *mode) {
  if (g_str_equal(mode, "quick"))
    return config->quick;
  if (g_str_equal(mode, "area"))
    return config->area;
  if (g_str_equal(mode, "fullscreen") || g_str_equal(mode, "focused"))
    return config->fullscreen;
  if (g_str_equal(mode, "all-screens") || g_str_equal(mode, "all-in-one"))
    return config->all_screens;
  return (ShaulaAfterModeConfig){0};
}

/*
 * Parses the `--geometry` contract `<x>,<y> <width>x<height>` in full. Signs
 * other than a leading '-', extra whitespace, zero sizes, and 32-bit overflow
 * are rejected so callers can report ERR_CLI_USAGE before any capture starts.
 */
static gboolean parse_geometry(const char *text, CaptureGeometry *geometry) {
  g_autoptr(GRegex) pattern =
      g_regex_new("\\A(-?[0-9]+),(-?[0-9]+) ([0-9]+)x([0-9]+)\\z", G_REGEX_RAW,
                  0, NULL);
  g_autoptr(GMatchInfo) match = NULL;
  if (pattern == NULL || !g_regex_match(pattern, text, 0, &match))
    return FALSE;
  g_autofree char *x_text = g_match_info_fetch(match, 1);
  g_autofree char *y_text = g_match_info_fetch(match, 2);
  g_autofree char *width_text = g_match_info_fetch(match, 3);
  g_autofree char *height_text = g_match_info_fetch(match, 4);
  gint64 x = 0;
  gint64 y = 0;
  guint64 width = 0;
  guint64 height = 0;
  if (!g_ascii_string_to_signed(x_text, 10, G_MININT32, G_MAXINT32, &x, NULL) ||
      !g_ascii_string_to_signed(y_text, 10, G_MININT32, G_MAXINT32, &y, NULL) ||
      !g_ascii_string_to_unsigned(width_text, 10, 1, G_MAXUINT32, &width,
                                  NULL) ||
      !g_ascii_string_to_unsigned(height_text, 10, 1, G_MAXUINT32, &height,
                                  NULL))
    return FALSE;
  *geometry = (CaptureGeometry){.x = (gint32)x,
                                .y = (gint32)y,
                                .width = (guint32)width,
                                .height = (guint32)height};
  return TRUE;
}

static gboolean parse_options(int argc, char **argv, const ShaulaConfig *config,
                              CaptureOptions *options) {
  if (argc < 4)
    return FALSE;
  memset(options, 0, sizeof(*options));
  options->mode = argv[2];
  ShaulaAfterModeConfig defaults = mode_defaults(config, options->mode);
  options->copy = defaults.copy_to_clipboard;
  options->save = defaults.save_to_folder;
  options->preview = !defaults.skip_preview;
  options->region_mode = config->region_capture_mode;
  const char *region_override = g_getenv("SHAULA_REGION_CAPTURE_MODE");
  if (region_override != NULL && region_override[0] != '\0')
    options->region_mode = region_override;
  if (g_str_equal(options->mode, "previous-area") ||
      g_str_equal(options->mode, "window")) {
    options->copy = FALSE;
    options->save = FALSE;
    options->preview = FALSE;
  }

  for (int i = 3; i < argc; i++) {
    if (g_str_equal(argv[i], "--json"))
      options->json = TRUE;
    else if (g_str_equal(argv[i], "--copy"))
      options->copy = options->copy_explicit = TRUE;
    else if (g_str_equal(argv[i], "--no-copy"))
      options->copy = options->copy_explicit = FALSE;
    else if (g_str_equal(argv[i], "--save"))
      options->save = options->save_explicit = TRUE;
    else if (g_str_equal(argv[i], "--no-save"))
      options->save = options->save_explicit = FALSE;
    else if (g_str_equal(argv[i], "--headless"))
      options->headless = TRUE;
    else if (g_str_equal(argv[i], "--no-notify"))
      options->no_notify = TRUE;
    else if (g_str_equal(argv[i], "--preview"))
      options->preview = options->preview_explicit = TRUE;
    else if (g_str_equal(argv[i], "--no-preview"))
      options->preview = options->preview_explicit = FALSE;
    else if (g_str_equal(argv[i], "--dry-run"))
      options->dry_run = TRUE;
    else if (g_str_equal(argv[i], "--simulate-cancel"))
      options->simulate_cancel = TRUE;
    else if (g_str_equal(argv[i], "--frozen-region"))
      options->region_mode = "frozen";
    else if (g_str_equal(argv[i], "--region-mode") && i + 1 < argc)
      options->region_mode = argv[++i];
    else if (g_str_equal(argv[i], "--output") && i + 1 < argc)
      options->output = argv[++i];
    else if (g_str_equal(argv[i], "--output-name") && i + 1 < argc)
      options->output_name = argv[++i];
    else if (g_str_equal(argv[i], "--geometry") && i + 1 < argc)
      options->geometry_text = argv[++i];
    /* Accepted and ignored so `capture window --window-id <id>` still reports
     * ERR_CAPTURE_MODE_UNSUPPORTED instead of ERR_CLI_USAGE. */
    else if (g_str_equal(argv[i], "--window-id") && i + 1 < argc)
      i++;
    else if (g_str_equal(argv[i], "--aspect") && i + 1 < argc)
      options->aspect = argv[++i];
    else
      return FALSE;
  }
  if (!g_str_equal(options->region_mode, "live") &&
      !g_str_equal(options->region_mode, "frozen"))
    return FALSE;
  /* Applied after the loop so flag order never matters: only an explicit
   * --copy or --save survives, and configured defaults never do. The caller
   * rejects --preview with ERR_CLI_USAGE. */
  if (options->headless) {
    options->copy = options->copy_explicit;
    options->save = options->save_explicit;
    options->preview = FALSE;
    options->no_notify = TRUE;
  }
  if (options->dry_run)
    options->preview = FALSE;
  /* Configured folder saves belong to the direct path. With Preview open, its
   * Save, Save As, and Done actions own the durable file. */
  if (options->preview && !options->save_explicit)
    options->save = FALSE;
  return options->json;
}

static char *resolve_output(const CaptureOptions *options,
                            const ShaulaConfig *config) {
  if (options->output != NULL) {
    if (strstr(options->output, "::invalid::") != NULL)
      return NULL;
    /* History and notifications outlive this working directory, and grim would
     * read a bare "-" as stdout. */
    return g_canonicalize_filename(options->output, NULL);
  }
  g_autofree char *directory = NULL;
  if (options->save) {
    directory =
        shaula_save_directory_resolve(config->save_folder, TRUE, NULL);
    if (directory == NULL)
      return NULL;
  } else {
    directory = shaula_capture_state_capture_directory();
    if (directory == NULL)
      return NULL;
  }
  return shaula_save_unique_path_new(
      directory,
      options->save ? config->filename_template : SHAULA_SAVE_DEFAULT_TEMPLATE,
      NULL, NULL);
}

// Success notifications are detached so action handling cannot delay capture JSON.
static gboolean spawn_saved_notification(const char *path,
                                         gboolean include_thumbnail) {
  g_autofree char *self = shaula_executable_current_path();
  if (self == NULL)
    return FALSE;
  char *argv[] = {self, "notify", "__saved-action-listener", (char *)path,
                  include_thumbnail ? (char *)path : NULL, NULL};
  g_autoptr(GError) error = NULL;
  return g_spawn_async(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL,
                       &error);
}

static char *focused_output(void) {
  ShaulaFocusedOutputEnvironment environment = {
      .overlay_output_name = g_getenv("SHAULA_OVERLAY_OUTPUT_NAME"),
      .compositor = capabilities_environment().compositor,
  };
  ShaulaFocusedOutputResult result = {0};
  if (shaula_focused_output_resolve(&environment, &result) !=
          SHAULA_FOCUSED_OUTPUT_STATUS_OK ||
      !result.present) {
    shaula_focused_output_result_clear(&result);
    return NULL;
  }
  char *copy = g_strndup((const char *)result.name.data, result.name.length);
  shaula_focused_output_result_clear(&result);
  return copy;
}

/*
 * Execute one verified capture adapter and preserve portal cancellation,
 * timeout, unavailability, and generic failure as distinct outcomes. A
 * non-NULL output_name replaces focused-output resolution for native captures
 * and never falls back to another target. Without it, compositors that cannot
 * report focus capture every output instead of failing with
 * ERR_CAPTURE_BACKEND_UNAVAILABLE, and set *focus_unavailable so the wider
 * capture is reported as a warning.
 */
static BackendStatus execute_backend(const ShaulaRuntimeDecision *runtime,
                                     const char *mode,
                                     const CaptureGeometry *geometry,
                                     const char *output_name,
                                     const char *output,
                                     gboolean *focus_unavailable) {
  ShaulaEnvSpan backend_span =
      shaula_capabilities_backend_label(runtime->backend);
  g_autofree char *backend =
      g_strndup(backend_span.data, backend_span.length);
  g_autofree char *geometry_text =
      geometry != NULL
          ? g_strdup_printf("%d,%d %ux%u", geometry->x, geometry->y,
                            geometry->width, geometry->height)
          : NULL;
  const char *configured = g_getenv("SHAULA_RUNTIME_CAPTURE_HELPER");
  g_autofree char *portal_helper = NULL;
  g_autofree char *grim = NULL;
  g_autofree char *focus = NULL;
  char *arguments[10] = {0};
  int index = 0;

  if (configured != NULL && configured[0] != '\0') {
    arguments[index++] = (char *)configured;
    arguments[index++] = "--backend";
    arguments[index++] = backend;
    arguments[index++] = "--mode";
    arguments[index++] = (char *)mode;
    if (geometry_text != NULL) {
      arguments[index++] = "--geometry";
      arguments[index++] = geometry_text;
    } else if (output_name != NULL) {
      arguments[index++] = "--output-name";
      arguments[index++] = (char *)output_name;
    }
    arguments[index++] = "--output";
    arguments[index++] = (char *)output;
  } else if (runtime->backend == SHAULA_BACKEND_KIND_PORTAL_SCREENSHOT) {
    portal_helper = shaula_executable_resolve_helper(
        "SHAULA_PORTAL_SCREENSHOT_HELPER_BIN", "shaula-portal-screenshot");
    if (portal_helper == NULL)
      return BACKEND_UNAVAILABLE;
    arguments[index++] = portal_helper;
    arguments[index++] = "--backend";
    arguments[index++] = backend;
    arguments[index++] = "--mode";
    arguments[index++] = (char *)mode;
    arguments[index++] = "--output";
    arguments[index++] = (char *)output;
  } else {
    grim = shaula_executable_find_grim();
    if (grim == NULL)
      return BACKEND_UNAVAILABLE;
    arguments[index++] = grim;
    if (geometry_text != NULL) {
      arguments[index++] = "-g";
      arguments[index++] = geometry_text;
    } else if (g_str_equal(mode, "fullscreen") ||
               g_str_equal(mode, "focused")) {
      focus = output_name != NULL ? g_strdup(output_name) : focused_output();
      if (focus != NULL) {
        arguments[index++] = "-o";
        arguments[index++] = focus;
      } else {
        *focus_unavailable = TRUE;
      }
    }
    arguments[index++] = (char *)output;
  }
  arguments[index] = NULL;

  int exit_code = 0;
  if (shaula_process_run_sync((const char *const *)arguments, NULL, NULL, NULL,
                              &exit_code) != SHAULA_PROCESS_STATUS_OK)
    return BACKEND_UNAVAILABLE;
  if (exit_code == 0)
    return BACKEND_OK;
  if (runtime->backend == SHAULA_BACKEND_KIND_PORTAL_SCREENSHOT) {
    if (exit_code == 23)
      return BACKEND_TIMEOUT;
    if (exit_code == 30)
      return BACKEND_UNAVAILABLE;
    if (exit_code == 33)
      return BACKEND_CANCELLED;
    return BACKEND_FAILED;
  }
  return BACKEND_UNAVAILABLE;
}

/* Removes backgrounds left by killed captures. The caller holds the session
 * lock, so no live overlay can still be using one. */
static void remove_stale_backgrounds(const char *background_path) {
  g_autofree char *directory = g_path_get_dirname(background_path);
  g_autoptr(GDir) dir = g_dir_open(directory, 0, NULL);
  const char *name = NULL;
  while (dir != NULL && (name = g_dir_read_name(dir)) != NULL) {
    if (!g_str_has_prefix(name, "background-"))
      continue;
    g_autofree char *path = g_build_filename(directory, name, NULL);
    (void)g_unlink(path);
  }
}

/*
 * Captures the exact frame shown by a frozen overlay before the helper opens.
 * The user waits for this file, so it skips PNG compression: on a 1080p output
 * grim drops from about 250 ms to 25 ms.
 */
static gboolean prepare_frozen_source(FrozenSource *source) {
  const char *existing = g_getenv("SHAULA_OVERLAY_BACKGROUND_PATH");
  if (existing != NULL && existing[0] != '\0') {
    source->path = g_strdup(existing);
    source->cleanup = FALSE;
    return g_file_test(source->path, G_FILE_TEST_IS_REGULAR);
  }
  if (env_flag("SHAULA_OVERLAY_DISABLE_BACKGROUND"))
    return FALSE;
  source->path = shaula_capture_state_overlay_background_path(
      g_get_real_time() / 1000);
  if (source->path == NULL)
    return FALSE;
  remove_stale_backgrounds(source->path);
  source->cleanup = TRUE;
  g_autofree char *grim = shaula_executable_find_grim();
  if (grim == NULL)
    return FALSE;
  char *arguments[7] = {grim, "-l", "0", NULL, NULL, NULL, NULL};
  int index = 3;
  if (source->output_name != NULL) {
    arguments[index++] = "-o";
    arguments[index++] = source->output_name;
  }
  arguments[index++] = source->path;
  int exit_code = 0;
  return shaula_process_run_sync((const char *const *)arguments, NULL, NULL,
                                 NULL, &exit_code) ==
             SHAULA_PROCESS_STATUS_OK &&
         exit_code == 0;
}

static gboolean crop_frozen_source(const FrozenSource *source,
                                   const char *output) {
  if (source->path == NULL || source->surface_width == 0 ||
      source->surface_height == 0)
    return FALSE;
  g_autofree char *helper =
      shaula_executable_resolve_helper("SHAULA_CROP_HELPER_BIN",
                                       "shaula-crop-image");
  if (helper == NULL)
    return FALSE;
  g_autofree char *x = g_strdup_printf("%d", source->local_geometry.x);
  g_autofree char *y = g_strdup_printf("%d", source->local_geometry.y);
  g_autofree char *width =
      g_strdup_printf("%u", source->local_geometry.width);
  g_autofree char *height =
      g_strdup_printf("%u", source->local_geometry.height);
  g_autofree char *surface_width =
      g_strdup_printf("%u", source->surface_width);
  g_autofree char *surface_height =
      g_strdup_printf("%u", source->surface_height);
  char *arguments[] = {helper,       source->path, (char *)output,
                       x,            y,            width,
                       height,       surface_width, surface_height,
                       NULL};
  int exit_code = 0;
  return shaula_process_run_sync((const char *const *)arguments, NULL, NULL,
                                 NULL, &exit_code) ==
             SHAULA_PROCESS_STATUS_OK &&
         exit_code == 0;
}

/*
 * Portals return the whole desktop for a noninteractive request, so fullscreen
 * keeps only the active output. Returns FALSE when several outputs exist and the
 * active one is unknown (GNOME) or the image does not match the layout; the
 * caller then reports the wider capture as focused_output_unavailable.
 */
static gboolean crop_portal_to_active_output(const char *path) {
  g_auto(ShaulaWaylandSession) session = {0};
  if (g_getenv("SHAULA_COMPOSITOR") != NULL ||
      !shaula_wayland_session_probe(g_getenv("WAYLAND_DISPLAY"), &session) ||
      session.outputs->len <= 1U)
    return TRUE;
  g_autofree char *name = focused_output();
  const ShaulaWaylandOutput *active =
      shaula_wayland_session_find_output(&session, name);
  gint32 left = G_MAXINT32;
  gint32 top = G_MAXINT32;
  gint32 right = G_MININT32;
  gint32 bottom = G_MININT32;
  for (guint i = 0; i < session.outputs->len; i++) {
    const ShaulaWaylandOutput *output = g_ptr_array_index(session.outputs, i);
    left = MIN(left, output->x);
    top = MIN(top, output->y);
    right = MAX(right, output->x + output->width);
    bottom = MAX(bottom, output->y + output->height);
  }
  int image_width = 0;
  int image_height = 0;
  if (active == NULL || active->width <= 0 || active->height <= 0 ||
      gdk_pixbuf_get_file_info(path, &image_width, &image_height) == NULL)
    return FALSE;
  const double scale_x = (double)image_width / (double)(right - left);
  const double scale_y = (double)image_height / (double)(bottom - top);
  if (ABS(scale_x - scale_y) > 0.01 * scale_x)
    return FALSE;
  const FrozenSource desktop = {
      .path = (char *)path,
      .local_geometry = {.x = active->x - left,
                         .y = active->y - top,
                         .width = (guint32)active->width,
                         .height = (guint32)active->height},
      .surface_width = (guint32)(right - left),
      .surface_height = (guint32)(bottom - top),
  };
  return crop_frozen_source(&desktop, path);
}

/* Runs the interactive helper through its environment/stdout protocol. */
static SelectionStatus select_area(const CaptureOptions *options,
                                   FrozenSource *frozen,
                                   CaptureGeometry *geometry, char **action) {
  if (options->simulate_cancel)
    return SELECTION_CANCELLED;
  const char *test_mode = g_getenv("SHAULA_OVERLAY_HELPER_STDIO_TEST_MODE");
  if (test_mode != NULL) {
    if (g_str_equal(test_mode, "cancel") ||
        g_str_equal(test_mode, "interaction_cancel"))
      return SELECTION_CANCELLED;
    if (g_str_equal(test_mode, "timeout"))
      return SELECTION_TIMEOUT;
    if (g_str_equal(test_mode, "unavailable"))
      return SELECTION_UNAVAILABLE;
    if (g_str_equal(test_mode, "malformed"))
      return SELECTION_PROTOCOL_INVALID;
    *geometry =
        (CaptureGeometry){.x = 320, .y = 180, .width = 640, .height = 360};
    frozen->local_geometry = *geometry;
    frozen->surface_width = 1920;
    frozen->surface_height = 1080;
    *action = g_strdup("capture");
    return SELECTION_OK;
  }
  if (options->dry_run ||
      env_flag("SHAULA_CAPTURE_FORCE_NONINTERACTIVE_SELECTION")) {
    *geometry = (CaptureGeometry){.x = 100, .y = 100, .width = 400, .height = 300};
    frozen->local_geometry = *geometry;
    frozen->surface_width = 1920;
    frozen->surface_height = 1080;
    *action = g_strdup("capture");
    return SELECTION_OK;
  }

  g_autofree char *helper =
      shaula_executable_resolve_helper("SHAULA_OVERLAY_HELPER_BIN",
                                       "shaula-overlay");
  if (helper == NULL)
    return SELECTION_UNAVAILABLE;
  g_auto(GStrv) envp = g_get_environ();
  envp = shaula_overlay_launch_environment_apply(
      envp, g_str_equal(options->mode, "quick")
                ? SHAULA_OVERLAY_INTERACTION_QUICK
                : SHAULA_OVERLAY_INTERACTION_AREA,
      options->aspect, g_str_equal(options->region_mode, "frozen"),
      frozen->path, frozen->output_name);
  const char *arguments[] = {helper, NULL};
  g_autofree char *stdout_text = NULL;
  g_autofree char *stderr_text = NULL;
  int exit_code = 0;
  if (shaula_process_run_sync((const char *const *)arguments,
                              (const char *const *)envp, &stdout_text,
                              &stderr_text, &exit_code) !=
      SHAULA_PROCESS_STATUS_OK)
    return SELECTION_UNAVAILABLE;
  ShaulaOverlayOutcome outcome;
  shaula_overlay_outcome_init(&outcome);
  if (!shaula_overlay_outcome_parse(stdout_text, &outcome))
    return exit_code == 0 ? SELECTION_PROTOCOL_INVALID
                          : SELECTION_UNAVAILABLE;
  if (outcome.status == SHAULA_OVERLAY_OUTCOME_ERROR) {
    shaula_overlay_outcome_clear(&outcome);
    return SELECTION_UNAVAILABLE;
  }
  if (exit_code != 0) {
    shaula_overlay_outcome_clear(&outcome);
    return SELECTION_PROTOCOL_INVALID;
  }
  if (outcome.status == SHAULA_OVERLAY_OUTCOME_CANCEL) {
    shaula_overlay_outcome_clear(&outcome);
    return SELECTION_CANCELLED;
  }
  if (outcome.status != SHAULA_OVERLAY_OUTCOME_OK ||
      !outcome.has_geometry || outcome.local_geometry.x < 0 ||
      outcome.local_geometry.y < 0 || outcome.output_geometry.width <= 0 ||
      outcome.output_geometry.height <= 0) {
    shaula_overlay_outcome_clear(&outcome);
    return SELECTION_PROTOCOL_INVALID;
  }
  *geometry = (CaptureGeometry){.x = outcome.geometry.x,
                                .y = outcome.geometry.y,
                                .width = (guint32)outcome.geometry.width,
                                .height = (guint32)outcome.geometry.height};
  frozen->local_geometry =
      (CaptureGeometry){.x = outcome.local_geometry.x,
                        .y = outcome.local_geometry.y,
                        .width = (guint32)outcome.local_geometry.width,
                        .height = (guint32)outcome.local_geometry.height};
  frozen->surface_width = (guint32)outcome.output_geometry.width;
  frozen->surface_height = (guint32)outcome.output_geometry.height;
  *action = g_strdup(shaula_overlay_action_text(outcome.action));
  shaula_overlay_outcome_clear(&outcome);
  return SELECTION_OK;
}

static gboolean copy_png(const char *path) {
  return shaula_clipboard_publish_png_file(path) == SHAULA_CLIPBOARD_STATUS_OK;
}

static gboolean append_history(const char *path, guint width, guint height,
                               const char *backend, const char *timestamp) {
  /* These bytes separate records and fields in the history format. */
  if (strpbrk(path, "|\n") != NULL)
    return FALSE;
  g_autofree char *history_path = shaula_capture_state_history_path(1);
  if (history_path == NULL)
    return FALSE;
  g_autofree char *existing = NULL;
  gsize length = 0;
  (void)g_file_get_contents(history_path, &existing, &length, NULL);
  GString *contents = g_string_new(NULL);
  g_string_append_printf(contents, "%s|image/png|%u|%u|%s|%s\n", path, width,
                         height, backend, timestamp);
  if (existing != NULL) {
    g_auto(GStrv) lines = g_strsplit(existing, "\n", -1);
    for (guint i = 0, kept = 1; lines[i] != NULL && kept < 20; i++) {
      if (lines[i][0] == '\0')
        continue;
      g_string_append_printf(contents, "%s\n", lines[i]);
      kept++;
    }
  }
  gboolean ok = g_file_set_contents(history_path, contents->str,
                                    (gssize)contents->len, NULL);
  g_string_free(contents, TRUE);
  return ok;
}

static gboolean run_preview(const char *path, const ShaulaConfig *config,
                            gboolean copy_on_accept, char **action,
                            gboolean *copied, gboolean *saved,
                            char **saved_path) {
  g_autofree char *helper =
      shaula_executable_resolve_helper("SHAULA_PREVIEW_HELPER_BIN",
                                       "shaula-preview");
  if (helper == NULL)
    return FALSE;
  g_autofree char *self = shaula_executable_current_path();
  g_auto(GStrv) envp = g_get_environ();
  envp = g_environ_setenv(envp, "SHAULA_BIN", self != NULL ? self : "shaula",
                          TRUE);
  envp = g_environ_setenv(envp, "SHAULA_PREVIEW_COPY_ON_ACCEPT",
                          copy_on_accept ? "1" : "0", TRUE);
  envp = shaula_config_preview_environment_apply(envp, config);
  const char *arguments[] = {helper, path, NULL};
  g_autofree char *stdout_text = NULL;
  g_autofree char *stderr_text = NULL;
  int exit_code = 0;
  if (shaula_process_run_sync((const char *const *)arguments,
                              (const char *const *)envp, &stdout_text,
                              &stderr_text, &exit_code) !=
          SHAULA_PROCESS_STATUS_OK ||
      exit_code != 0 || stdout_text == NULL)
    return FALSE;
  ShaulaPreviewResult result;
  shaula_preview_result_init(&result);
  if (shaula_preview_result_parse(
          (ShaulaPreviewResultSpan){.data = (const guint8 *)stdout_text,
                                    .length = strlen(stdout_text)},
          &result) != SHAULA_PREVIEW_RESULT_STATUS_OK) {
    shaula_preview_result_clear(&result);
    return FALSE;
  }
  ShaulaPreviewResultSpan token = shaula_preview_action_token(result.action);
  *action = g_strndup((const char *)token.data, token.length);
  *copied = result.copied;
  *saved = result.saved;
  if (result.saved_path.data != NULL)
    *saved_path = g_strndup((const char *)result.saved_path.data,
                            result.saved_path.length);
  shaula_preview_result_clear(&result);
  return TRUE;
}

static int write_dry_run(const CaptureOptions *options,
                         const CaptureGeometry *geometry) {
  g_autofree char *timestamp = json_timestamp();
  const char *selection_mode = options->aspect != NULL ? "fixed-aspect" : "freeform";
  g_autofree char *aspect =
      options->aspect != NULL ? json_string(options->aspect) : g_strdup("null");
  g_print(
      "{\"ok\":true,\"contract_version\":\"1.0.0\",\"command\":"
      "\"capture %s\",\"timestamp\":\"%s\",\"selection\":{\"mode\":"
      "\"%s\",\"aspect\":%s,\"geometry\":{\"x\":%d,\"y\":%d,"
      "\"width\":%u,\"height\":%u},\"cancelled\":false},\"preview\":{"
      "\"attempted\":false,\"ok\":false,\"error\":null},\"warnings\":[]}\n",
      options->mode, timestamp, selection_mode, aspect, geometry->x, geometry->y,
      geometry->width, geometry->height);
  return 0;
}

int shaula_capture_command_run(int argc, char **argv) {
  ShaulaConfig config;
  g_autofree char *config_path = shaula_config_path_new();
  ShaulaConfigStatus config_status =
      shaula_config_load(config_path, &config, NULL);
  if (config_status == SHAULA_CONFIG_STATUS_INVALID)
    return capture_error("capture", "ERR_CONFIG_INVALID",
                         "invalid configuration file", "{}");
  if (config_status == SHAULA_CONFIG_STATUS_UNREADABLE)
    return capture_error("capture", "ERR_CONFIG_UNREADABLE",
                         "configuration file is unreadable", "{}");

  CaptureOptions options;
  if (!parse_options(argc, argv, &config, &options))
    return capture_error(
        "capture", "ERR_CLI_USAGE",
        "usage: shaula capture <quick|area|fullscreen|all-screens|"
        "previous-area> --json [flags]; see `shaula --help`",
        "{}");
  notify_failures =
      config.notifications_errors && !options.no_notify && !options.dry_run;
  g_autofree char *command = g_strdup_printf("capture %s", options.mode);
  const gboolean area_mode = g_str_equal(options.mode, "area") ||
                             g_str_equal(options.mode, "quick");
  const gboolean previous_mode = g_str_equal(options.mode, "previous-area");
  const gboolean fullscreen_mode = g_str_equal(options.mode, "fullscreen") ||
                                   g_str_equal(options.mode, "focused");
  const gboolean all_mode = g_str_equal(options.mode, "all-screens") ||
                            g_str_equal(options.mode, "all-in-one");
  const gboolean window_mode = g_str_equal(options.mode, "window");
  if (!area_mode && !previous_mode && !fullscreen_mode && !all_mode &&
      !window_mode)
    return capture_error(command, "ERR_CLI_USAGE", "unsupported capture mode",
                         "{}");
  if (options.output_name != NULL &&
      (!fullscreen_mode || options.output_name[0] == '\0'))
    return capture_error(command, "ERR_CLI_USAGE",
                         "--output-name requires fullscreen or focused mode "
                         "and a non-empty output name",
                         "{\"flag\":\"--output-name\"}");
  CaptureGeometry geometry = {0};
  const gboolean explicit_geometry = options.geometry_text != NULL;
  if (explicit_geometry &&
      (!area_mode || !parse_geometry(options.geometry_text, &geometry)))
    return capture_error(command, "ERR_CLI_USAGE",
                         "--geometry requires area or quick mode and a value "
                         "like \"X,Y WxH\"",
                         "{\"flag\":\"--geometry\"}");
  /* --headless must never wait for a person, so these fail before the session
   * lock, the overlay, or Preview are touched. */
  if (options.headless && options.preview_explicit)
    return capture_error(command, "ERR_CLI_USAGE",
                         "--headless cannot be combined with --preview",
                         "{\"flag\":\"--headless\"}");
  if (options.headless && area_mode && !explicit_geometry && !options.dry_run)
    return capture_error(
        command, "ERR_CLI_USAGE",
        "--headless requires --geometry for area or quick capture",
        "{\"flag\":\"--headless\"}");

  ShaulaCapabilitiesEnvironment environment = capabilities_environment();
  ShaulaRuntimeDecision runtime = {0};
  if (shaula_capabilities_resolve(&environment, &runtime) !=
      SHAULA_CAPABILITIES_STATUS_OK)
    return capture_error(command, "ERR_UNKNOWN_UNMAPPED",
                         "capability resolution failed", "{}");
  if (!runtime.compositor_supported)
    return capture_error(command, "ERR_UNSUPPORTED_COMPOSITOR",
                         "unsupported compositor for shaula v1", "{}");
  if (!runtime.capture_route_available)
    return capture_error(
        command, "ERR_CAPTURE_BACKEND_UNAVAILABLE",
        "no usable Wayland capture route is available",
        "{\"required\":\"grim on a compatible compositor or a Screenshot portal\"}");
  const gboolean portal_backend =
      shaula_capabilities_uses_portal_backend(runtime) == 1;
  /* Any portal request may open a permission prompt or picker. */
  if (portal_backend && options.headless)
    return capture_error(
        command, "ERR_CAPTURE_MODE_UNSUPPORTED",
        "--headless is unavailable for portal capture",
        "{\"backend\":\"portal-screenshot\",\"flag\":\"--headless\"}");
  /* The Screenshot portal cannot target an output or region. Failing here keeps
   * automation from silently receiving a different capture or a picker. */
  if (portal_backend && options.output_name != NULL)
    return capture_error(
        command, "ERR_CAPTURE_MODE_UNSUPPORTED",
        "--output-name is unavailable for portal capture",
        "{\"backend\":\"portal-screenshot\",\"flag\":\"--output-name\"}");
  if (portal_backend && explicit_geometry)
    return capture_error(
        command, "ERR_CAPTURE_MODE_UNSUPPORTED",
        "--geometry is unavailable for portal capture",
        "{\"backend\":\"portal-screenshot\",\"flag\":\"--geometry\"}");
  if (previous_mode &&
      shaula_capabilities_previous_area_supported(runtime) != 1)
    return capture_error(command, "ERR_CAPTURE_MODE_UNSUPPORTED",
                         "previous-area is unavailable for portal capture",
                         "{\"backend\":\"portal-screenshot\"}");
  const char *support_mode = area_mode || previous_mode
                                 ? "area"
                                 : (all_mode ? "all-screens" : options.mode);
  if (shaula_capabilities_mode_supported(
          runtime.capture,
          (ShaulaEnvSpan){.data = support_mode,
                          .length = strlen(support_mode)}) != 1)
    return capture_error(command, "ERR_CAPTURE_MODE_UNSUPPORTED",
                         "capture mode is unsupported by runtime capabilities",
                         "{}");

  g_autoptr(ShaulaCaptureStateSession) session = NULL;
  ShaulaCaptureStateStatus session_status =
      shaula_capture_state_session_acquire(&session);
  if (session_status == SHAULA_CAPTURE_STATE_STATUS_BUSY)
    return capture_error(command, "ERR_CAPTURE_IN_PROGRESS",
                         "another capture is already in progress", "{}");
  if (session_status != SHAULA_CAPTURE_STATE_STATUS_OK)
    return capture_error(command, "ERR_OUTPUT_PATH_INVALID",
                         "capture runtime state is unavailable", "{}");

  g_auto(FrozenSource) frozen = {0};
  g_autofree char *confirm_action = NULL;
  if (area_mode && !portal_backend && !explicit_geometry) {
    /* Live and frozen overlays both need the output: it anchors the surface and
     * offsets the selection into global coordinates for grim. */
    if (!options.dry_run)
      frozen.output_name = focused_output();
    if (g_str_equal(options.region_mode, "frozen") &&
        !options.dry_run &&
        (g_getenv("SHAULA_OVERLAY_HELPER_STDIO_TEST_MODE") == NULL ||
         g_getenv("SHAULA_OVERLAY_BACKGROUND_PATH") != NULL) &&
        !prepare_frozen_source(&frozen)) {
      return capture_error(command, "ERR_CAPTURE_BACKEND_UNAVAILABLE",
                           "frozen capture source unavailable", "{}");
    }
    SelectionStatus status =
        select_area(&options, &frozen, &geometry, &confirm_action);
    if (status != SELECTION_OK) {
      g_autofree char *details =
          g_strdup_printf("{\"mode\":\"%s\"}", options.mode);
      if (status == SELECTION_TIMEOUT)
        return capture_error(command, "ERR_OVERLAY_TIMEOUT",
                             "overlay helper timed out", details);
      if (status == SELECTION_UNAVAILABLE)
        return capture_error(command, "ERR_OVERLAY_UNAVAILABLE",
                             "overlay helper is unavailable", details);
      if (status == SELECTION_PROTOCOL_INVALID)
        return capture_error(command, "ERR_OVERLAY_PROTOCOL_INVALID",
                             "overlay helper produced invalid protocol payload",
                             details);
      return capture_error(command, "ERR_SELECTION_CANCELLED",
                           "selection was cancelled by user", details);
    }
  } else if (area_mode && options.simulate_cancel) {
    return capture_error(command, "ERR_SELECTION_CANCELLED",
                         "selection was cancelled by user",
                         "{\"backend\":\"portal-screenshot\"}");
  } else if (previous_mode) {
    gint32 present = 0;
    ShaulaCaptureStateGeometry previous = {0};
    if (shaula_capture_state_previous_load(&present, &previous) !=
            SHAULA_CAPTURE_STATE_STATUS_OK ||
        !present) {
      return capture_error(command, "ERR_PREVIOUS_AREA_UNAVAILABLE",
                           "previous area is unavailable", "{}");
    }
    geometry = (CaptureGeometry){.x = previous.x,
                                 .y = previous.y,
                                 .width = previous.width,
                                 .height = previous.height};
  }

  if (options.dry_run && (area_mode || previous_mode)) {
    return write_dry_run(&options, &geometry);
  }

  if (confirm_action != NULL && g_str_equal(confirm_action, "copy")) {
    options.copy = TRUE;
    options.preview = FALSE;
  } else if (confirm_action != NULL && g_str_equal(confirm_action, "save")) {
    options.save = TRUE;
    options.preview = FALSE;
  }

  g_autofree char *output = resolve_output(&options, &config);
  if (output == NULL ||
      shaula_runtime_path_ensure_parent(path_span(output)) !=
          SHAULA_RUNTIME_PATH_STATUS_OK) {
    return capture_error(command, "ERR_OUTPUT_PATH_INVALID",
                         "output path is not writable", "{}");
  }
  if (env_flag("SHAULA_INJECT_UNKNOWN_FAILURE")) {
    return capture_error(command, "ERR_UNKNOWN_UNMAPPED",
                         "injected unknown failure", "{}");
  }

  const char *backend_mode = area_mode || previous_mode ? "area" : options.mode;
  gboolean focus_unavailable = FALSE;
  const gint64 capture_started = g_get_monotonic_time();
  BackendStatus backend_status =
      area_mode && frozen.path != NULL
          ? (crop_frozen_source(&frozen, output) ? BACKEND_OK
                                                : BACKEND_UNAVAILABLE)
          : execute_backend(&runtime, backend_mode,
                            !portal_backend && (area_mode || previous_mode)
                                ? &geometry
                                : NULL,
                            options.output_name, output, &focus_unavailable);
  if (backend_status != BACKEND_OK) {
    if (backend_status == BACKEND_CANCELLED)
      return capture_error(command, "ERR_SELECTION_CANCELLED",
                           "portal selection was cancelled by user",
                           "{\"backend\":\"portal-screenshot\"}");
    if (backend_status == BACKEND_TIMEOUT)
      return capture_error(command, "ERR_IPC_TIMEOUT",
                           "portal screenshot request timed out",
                           "{\"backend\":\"portal-screenshot\"}");
    if (backend_status == BACKEND_FAILED)
      return capture_error(command, "ERR_UNKNOWN_UNMAPPED",
                           "portal screenshot request failed",
                           "{\"backend\":\"portal-screenshot\"}");
    return capture_error(command, "ERR_CAPTURE_BACKEND_UNAVAILABLE",
                         "capture backend unavailable", "{}");
  }

  if (portal_backend && fullscreen_mode)
    focus_unavailable = !crop_portal_to_active_output(output);

  g_autoptr(GError) image_error = NULL;
  g_autoptr(GdkPixbuf) image = gdk_pixbuf_new_from_file(output, &image_error);
  if (image == NULL) {
    return capture_error(command, "ERR_CAPTURE_BACKEND_UNAVAILABLE",
                         "capture backend did not produce a valid PNG", "{}");
  }
  const gint64 latency_ms = (g_get_monotonic_time() - capture_started) / 1000;
  guint width = (guint)gdk_pixbuf_get_width(image);
  guint height = (guint)gdk_pixbuf_get_height(image);

  /* Explicit regions are programmatic; previous-area belongs to the user. */
  if ((area_mode || previous_mode) && !explicit_geometry &&
      runtime.backend != SHAULA_BACKEND_KIND_PORTAL_SCREENSHOT) {
    (void)shaula_capture_state_previous_store(
        (ShaulaCaptureStateGeometry){.x = geometry.x,
                                     .y = geometry.y,
                                     .width = geometry.width,
                                     .height = geometry.height});
  }

  gboolean clipboard_ok = options.copy ? copy_png(output) : FALSE;
  ShaulaEnvSpan backend_span = shaula_capabilities_backend_label(runtime.backend);
  g_autofree char *backend =
      frozen.path != NULL ? g_strdup("frozen-source")
                          : g_strndup(backend_span.data, backend_span.length);
  g_autofree char *capture_timestamp = json_timestamp();
  /* Headless captures skip both stores by design, so neither counts as a
   * partial result or adds a warning. */
  gboolean history_ok =
      options.headless ||
      append_history(output, width, height, backend, capture_timestamp);
  gboolean recent_ok =
      options.headless || shaula_recent_captures_register(output, NULL);

  g_clear_pointer(&session, shaula_capture_state_session_release);

  gboolean preview_attempted = options.preview;
  gboolean preview_ok = FALSE;
  gboolean preview_copied = FALSE;
  gboolean preview_saved = FALSE;
  g_autofree char *preview_action = NULL;
  g_autofree char *preview_saved_path = NULL;
  if (options.copy && !clipboard_ok && notify_failures)
    notify_detached("Could not copy screenshot", "Copy failed", TRUE);
  if (!options.no_notify && config.notifications_success) {
    if (options.save)
      (void)spawn_saved_notification(output, config.notifications_thumbnails);
    else if (clipboard_ok && !options.preview)
      notify_detached("Screenshot captured",
                      "You can paste the image from the clipboard.", FALSE);
  }
  if (options.preview)
    preview_ok = run_preview(output, &config, options.copy, &preview_action,
                             &preview_copied, &preview_saved,
                             &preview_saved_path);

  g_autofree char *path_json = json_string(output);
  g_autofree char *backend_json = json_string(backend);
  g_autofree char *preview_action_json =
      preview_action != NULL ? json_string(preview_action) : g_strdup("null");
  g_autofree char *preview_saved_path_json = preview_saved_path != NULL
                                                 ? json_string(preview_saved_path)
                                                 : g_strdup("null");
  gboolean partial = (options.copy && !clipboard_ok) ||
                     (preview_attempted && !preview_ok) || !history_ok ||
                     !recent_ok;
  GString *warnings = g_string_new("[");
  gboolean warning = FALSE;
  if (options.copy && !clipboard_ok) {
    g_string_append(warnings, "\"clipboard_unavailable\"");
    warning = TRUE;
  }
  if (!history_ok) {
    if (warning)
      g_string_append_c(warnings, ',');
    g_string_append(warnings, "\"history_unavailable\"");
    warning = TRUE;
  }
  if (!recent_ok) {
    if (warning)
      g_string_append_c(warnings, ',');
    g_string_append(warnings, "\"recent_captures_unavailable\"");
    warning = TRUE;
  }
  if (focus_unavailable) {
    if (warning)
      g_string_append_c(warnings, ',');
    g_string_append(warnings, "\"focused_output_unavailable\"");
    warning = TRUE;
  }
  if (shaula_capabilities_uses_portal_backend(runtime) == 1) {
    if (warning)
      g_string_append_c(warnings, ',');
    g_string_append(warnings, "\"portal_fallback\"");
  }
  g_string_append_c(warnings, ']');

  g_print(
      "{\"ok\":true,\"contract_version\":\"1.0.0\",\"command\":"
      "\"capture %s\",\"timestamp\":\"%s\",\"mode\":\"%s\","
      "\"path\":%s,\"mime\":\"image/png\",\"dimensions\":{\"width\":%u,"
      "\"height\":%u},\"backend_used\":%s,\"latency_ms\":%" G_GINT64_FORMAT ","
      "\"degraded\":%s,\"saved\":{\"ok\":%s,\"path\":%s,\"error\":null},"
      "\"clipboard\":{\"ok\":%s,\"error\":null},\"preview\":{"
      "\"attempted\":%s,\"ok\":%s,\"error\":null,\"action\":%s,"
      "\"copied\":%s,\"saved\":%s,\"saved_path\":%s},\"partial\":%s,"
      "\"result\":{\"mode\":\"%s\",\"path\":%s,\"mime\":\"image/png\","
      "\"dimensions\":{\"width\":%u,\"height\":%u},\"backend_used\":%s,"
      "\"latency_ms\":%" G_GINT64_FORMAT ",\"saved\":{\"ok\":%s,\"path\":%s},"
      "\"clipboard\":{\"ok\":%s},\"preview\":{\"attempted\":%s,\"ok\":%s,"
      "\"error\":null,\"action\":%s,\"copied\":%s,\"saved\":%s,"
      "\"saved_path\":%s}},\"warnings\":%s}\n",
      options.mode, capture_timestamp, options.mode, path_json, width, height,
      backend_json, latency_ms,
      json_bool(shaula_capabilities_degraded_backend(runtime) == 1),
      json_bool(options.save), options.save ? path_json : "null",
      json_bool(options.copy && clipboard_ok), json_bool(preview_attempted),
      json_bool(preview_ok), preview_action_json, json_bool(preview_copied),
      json_bool(preview_saved), preview_saved_path_json, json_bool(partial),
      options.mode, path_json, width, height, backend_json, latency_ms,
      json_bool(options.save), options.save ? path_json : "null",
      json_bool(options.copy && clipboard_ok), json_bool(preview_attempted),
      json_bool(preview_ok), preview_action_json, json_bool(preview_copied),
      json_bool(preview_saved), preview_saved_path_json, warnings->str);
  g_string_free(warnings, TRUE);
  return 0;
}
