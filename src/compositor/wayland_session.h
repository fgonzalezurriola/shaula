#ifndef SHAULA_COMPOSITOR_WAYLAND_SESSION_H
#define SHAULA_COMPOSITOR_WAYLAND_SESSION_H

#include <glib.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Logical (scale-independent) position and size in the global layout. */
typedef struct {
  char *name;
  gint32 x;
  gint32 y;
  gint32 width;
  gint32 height;
  double scale;
} ShaulaWaylandOutput;

typedef struct {
  /* zwlr_screencopy_manager_v1: every grim release can capture. */
  gboolean wlr_screencopy;
  /* ext-image-copy-capture-v1 with output sources: needs grim 1.5+. */
  gboolean ext_image_copy;
  gboolean layer_shell;
  /* ShaulaWaylandOutput elements, in compositor order. */
  GPtrArray *outputs;
} ShaulaWaylandSession;

/*
 * Asks the compositor which protocols and outputs it offers, so capture routing
 * never depends on a desktop name. Returns FALSE when display_name is NULL or
 * the compositor does not answer within the timeout; callers then fall back to
 * name-based classification. Clear a TRUE result with
 * shaula_wayland_session_clear().
 */
gboolean shaula_wayland_session_probe(const char *display_name,
                                      ShaulaWaylandSession *session);
void shaula_wayland_session_clear(ShaulaWaylandSession *session);
G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(ShaulaWaylandSession,
                                 shaula_wayland_session_clear)

/* Borrowed output with that exact name, or NULL. */
const ShaulaWaylandOutput *
shaula_wayland_session_find_output(const ShaulaWaylandSession *session,
                                   const char *name);

/*
 * Returns the output the compositor considers active, or NULL. With several
 * outputs it maps an invisible 1x1 layer surface without choosing an output and
 * reads where the compositor placed it, which works on every layer-shell
 * compositor without its private IPC.
 */
char *shaula_wayland_session_active_output(const char *display_name);

#ifdef __cplusplus
}
#endif

#endif
