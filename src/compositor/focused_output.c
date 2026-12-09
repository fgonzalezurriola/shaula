#include "compositor/focused_output.h"

#include "compositor/wayland_session.h"
#include "runtime/env.h"
#include "runtime/process_exec.h"

#include <glib.h>
#include <json-glib/json-glib.h>
#include <string.h>

/* Returns a borrowed string owned by the parsed document, or NULL. */
typedef const char *(*FocusedOutputSelector)(JsonNode *root);

static const char *focused_output_name_member(JsonObject *object) {
  JsonNode *node = json_object_get_member(object, "name");
  if (node == NULL || json_node_get_value_type(node) != G_TYPE_STRING)
    return NULL;
  return json_node_get_string(node);
}

static const char *focused_output_select_niri(JsonNode *root) {
  return JSON_NODE_HOLDS_OBJECT(root)
             ? focused_output_name_member(json_node_get_object(root))
             : NULL;
}

/*
 * Sway and Hyprland both report an array of outputs with `name` and `focused`.
 * Every item is validated even after a match, so a payload with an unexpected
 * shape is advisory absence instead of a guess.
 */
static const char *focused_output_select_from_array(JsonNode *root) {
  if (!JSON_NODE_HOLDS_ARRAY(root))
    return NULL;

  JsonArray *outputs = json_node_get_array(root);
  const char *selected = NULL;
  for (guint index = 0; index < json_array_get_length(outputs); index++) {
    JsonNode *item = json_array_get_element(outputs, index);
    if (!JSON_NODE_HOLDS_OBJECT(item))
      return NULL;
    JsonObject *output = json_node_get_object(item);
    const char *name = focused_output_name_member(output);
    JsonNode *focused = json_object_get_member(output, "focused");
    if (name == NULL ||
        (focused != NULL && json_node_get_value_type(focused) != G_TYPE_BOOLEAN))
      return NULL;
    if (selected == NULL && name[0] != '\0' && focused != NULL &&
        json_node_get_boolean(focused))
      selected = name;
  }
  return selected;
}

static ShaulaFocusedOutputStatus focused_output_copy_name(
    const uint8_t *data, size_t length, ShaulaFocusedOutputResult *result) {
  uint8_t *copy;

  if (length == 0U) {
    return SHAULA_FOCUSED_OUTPUT_STATUS_OK;
  }
  if (length == G_MAXSIZE) {
    return SHAULA_FOCUSED_OUTPUT_STATUS_OUT_OF_MEMORY;
  }
  copy = g_try_malloc(length + 1U);
  if (copy == NULL) {
    return SHAULA_FOCUSED_OUTPUT_STATUS_OUT_OF_MEMORY;
  }
  memcpy(copy, data, length);
  copy[length] = 0U;
  result->present = 1;
  result->name.data = copy;
  result->name.length = length;
  return SHAULA_FOCUSED_OUTPUT_STATUS_OK;
}

/* Process, JSON, and type failures are advisory absence, never ERR_* errors. */
static ShaulaFocusedOutputStatus focused_output_run_probe(
    const char *const *arguments, size_t stdout_limit,
    FocusedOutputSelector select_name, ShaulaFocusedOutputResult *result) {
  ShaulaProcessOutput output = {0};
  ShaulaFocusedOutputStatus status = SHAULA_FOCUSED_OUTPUT_STATUS_OK;

  if (shaula_process_run(arguments, NULL, stdout_limit, 1024U, &output) ==
          SHAULA_PROCESS_STATUS_OK &&
      output.term_kind == SHAULA_PROCESS_TERM_EXITED &&
      output.term_value == 0U && output.stdout_bytes.length != 0U) {
    g_autoptr(JsonParser) parser = json_parser_new();
    /* Whitespace-only input parses successfully but has no root node. */
    JsonNode *root =
        json_parser_load_from_data(parser,
                                   (const char *)output.stdout_bytes.data,
                                   (gssize)output.stdout_bytes.length, NULL)
            ? json_parser_get_root(parser)
            : NULL;
    const char *name = root != NULL ? select_name(root) : NULL;
    if (name != NULL)
      status = focused_output_copy_name((const uint8_t *)name, strlen(name),
                                        result);
  }
  shaula_process_output_clear(&output);
  return status;
}

