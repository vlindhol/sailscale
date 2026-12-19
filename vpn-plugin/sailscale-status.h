/*
 *  Pure status-parsing logic for the Sailscale ConnMan VPN plugin.
 *
 *  This module is deliberately free of ConnMan, D-Bus, and process-spawning
 *  dependencies: it depends only on GLib and json-c, so its parsing and
 *  state-mapping logic can be unit-tested without a Sailfish SDK.
 *
 *  It owns none of the daemon/spawn logic (that lives in sailscale.c); it only
 *  knows how to read Sailscale's stable `status` contract and map the `state`
 *  string to the enum the supervisor acts on.
 *
 *  json-c is used (not json-glib) because it is the JSON library Sailfish's own
 *  ConnMan already depends on, and is available as a Sailfish package.
 *
 *  Copyright (C) 2026 Sailscale contributors.
 *  SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef SAILSCALE_STATUS_H
#define SAILSCALE_STATUS_H

#include <glib.h>

/*
 * The reduced state machine the supervisor relays upward. Derived from the
 * `state` field of `sailscale-ctl status` (Sailscale's stable contract),
 * which in turn mirrors tailscaled's backend state.
 */
typedef enum {
    SAILSCALE_STATE_UNKNOWN = 0,
    SAILSCALE_STATE_STOPPED,
    SAILSCALE_STATE_NEEDS_LOGIN,
    SAILSCALE_STATE_STARTING,
    SAILSCALE_STATE_RUNNING,
} SailscaleState;

/*
 * Map a `state` string to its enum. Returns SAILSCALE_STATE_UNKNOWN for NULL
 * or any unrecognized value.
 */
SailscaleState sailscale_state_from_string(const gchar *state);

/*
 * Parse Sailscale's stable `status` JSON text and return the state. When the
 * document carries a non-empty `tailscaleIPs` array and address_out is
 * non-NULL, the first address is freshly allocated into *address_out (caller
 * owns, g_free). On malformed JSON the state is UNKNOWN and *address_out is
 * left untouched.
 */
SailscaleState sailscale_status_parse(const gchar *json, gchar **address_out);

/*
 * Parse the JSON from `sailscale-ctl conflict`. Returns TRUE only when
 * `otherTailscale` is true; malformed input or NULL returns FALSE.
 */
gboolean sailscale_conflict_parse(const gchar *json);

#endif /* SAILSCALE_STATUS_H */