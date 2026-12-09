#define _GNU_SOURCE

#include "compositor/wayland_session.h"

#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <poll.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

/* A healthy compositor answers in single-digit milliseconds. The limits keep a
 * frozen one from blocking the CLI. */
#define PROBE_TIMEOUT_US (2 * G_USEC_PER_SEC)
#define ACTIVE_OUTPUT_TIMEOUT_US (G_USEC_PER_SEC / 2)

typedef struct {
  struct wl_output *proxy;
  struct zxdg_output_v1 *xdg;
  ShaulaWaylandOutput info;
  gint32 mode_width;
  gint32 mode_height;
  gint32 transform;
  gint32 integer_scale;
  gboolean has_logical_size;
} BoundOutput;

typedef struct {
  struct wl_display *display;
  struct wl_registry *registry;
  struct wl_compositor *compositor;
  struct wl_shm *shm;
  struct zwlr_layer_shell_v1 *layer_shell;
  struct zxdg_output_manager_v1 *xdg_output_manager;
  GPtrArray *outputs;
  gboolean wlr_screencopy;
  gboolean ext_image_copy_manager;
  gboolean ext_output_source_manager;
  /* Active-output probe state. */
  gboolean configured;
  gboolean closed;
  struct wl_output *entered;
} Connection;

static void output_geometry(void *data, struct wl_output *proxy, int32_t x,
                            int32_t y, int32_t physical_width,
                            int32_t physical_height, int32_t subpixel,
                            const char *make, const char *model,
                            int32_t transform) {
  (void)proxy;
  (void)physical_width;
  (void)physical_height;
  (void)subpixel;
  (void)make;
  (void)model;
  BoundOutput *output = data;
  output->info.x = x;
  output->info.y = y;
  output->transform = transform;
}

static void output_mode(void *data, struct wl_output *proxy, uint32_t flags,
                        int32_t width, int32_t height, int32_t refresh) {
  (void)proxy;
  (void)refresh;
  BoundOutput *output = data;
  if ((flags & WL_OUTPUT_MODE_CURRENT) != 0U) {
    output->mode_width = width;
    output->mode_height = height;
  }
}

static void output_done(void *data, struct wl_output *proxy) {
  (void)data;
  (void)proxy;
}

static void output_scale(void *data, struct wl_output *proxy, int32_t factor) {
  (void)proxy;
  ((BoundOutput *)data)->integer_scale = factor;
}

static void output_name(void *data, struct wl_output *proxy, const char *name) {
  (void)proxy;
  g_set_str(&((BoundOutput *)data)->info.name, name);
}

static void output_description(void *data, struct wl_output *proxy,
                               const char *description) {
  (void)data;
  (void)proxy;
  (void)description;
}

static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
    .name = output_name,
    .description = output_description,
};

static void xdg_output_position(void *data, struct zxdg_output_v1 *proxy,
                                int32_t x, int32_t y) {
  (void)proxy;
  BoundOutput *output = data;
  output->info.x = x;
  output->info.y = y;
}

static void xdg_output_size(void *data, struct zxdg_output_v1 *proxy,
                            int32_t width, int32_t height) {
  (void)proxy;
  BoundOutput *output = data;
  output->info.width = width;
  output->info.height = height;
  output->has_logical_size = width > 0 && height > 0;
}

static void xdg_output_done(void *data, struct zxdg_output_v1 *proxy) {
  (void)data;
  (void)proxy;
}

/* Compositors with wl_output older than version 4 only name outputs here. */
static void xdg_output_name(void *data, struct zxdg_output_v1 *proxy,
                            const char *name) {
  (void)proxy;
  BoundOutput *output = data;
  if (output->info.name == NULL)
    output->info.name = g_strdup(name);
}

static void xdg_output_description(void *data, struct zxdg_output_v1 *proxy,
                                   const char *description) {
  (void)data;
  (void)proxy;
  (void)description;
}

static const struct zxdg_output_v1_listener xdg_output_listener = {
    .logical_position = xdg_output_position,
    .logical_size = xdg_output_size,
    .done = xdg_output_done,
    .name = xdg_output_name,
    .description = xdg_output_description,
};