static gboolean focused_span_ascii_equal_case_insensitive(ShaulaEnvSpan value,
                                                           const char *literal) {
  return value.data != NULL && value.length == strlen(literal) &&
         g_ascii_strncasecmp(value.data, literal, value.length) == 0;
}

/* Private IPC wins where it exists because it reports keyboard focus. */
static ShaulaFocusedOutputStatus focused_output_probe_ipc(
    ShaulaCompositorDetection compositor, ShaulaFocusedOutputResult *result) {
  static const char *const niri_argv[] = {
      "niri", "msg", "-j", "focused-output", NULL,
  };
  static const char *const sway_argv[] = {
      "swaymsg", "-t", "get_outputs", "-r", NULL,
  };
  static const char *const hyprland_argv[] = {
      "hyprctl", "monitors", "-j", NULL,
  };

  if (compositor.kind == SHAULA_COMPOSITOR_KIND_NIRI) {
    return focused_output_run_probe(niri_argv, 8192U,
                                    focused_output_select_niri, result);
  }
  if (focused_span_ascii_equal_case_insensitive(compositor.label, "sway")) {
    return focused_output_run_probe(sway_argv, 65536U,
                                    focused_output_select_from_array, result);
  }
  if (focused_span_ascii_equal_case_insensitive(compositor.label, "hyprland")) {
    return focused_output_run_probe(hyprland_argv, 65536U,
                                    focused_output_select_from_array, result);
  }
  return SHAULA_FOCUSED_OUTPUT_STATUS_OK;
}

void shaula_focused_output_result_init(ShaulaFocusedOutputResult *result) {
  if (result == NULL) {
    return;
  }
  result->present = 0;
  result->name.data = NULL;
  result->name.length = 0U;
}

void shaula_focused_output_result_clear(ShaulaFocusedOutputResult *result) {
  if (result == NULL) {
    return;
  }
  g_free(result->name.data);
  shaula_focused_output_result_init(result);
}

ShaulaFocusedOutputStatus shaula_focused_output_resolve(
    const ShaulaFocusedOutputEnvironment *environment,
    ShaulaFocusedOutputResult *out_result) {
  ShaulaEnvSpan override = {0};
  ShaulaCompositorDetection compositor = {0};
  ShaulaFocusedOutputStatus status = SHAULA_FOCUSED_OUTPUT_STATUS_OK;

  if (out_result == NULL) {
    return SHAULA_FOCUSED_OUTPUT_STATUS_INVALID_ARGUMENT;
  }
  shaula_focused_output_result_clear(out_result);
  if (environment == NULL) {
    return SHAULA_FOCUSED_OUTPUT_STATUS_INVALID_ARGUMENT;
  }

  if (shaula_env_value_trimmed(environment->overlay_output_name, &override) ==
      SHAULA_ENV_STATUS_VALID) {
    return focused_output_copy_name((const uint8_t *)override.data,
                                    override.length, out_result);
  }

  g_auto(ShaulaWaylandSession) session = {0};
  const gboolean probed =
      shaula_env_value_trimmed(environment->compositor.shaula_compositor,
                               &override) != SHAULA_ENV_STATUS_VALID &&
      shaula_wayland_session_probe(environment->compositor.wayland_display,
                                   &session);
  if ((!probed || session.outputs->len > 1U) &&
      shaula_compositor_detect(&environment->compositor, &compositor) ==
          SHAULA_COMPOSITOR_STATUS_OK) {
    status = focused_output_probe_ipc(compositor, out_result);
  }
  if (!probed || status != SHAULA_FOCUSED_OUTPUT_STATUS_OK) {
    return status;
  }
  /* A nested session inherits its parent's IPC socket, which names outputs this
   * compositor does not have. */
  if (out_result->present != 0) {
    if (shaula_wayland_session_find_output(
            &session, (const char *)out_result->name.data) != NULL) {
      return status;
    }
    shaula_focused_output_result_clear(out_result);
  }
  g_autofree char *active = shaula_wayland_session_active_output(
      environment->compositor.wayland_display);
  return active != NULL
             ? focused_output_copy_name((const uint8_t *)active, strlen(active),
                                        out_result)
             : SHAULA_FOCUSED_OUTPUT_STATUS_OK;
}
