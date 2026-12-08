#include "preview_render.h"

#include <cairo.h>
#include <fcntl.h>
#include <gdk/gdk.h>
#include <glib/gstdio.h>
#include <unistd.h>

#include "preview_spotlight.h"

static GQuark render_error_quark(void) {
  return g_quark_from_static_string("shaula-preview-render");
}

/* Copy and Save block the UI on this encode. GDK Pixbuf at level 2 is several
 * times faster than cairo_surface_write_to_png(). An opaque composite is
 * exported without its redundant alpha channel, as Cairo does.
 */
static gboolean write_surface_png(cairo_surface_t *surface, gboolean opaque,
                                  const char *path, GError **error) {
  cairo_surface_flush(surface);
  int width = cairo_image_surface_get_width(surface);
  int height = cairo_image_surface_get_height(surface);
  cairo_surface_t *source = cairo_image_surface_create_for_data(
      cairo_image_surface_get_data(surface),
      opaque ? CAIRO_FORMAT_RGB24 : CAIRO_FORMAT_ARGB32, width, height,
      cairo_image_surface_get_stride(surface));
  GdkPixbuf *pixbuf =
      gdk_pixbuf_get_from_surface(source, 0, 0, width, height);
  cairo_surface_destroy(source);
  if (pixbuf == NULL) {
    g_set_error(error, render_error_quark(), 4, "failed to read rendered image");
    return FALSE;
  }
  gboolean written =
      gdk_pixbuf_save(pixbuf, path, "png", error, "compression", "2", NULL);
  g_object_unref(pixbuf);
  return written;
}

/* Runtime boundary: render the current preview state into a temporary PNG used
 * by both copy and save. The output is the base image currently visible in the
 * canvas plus vector annotations and document effects in image coordinates.
 */
char *shaula_render_composited_png_temp(ShaulaPreviewState *state,
                                        GError **error) {
  if (state == NULL || state->document.image == NULL) {
    g_set_error(error, render_error_quark(), 1, "preview image is missing");
    return NULL;
  }

  int width = shaula_preview_image_width(state);
  int height = shaula_preview_image_height(state);
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
  if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
    g_set_error(error, render_error_quark(), 2, "failed to create render surface");
    cairo_surface_destroy(surface);
    return NULL;
  }

  cairo_t *cr = cairo_create(surface);
  cairo_set_source_rgba(cr, 0, 0, 0, 0);
  cairo_paint(cr);
  gdk_cairo_set_source_pixbuf(cr, state->document.image, 0, 0);
  cairo_paint(cr);

  cairo_save(cr);
  cairo_rectangle(cr, 0, 0, width, height);
  cairo_clip(cr);
  shaula_preview_draw_spotlight_effect(state, cr);
  for (guint i = 0; state->document.annotations != NULL && i < state->document.annotations->len;
       i++) {
    ShaulaAnnotation *annotation = g_ptr_array_index(state->document.annotations, i);
    gboolean selected = annotation->selected;
    annotation->selected = FALSE;
    shaula_annotation_draw(cr, annotation);
    annotation->selected = selected;
  }
  cairo_restore(cr);

  cairo_destroy(cr);

  char *path = NULL;
  int fd = -1;
  for (int attempt = 0; attempt < 100; attempt += 1) {
    guint token = g_random_int() & 0xffffffu;
    path = g_strdup_printf("%s/" SHAULA_PREVIEW_TEMP_PREFIX "%06x.png",
                           g_get_tmp_dir(), token);
    fd = g_open(path, O_CREAT | O_EXCL | O_WRONLY, 0600);
    if (fd >= 0)
      break;
    g_free(path);
    path = NULL;
  }

  if (path == NULL || fd < 0) {
    g_set_error(error, render_error_quark(), 3,
                "failed to create temporary PNG path");
    cairo_surface_destroy(surface);
    g_free(path);
    return NULL;
  }
  close(fd);

  gboolean written = write_surface_png(
      surface, !gdk_pixbuf_get_has_alpha(state->document.image), path, error);
  cairo_surface_destroy(surface);
  if (!written) {
    g_unlink(path);
    g_free(path);
    return NULL;
  }
  return path;
}