static void bound_output_free(gpointer data) {
  BoundOutput *output = data;
  if (output->xdg != NULL)
    zxdg_output_v1_destroy(output->xdg);
  wl_output_destroy(output->proxy);
  g_free(output->info.name);
  g_free(output);
}

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface,
                            uint32_t version) {
  Connection *connection = data;
  if (g_str_equal(interface, wl_output_interface.name)) {
    BoundOutput *output = g_new0(BoundOutput, 1);
    output->integer_scale = 1;
    output->proxy = wl_registry_bind(registry, name, &wl_output_interface,
                                     MIN(version, 4U));
    wl_output_add_listener(output->proxy, &output_listener, output);
    g_ptr_array_add(connection->outputs, output);
  } else if (g_str_equal(interface, zxdg_output_manager_v1_interface.name)) {
    connection->xdg_output_manager = wl_registry_bind(
        registry, name, &zxdg_output_manager_v1_interface, MIN(version, 3U));
  } else if (g_str_equal(interface, wl_compositor_interface.name)) {
    connection->compositor =
        wl_registry_bind(registry, name, &wl_compositor_interface, 1U);
  } else if (g_str_equal(interface, wl_shm_interface.name)) {
    connection->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1U);
  } else if (g_str_equal(interface, zwlr_layer_shell_v1_interface.name)) {
    connection->layer_shell =
        wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, 1U);
  } else if (g_str_equal(interface, "zwlr_screencopy_manager_v1")) {
    connection->wlr_screencopy = TRUE;
  } else if (g_str_equal(interface, "ext_image_copy_capture_manager_v1")) {
    connection->ext_image_copy_manager = TRUE;
  } else if (g_str_equal(interface,
                         "ext_output_image_capture_source_manager_v1")) {
    connection->ext_output_source_manager = TRUE;
  }
}

