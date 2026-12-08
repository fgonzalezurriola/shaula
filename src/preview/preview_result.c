#include "preview_result.h"

#include <glib.h>
#include <json-glib/json-glib.h>
#include <string.h>

static gboolean preview_is_whitespace(uint8_t value) {
  return value == ' ' || value == '\t' || value == '\r' || value == '\n';
}

/* Wrong-typed known fields keep their defaults, like missing fields. */
static int32_t preview_bool_member(JsonObject *object, const char *name) {
  JsonNode *node = json_object_get_member(object, name);
  return node != NULL && json_node_get_value_type(node) == G_TYPE_BOOLEAN &&
                 json_node_get_boolean(node)
             ? 1
             : 0;
}

static const char *preview_string_member(JsonObject *object, const char *name) {
  JsonNode *node = json_object_get_member(object, name);
  return node != NULL && json_node_get_value_type(node) == G_TYPE_STRING
             ? json_node_get_string(node)
             : NULL;
}

static ShaulaPreviewAction preview_action_from_text(const char *text) {
  if (g_strcmp0(text, "close") == 0)
    return SHAULA_PREVIEW_ACTION_CLOSE;
  if (g_strcmp0(text, "copy") == 0)
    return SHAULA_PREVIEW_ACTION_COPY;
  if (g_strcmp0(text, "save") == 0)
    return SHAULA_PREVIEW_ACTION_SAVE;
  if (g_strcmp0(text, "discard") == 0)
    return SHAULA_PREVIEW_ACTION_DISCARD;
  return SHAULA_PREVIEW_ACTION_UNKNOWN;
}

void shaula_preview_result_init(ShaulaPreviewResult *result) {
  if (result == NULL) {
    return;
  }
  result->closed = 0;
  result->action = SHAULA_PREVIEW_ACTION_UNKNOWN;
  result->copied = 0;
  result->saved = 0;
  result->notified = 0;
  result->saved_path.data = NULL;
  result->saved_path.length = 0;
}

void shaula_preview_result_clear(ShaulaPreviewResult *result) {
  if (result == NULL) {
    return;
  }
  g_free(result->saved_path.data);
  shaula_preview_result_init(result);
}

ShaulaPreviewResultStatus
shaula_preview_result_parse(ShaulaPreviewResultSpan input,
                            ShaulaPreviewResult *output) {
  if (output == NULL) {
    return SHAULA_PREVIEW_RESULT_STATUS_INVALID_ARGUMENT;
  }

  shaula_preview_result_clear(output);
  if (input.data == NULL && input.length != 0) {
    return SHAULA_PREVIEW_RESULT_STATUS_INVALID_ARGUMENT;
  }
  if (input.length == G_MAXSIZE) {
    return SHAULA_PREVIEW_RESULT_STATUS_OUT_OF_MEMORY;
  }

  size_t start = 0;
  size_t end = input.length;
  while (start < end && preview_is_whitespace(input.data[start])) {
    start += 1;
  }
  while (end > start && preview_is_whitespace(input.data[end - 1])) {
    end -= 1;
  }
  if (start == end) {
    return SHAULA_PREVIEW_RESULT_STATUS_MISSING;
  }

  if (end - start > (size_t)G_MAXSSIZE) {
    return SHAULA_PREVIEW_RESULT_STATUS_INVALID_JSON;
  }

  g_autoptr(JsonParser) parser = json_parser_new();
  if (!json_parser_load_from_data(parser, (const char *)input.data + start,
                                  (gssize)(end - start), NULL)) {
    return SHAULA_PREVIEW_RESULT_STATUS_INVALID_JSON;
  }
  JsonNode *root = json_parser_get_root(parser);
  if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
    return SHAULA_PREVIEW_RESULT_STATUS_INVALID_JSON;
  }

  JsonObject *object = json_node_get_object(root);
  const char *saved_path = preview_string_member(object, "saved_path");
  if (saved_path != NULL && saved_path[0] != '\0') {
    output->saved_path.data = (uint8_t *)g_strdup(saved_path);
    output->saved_path.length = strlen(saved_path);
  }
  output->closed = preview_bool_member(object, "closed");
  output->action =
      preview_action_from_text(preview_string_member(object, "action"));
  output->copied = preview_bool_member(object, "copied");
  output->saved = preview_bool_member(object, "saved");
  output->notified = preview_bool_member(object, "notified");
  return SHAULA_PREVIEW_RESULT_STATUS_OK;
}

ShaulaPreviewResultSpan
shaula_preview_action_token(ShaulaPreviewAction action) {
  static const uint8_t close_token[] = "close";
  static const uint8_t copy_token[] = "copy";
  static const uint8_t save_token[] = "save";
  static const uint8_t discard_token[] = "discard";
  static const uint8_t unknown_token[] = "unknown";

  switch (action) {
  case SHAULA_PREVIEW_ACTION_CLOSE:
    return (ShaulaPreviewResultSpan){close_token, sizeof(close_token) - 1};
  case SHAULA_PREVIEW_ACTION_COPY:
    return (ShaulaPreviewResultSpan){copy_token, sizeof(copy_token) - 1};
  case SHAULA_PREVIEW_ACTION_SAVE:
    return (ShaulaPreviewResultSpan){save_token, sizeof(save_token) - 1};
  case SHAULA_PREVIEW_ACTION_DISCARD:
    return (ShaulaPreviewResultSpan){discard_token,
                                     sizeof(discard_token) - 1};
  case SHAULA_PREVIEW_ACTION_UNKNOWN:
    return (ShaulaPreviewResultSpan){unknown_token,
                                     sizeof(unknown_token) - 1};
  default:
    return (ShaulaPreviewResultSpan){NULL, 0};
  }
}
