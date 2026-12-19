/*
 *  Pure status-parsing logic for the Sailscale ConnMan VPN plugin.
 *
 *  See sailscale-status.h. Depends only on GLib + json-c.
 *
 *  Copyright (C) 2026 Sailscale contributors.
 *  SPDX-License-Identifier: BSD-3-Clause
 */

#include <json-c/json.h>

#include "sailscale-status.h"

SailscaleState sailscale_state_from_string(const gchar *state)
{
    if (state == NULL)
        return SAILSCALE_STATE_UNKNOWN;

    if (g_str_equal(state, "Running"))
        return SAILSCALE_STATE_RUNNING;
    if (g_str_equal(state, "NeedsLogin"))
        return SAILSCALE_STATE_NEEDS_LOGIN;
    if (g_str_equal(state, "Starting"))
        return SAILSCALE_STATE_STARTING;
    if (g_str_equal(state, "Stopped"))
        return SAILSCALE_STATE_STOPPED;

    return SAILSCALE_STATE_UNKNOWN;
}

SailscaleState sailscale_status_parse(const gchar *json, gchar **address_out)
{
    struct json_object *root;
    struct json_object *field;
    const gchar *state_str = NULL;
    SailscaleState state;

    if (address_out != NULL)
        *address_out = NULL;

    if (json == NULL)
        return SAILSCALE_STATE_UNKNOWN;

    root = json_tokener_parse(json);
    if (root == NULL || !json_object_is_type(root, json_type_object))
        goto out; /* malformed: state is UNKNOWN */

    if (json_object_object_get_ex(root, "state", &field))
        state_str = json_object_get_string(field);

    if (address_out != NULL &&
        json_object_object_get_ex(root, "tailscaleIPs", &field) &&
        json_object_is_type(field, json_type_array) &&
        json_object_array_length(field) > 0) {
        struct json_object *first = json_object_array_get_idx(field, 0);
        if (first != NULL)
            *address_out = g_strdup(json_object_get_string(first));
    }

out:
    state = sailscale_state_from_string(state_str);

    if (root != NULL)
        json_object_put(root);

    return state;
}
gboolean sailscale_conflict_parse(const gchar *json)
{
    struct json_object *root;
    struct json_object *field;
    gboolean conflict = FALSE;

    if (json == NULL)
        return FALSE;

    root = json_tokener_parse(json);
    if (root != NULL && json_object_is_type(root, json_type_object) &&
        json_object_object_get_ex(root, "otherTailscale", &field))
        conflict = json_object_get_boolean(field);

    if (root != NULL)
        json_object_put(root);

    return conflict;
}