/* A short-lived connection ignores hotplug; the next command probes again. */
static void registry_global_remove(void *data, struct wl_registry *registry,
                                   uint32_t name) {
  (void)data;
  (void)registry;
  (void)name;
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

/* Dispatches until *done is set. FALSE means timeout or a lost connection. */
static gboolean dispatch_until(struct wl_display *display, const gboolean *done,
                               gint64 deadline) {
  while (!*done) {
    while (wl_display_prepare_read(display) != 0) {
      if (wl_display_dispatch_pending(display) < 0)
        return FALSE;
    }
    if (*done) {
      wl_display_cancel_read(display);
      return TRUE;
    }
    const gint64 remaining = deadline - g_get_monotonic_time();
    struct pollfd descriptor = {.fd = wl_display_get_fd(display),
                                .events = POLLIN};
    const gboolean flushed =
        wl_display_flush(display) >= 0 || errno == EAGAIN;
    const int ready =
        flushed && remaining > 0
            ? poll(&descriptor, 1, (int)((remaining + 999) / 1000))
            : 0;
    if (ready <= 0) {
      wl_display_cancel_read(display);
      if (ready < 0 && errno == EINTR)
        continue;
      return FALSE;
    }
    if (wl_display_read_events(display) < 0 ||
        wl_display_dispatch_pending(display) < 0)
      return FALSE;
  }
  return TRUE;
}

static void sync_done(void *data, struct wl_callback *callback,
                      uint32_t serial) {
  (void)callback;
  (void)serial;
  *(gboolean *)data = TRUE;
}

static const struct wl_callback_listener sync_listener = {.done = sync_done};

static gboolean roundtrip(struct wl_display *display, gint64 deadline) {
  gboolean done = FALSE;
  struct wl_callback *callback = wl_display_sync(display);
  if (callback == NULL)
    return FALSE;
  wl_callback_add_listener(callback, &sync_listener, &done);
  const gboolean ok = dispatch_until(display, &done, deadline);
  wl_callback_destroy(callback);
  return ok;
}

static void connection_close(Connection *connection) {
  if (connection->display == NULL)
    return;
  g_clear_pointer(&connection->outputs, g_ptr_array_unref);
  if (connection->xdg_output_manager != NULL)
    zxdg_output_manager_v1_destroy(connection->xdg_output_manager);
  /* Version 1 has no destroy request, so only the local proxy is released. */
  if (connection->layer_shell != NULL)
    zwlr_layer_shell_v1_destroy(connection->layer_shell);
  if (connection->shm != NULL)
    wl_shm_destroy(connection->shm);
  if (connection->compositor != NULL)
    wl_compositor_destroy(connection->compositor);
  if (connection->registry != NULL)
    wl_registry_destroy(connection->registry);
  wl_display_disconnect(connection->display);
  *connection = (Connection){0};
}

/* Compositors without xdg-output report physical modes; derive logical ones. */
static void finish_output(BoundOutput *output) {
  const gboolean rotated = output->transform % 2 != 0;
  const gint32 pixel_width =
      rotated ? output->mode_height : output->mode_width;
  const gint32 pixel_height =
      rotated ? output->mode_width : output->mode_height;
  const gint32 scale = MAX(output->integer_scale, 1);
  if (!output->has_logical_size) {
    output->info.width = pixel_width / scale;
    output->info.height = pixel_height / scale;
  }
  output->info.scale = output->info.width > 0 && pixel_width > 0
                           ? (double)pixel_width / (double)output->info.width
                           : (double)scale;
}

static gboolean connection_open(const char *display_name, gint64 deadline,
                                Connection *connection) {
  *connection = (Connection){0};
  if (display_name == NULL)
    return FALSE;
  connection->display = wl_display_connect(display_name);
  if (connection->display == NULL)
    return FALSE;
  connection->outputs = g_ptr_array_new_with_free_func(bound_output_free);
  connection->registry = wl_display_get_registry(connection->display);
  wl_registry_add_listener(connection->registry, &registry_listener,
                           connection);
  if (!roundtrip(connection->display, deadline)) {
    connection_close(connection);
    return FALSE;
  }
  for (guint i = 0;
       connection->xdg_output_manager != NULL && i < connection->outputs->len;
       i++) {
    BoundOutput *output = g_ptr_array_index(connection->outputs, i);
    output->xdg = zxdg_output_manager_v1_get_xdg_output(
        connection->xdg_output_manager, output->proxy);
    zxdg_output_v1_add_listener(output->xdg, &xdg_output_listener, output);
  }
  if (!roundtrip(connection->display, deadline)) {
    connection_close(connection);
    return FALSE;
  }
  for (guint i = 0; i < connection->outputs->len; i++)
    finish_output(g_ptr_array_index(connection->outputs, i));
  return TRUE;
}

static void wayland_output_free(gpointer data) {
  ShaulaWaylandOutput *output = data;
  g_free(output->name);
  g_free(output);
}

gboolean shaula_wayland_session_probe(const char *display_name,
                                      ShaulaWaylandSession *session) {
  g_return_val_if_fail(session != NULL, FALSE);
  *session = (ShaulaWaylandSession){0};
  Connection connection;
  if (!connection_open(display_name, g_get_monotonic_time() + PROBE_TIMEOUT_US,
                       &connection))
    return FALSE;
  session->wlr_screencopy = connection.wlr_screencopy;
  session->ext_image_copy = connection.ext_image_copy_manager &&
                            connection.ext_output_source_manager;
  session->layer_shell = connection.layer_shell != NULL;
  session->outputs = g_ptr_array_new_with_free_func(wayland_output_free);
  for (guint i = 0; i < connection.outputs->len; i++) {
    const BoundOutput *bound = g_ptr_array_index(connection.outputs, i);
    ShaulaWaylandOutput *output = g_new(ShaulaWaylandOutput, 1);
    *output = bound->info;
    output->name = g_strdup(bound->info.name);
    g_ptr_array_add(session->outputs, output);
  }
  connection_close(&connection);
  return TRUE;
}

void shaula_wayland_session_clear(ShaulaWaylandSession *session) {
  if (session == NULL)
    return;
  g_clear_pointer(&session->outputs, g_ptr_array_unref);
  *session = (ShaulaWaylandSession){0};
}

const ShaulaWaylandOutput *
shaula_wayland_session_find_output(const ShaulaWaylandSession *session,
                                   const char *name) {
  for (guint i = 0; session->outputs != NULL && i < session->outputs->len; i++) {
    const ShaulaWaylandOutput *output = g_ptr_array_index(session->outputs, i);
    if (name != NULL && g_strcmp0(output->name, name) == 0)
      return output;
  }
  return NULL;
}

static void layer_surface_configure(void *data,
                                    struct zwlr_layer_surface_v1 *surface,
                                    uint32_t serial, uint32_t width,
                                    uint32_t height) {
  (void)width;
  (void)height;
  zwlr_layer_surface_v1_ack_configure(surface, serial);
  ((Connection *)data)->configured = TRUE;
}

static void layer_surface_closed(void *data,
                                 struct zwlr_layer_surface_v1 *surface) {
  (void)surface;
  /* Wakes whichever wait is active; `closed` then discards the result. */
  Connection *connection = data;
  connection->closed = TRUE;
  connection->configured = TRUE;
}

static const struct zwlr_layer_surface_v1_listener layer_surface_listener = {
    .configure = layer_surface_configure,
    .closed = layer_surface_closed,
};

typedef struct {
  Connection *connection;
  gboolean done;
} EnterWait;

static void surface_enter(void *data, struct wl_surface *surface,
                          struct wl_output *output) {
  (void)surface;
  EnterWait *wait = data;
  if (wait->connection->entered == NULL)
    wait->connection->entered = output;
  wait->done = TRUE;
}

static void surface_leave(void *data, struct wl_surface *surface,
                          struct wl_output *output) {
  (void)data;
  (void)surface;
  (void)output;
}

static const struct wl_surface_listener surface_listener = {
    .enter = surface_enter,
    .leave = surface_leave,
};

/* memfd pages start zeroed, which is one fully transparent ARGB pixel. */
static struct wl_buffer *transparent_pixel(struct wl_shm *shm) {
  const int descriptor = memfd_create("shaula-pixel", MFD_CLOEXEC);
  if (descriptor < 0)
    return NULL;
  struct wl_buffer *buffer = NULL;
  if (ftruncate(descriptor, 4) == 0) {
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, descriptor, 4);
    buffer = wl_shm_pool_create_buffer(pool, 0, 1, 1, 4, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
  }
  (void)close(descriptor);
  return buffer;
}

static const char *probe_active_output(Connection *connection,
                                       gint64 deadline) {
  if (connection->layer_shell == NULL || connection->compositor == NULL ||
      connection->shm == NULL)
    return NULL;
  struct wl_buffer *buffer = transparent_pixel(connection->shm);
  if (buffer == NULL)
    return NULL;
  EnterWait wait = {.connection = connection};
  struct wl_surface *surface =
      wl_compositor_create_surface(connection->compositor);
  wl_surface_add_listener(surface, &surface_listener, &wait);
  /* The overlay layer matters: scene-graph compositors send no `enter` for a
   * surface hidden behind another one. */
  struct zwlr_layer_surface_v1 *layer = zwlr_layer_shell_v1_get_layer_surface(
      connection->layer_shell, surface, NULL,
      ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "shaula-active-output");
  zwlr_layer_surface_v1_add_listener(layer, &layer_surface_listener,
                                     connection);
  zwlr_layer_surface_v1_set_size(layer, 1, 1);
  zwlr_layer_surface_v1_set_exclusive_zone(layer, -1);
  struct wl_region *no_input =
      wl_compositor_create_region(connection->compositor);
  wl_surface_set_input_region(surface, no_input);
  wl_region_destroy(no_input);
  wl_surface_commit(surface);

  if (dispatch_until(connection->display, &connection->configured, deadline) &&
      !connection->closed) {
    wl_surface_attach(surface, buffer, 0, 0);
    wl_surface_damage(surface, 0, 0, 1, 1);
    wl_surface_commit(surface);
    (void)dispatch_until(connection->display, &wait.done, deadline);
  }
  zwlr_layer_surface_v1_destroy(layer);
  wl_surface_destroy(surface);
  wl_buffer_destroy(buffer);
  /* Unmapped before the caller captures the screen. */
  (void)roundtrip(connection->display, deadline);

  for (guint i = 0; i < connection->outputs->len; i++) {
    const BoundOutput *output = g_ptr_array_index(connection->outputs, i);
    if (connection->entered != NULL && output->proxy == connection->entered)
      return output->info.name;
  }
  return NULL;
}

char *shaula_wayland_session_active_output(const char *display_name) {
  const gint64 deadline = g_get_monotonic_time() + ACTIVE_OUTPUT_TIMEOUT_US;
  Connection connection;
  if (!connection_open(display_name, deadline, &connection))
    return NULL;
  const char *name = NULL;
  if (connection.outputs->len == 1U) {
    const BoundOutput *only = g_ptr_array_index(connection.outputs, 0);
    name = only->info.name;
  } else if (connection.outputs->len > 1U) {
    name = probe_active_output(&connection, deadline);
  }
  char *copy = g_strdup(name);
  connection_close(&connection);
  return copy;
}
