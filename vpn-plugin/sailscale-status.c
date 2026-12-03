/*
 *  Pure status-parsing logic for the Sailscale ConnMan VPN plugin.
 *
 *  See sailscale-status.h. Depends only on GLib + JSON-GLib.
 *
 *  Copyright (C) 2026 Sailscale contributors.
 *  SPDX-License-Identifier: BSD-3-Clause
 */

#include <json-glib/json-glib.h>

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
    JsonParser *parser;
    JsonNode *root;
    JsonObject *obj;
    const gchar *state_str = NULL;
    SailscaleState state;

    if (address_out != NULL)
        *address_out = NULL;

    if (json == NULL)
        return SAILSCALE_STATE_UNKNOWN;

    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, NULL)) {
        g_object_unref(parser);
        return SAILSCALE_STATE_UNKNOWN;
    }

    root = json_parser_get_root(parser);
    if (root == NULL || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return SAILSCALE_STATE_UNKNOWN;
    }

    obj = json_node_get_object(root);

    if (json_object_has_member(obj, "state"))
        state_str = json_object_get_string_member(obj, "state");

    if (address_out != NULL && json_object_has_member(obj, "tailscaleIPs")) {
        JsonArray *arr = json_object_get_array_member(obj, "tailscaleIPs");
        if (arr != NULL && json_array_get_length(arr) > 0) {
            const gchar *first = json_array_get_string_element(arr, 0);
            if (first != NULL && address_out != NULL)
                *address_out = g_strdup(first);
        }
    }

    /* Resolve the enum here, while state_str still points into the parser
     * tree; it is invalid once the parser is freed. */
    state = sailscale_state_from_string(state_str);

    g_object_unref(parser);

    return state;
}