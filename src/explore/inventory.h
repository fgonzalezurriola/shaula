#ifndef SHAULA_EXPLORE_INVENTORY_H
#define SHAULA_EXPLORE_INVENTORY_H

#include <glib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  char *result_json;
  gboolean outputs_available;
  gboolean windows_available;
} ShaulaExploreInventory;

void shaula_explore_inventory_init(ShaulaExploreInventory *inventory);
void shaula_explore_inventory_clear(ShaulaExploreInventory *inventory);

/*
 * Builds the normalized read-only desktop inventory used by `shaula explore`.
 * Niri IPC describes outputs, workspaces, and windows. Every other compositor,
 * and any Niri failure, lists outputs through standard Wayland and leaves
 * workspaces and windows empty. Missing data is advisory: the *_available flags
 * let callers emit stable warnings. A NULL display_name skips Wayland.
 */
gboolean shaula_explore_inventory_build(const char *compositor_kind,
                                         const char *compositor_label,
                                         const char *display_name,
                                         const char *focused_output_name,
                                         gboolean brief,
                                         ShaulaExploreInventory *inventory);

#ifdef __cplusplus
}
#endif

#endif
