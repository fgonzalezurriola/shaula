#include "previous_area_store.h"

#include "paths.h"

#include <string.h>

gboolean shaula_previous_area_store(const char *path,
                                    ShaulaCaptureStateGeometry geometry) {
  if (shaula_runtime_path_ensure_parent((ShaulaRuntimePathSpan){
          .data = path, .length = strlen(path)}) !=
      SHAULA_RUNTIME_PATH_STATUS_OK)
    return FALSE;
  g_autofree char *line =
      g_strdup_printf("%d|%d|%u|%u\n", geometry.x, geometry.y, geometry.width,
                      geometry.height);
  return g_file_set_contents(path, line, -1, NULL);
}

gboolean shaula_previous_area_load(const char *path,
                                   ShaulaCaptureStateGeometry *out_geometry) {
  g_autofree char *line = NULL;
  gsize length = 0;
  if (!g_file_get_contents(path, &line, &length, NULL) || length == 0 ||
      strlen(line) != length || line[length - 1] != '\n')
    return FALSE;
  line[length - 1] = '\0';

  g_auto(GStrv) fields = g_strsplit(line, "|", -1);
  gint64 x = 0;
  gint64 y = 0;
  guint64 width = 0;
  guint64 height = 0;
  if (g_strv_length(fields) != 4 ||
      !g_ascii_string_to_signed(fields[0], 10, G_MININT32, G_MAXINT32, &x,
                                NULL) ||
      !g_ascii_string_to_signed(fields[1], 10, G_MININT32, G_MAXINT32, &y,
                                NULL) ||
      !g_ascii_string_to_unsigned(fields[2], 10, 1, G_MAXUINT32, &width,
                                  NULL) ||
      !g_ascii_string_to_unsigned(fields[3], 10, 1, G_MAXUINT32, &height, NULL))
    return FALSE;
  *out_geometry = (ShaulaCaptureStateGeometry){.x = (gint32)x,
                                               .y = (gint32)y,
                                               .width = (guint32)width,
                                               .height = (guint32)height};
  return TRUE;
}
