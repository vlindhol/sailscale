/*
 *  ConnMan VPN daemon plugin — Sailscale
 *
 *  A thin supervisor + status relay between connman-vpnd (network lifecycle)
 *  and the bundled tailscaled daemon. It owns no tunnel device and
 *  reimplements no Tailscale logic: on connect it spawns tailscaled (as the
 *  unprivileged user/group declared in /etc/connman/vpn-plugin/sailscale.conf);
 *  on disconnect it stops it. Tailscale's own tun, address, routes and DNS are
 *  mirrored back into connman-vpnd's notify() vocabulary so the OS shows
 *  "VPN ready" with the 100.x address.
 *
 *  This plugin is not a push-config client: tailscaled computes its own state,
 *  so sailscale polls `sailscale-ctl status` (Sailscale's stable contract)
 *  and relays the result upward. It reimplements no peer negotiation, DERP,
 *  WireGuard, routing or DNS.
 *
 *  Copyright (C) 2026 Sailscale contributors.
 *  SPDX-License-Identifier: BSD-3-Clause
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <errno.h>
#include <string.h>
#include <sys/socket.h>

#include <glib.h>
#include <json-glib/json-glib.h>

#define CONNMAN_API_SUBJECT_TO_CHANGE
#include <connman/plugin.h>
#include <connman/log.h>
#include <connman/task.h>
#include <connman/dbus.h>
#include <connman/ipconfig.h>

/*
 * ConnMan's internal VPN plugin API is not installed; these headers resolve
 * from a ConnMan source checkout (see sailscale.pro CONNMAN_VPN_INCLUDE).
 */
#include "vpn-provider.h"
#include "vpn.h"

/*
 * The short-lived control binary that drives tailscaled via the bundled CLI.
 * The plugin poller execs `sailscale-ctl --socket ... status` to read the
 * *stable* status contract (see corpus/sailscale-ctl.md), instead of parsing
 * the CLI's "subject to change" JSON itself.
 */
#define SAILSCALE_CTL "/usr/bin/sailscale-ctl"

/*
 * The bundled tailscaled binary spawned by connman_task on connect. It is
 * registered as the plugin's "program" so connman-vpnd runs it with the
 * unprivileged user/group declared in the plugin .conf (see spec 001).
 */
#define SAILSCALE_TAILSCALED "/usr/libexec/sailscale/tailscaled"

/*
 * Runtime state lives under the unprivileged user's home (see spec 001). The
 * plugin passes these to tailscaled via connman_task arguments so connman's
 * spawned process and the poller agree on where the control socket lives.
 */
#define SAILSCALE_STATE_DIR "/home/nemo/.local/share/sailscale"
#define SAILSCALE_SOCKET SAILSCALE_STATE_DIR "/tailscaled.sock"
#define SAILSCALE_STATE_FILE SAILSCALE_STATE_DIR "/tailscaled.state"

/* Poll interval for reading tailscaled's self-reported state. */
#define SAILSCALE_POLL_INTERVAL_MS 1000

enum sailscale_cli_state {
    SAILSCALE_STATE_UNKNOWN = 0,
    SAILSCALE_STATE_STOPPED,
    SAILSCALE_STATE_NEEDS_LOGIN,
    SAILSCALE_STATE_STARTING,
    SAILSCALE_STATE_RUNNING,
};

struct sailscale_data {
    struct vpn_provider *provider;
    char *dbus_sender;
    vpn_provider_connect_cb_t cb;
    void *user_data;

    /* The connman_task running tailscaled. */
    struct connman_task *task;

    /* Poller for tailscaled's self-reported state. */
    guint poll_id;

    /* Last state we relayed upward, to avoid spurious transitions. */
    enum sailscale_cli_state last_state;
    /* Last address we set, so a re-poll with the same result is a no-op. */
    char *last_address;
};

static void sailscale_stop_poll(struct sailscale_data *data)
{
    if (data->poll_id) {
        g_source_remove(data->poll_id);
        data->poll_id = 0;
    }
}

static void sailscale_connect_done(struct sailscale_data *data, int err)
{
    if (!data->cb)
        return;

    data->cb(data->provider, data->user_data, err);
    data->cb = NULL;
    data->user_data = NULL;
}

static void sailscale_free(struct sailscale_data *data)
{
    if (!data)
        return;

    sailscale_stop_poll(data);

    if (vpn_provider_get_plugin_data(data->provider) == data)
        vpn_provider_set_plugin_data(data->provider, NULL);

    vpn_provider_unref(data->provider);
    g_free(data->dbus_sender);
    g_free(data->last_address);
    g_free(data);
}

/*
 * Read the stable status contract by exec'ing `sailscale-ctl --socket ...
 * status` and parse it with JSON-GLib. Returns a freshly parsed JsonNode (to be
 * json_node_unref'd by the caller), or NULL if the child failed or produced
 * malformed JSON. Because the contract is Sailscale's own (`state` + first
 * `tailscaleIPs`), there is no third-party schema and no hand-rolled parsing.
 */
static JsonNode *sailscale_status_node(void)
{
    gchar *stdout_buf = NULL;
    gchar *stderr_buf = NULL;
    gint exit_status = 0;
    gchar *argv[] = {
        (gchar *)SAILSCALE_CTL,
        (gchar *)"--socket",
        (gchar *)SAILSCALE_SOCKET,
        (gchar *)"status",
        NULL,
    };
    GError *error = NULL;
    JsonParser *parser = NULL;
    JsonNode *root = NULL;

    if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
                      &stdout_buf, &stderr_buf, &exit_status, &error)) {
        /* Control binary not runnable yet; not an error condition. */
        g_clear_error(&error);
        g_free(stdout_buf);
        g_free(stderr_buf);
        return NULL;
    }

    if (exit_status != 0) {
        /* tailscaled absent => sailscale-ctl status exits non-zero. This maps
         * to STOPPED, not a failure. */
        g_free(stdout_buf);
        g_free(stderr_buf);
        return NULL;
    }

    g_free(stderr_buf);

    if (!stdout_buf)
        return NULL;

    parser = json_parser_new();
    if (!json_parser_load_from_data(parser, stdout_buf, -1, &error)) {
        DBG("unable to parse sailscale-ctl status: %s",
            error ? error->message : "unknown");
        g_clear_error(&error);
        g_object_unref(parser);
        g_free(stdout_buf);
        return NULL;
    }

    root = json_node_ref(json_parser_get_root(parser));
    g_object_unref(parser);
    g_free(stdout_buf);

    if (!JSON_NODE_HOLDS_OBJECT(root)) {
        json_node_unref(root);
        return NULL;
    }

    return root;
}

/*
 * Read a string member from the status object, or NULL when absent/not a
 * string. Uses JSON-GLib's real accessors, so escaping and nesting are handled.
 */
static gchar *sailscale_status_get_string(JsonNode *root, const char *key)
{
    JsonObject *obj;
    const gchar *value;

    obj = json_node_get_object(root);
    if (!json_object_has_member(obj, key))
        return NULL;

    value = json_object_get_string_member(obj, key);
    return value ? g_strdup(value) : NULL;
}

/*
 * Read the first element of the string-array member `tailscaleIPs`, or NULL.
 */
static gchar *sailscale_status_first_address(JsonNode *root)
{
    JsonObject *obj;
    JsonArray *arr;
    const gchar *value;

    obj = json_node_get_object(root);
    if (!json_object_has_member(obj, "tailscaleIPs"))
        return NULL;

    arr = json_object_get_array_member(obj, "tailscaleIPs");
    if (!arr || json_array_get_length(arr) == 0)
        return NULL;

    value = json_array_get_string_element(arr, 0);
    return value ? g_strdup(value) : NULL;
}

/* Map the stable `state` string to our simplified enum. */
static enum sailscale_cli_state sailscale_state_from_string(const gchar *state)
{
    if (!state)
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

/*
 * Read tailscaled's self-reported state and mirror it into the provider.
 *
 * When the backend reports Running with an address we have not yet relayed, we
 * tell connman the address and mark the provider READY, which completes the
 * connection (the connect() callback was deferred with -EINPROGRESS at spawn).
 * NeedsLogin/Starting keep the provider in CONNECT (no failure) so the OS
 * keeps waiting while the user approves the device in a browser.
 */
static gboolean sailscale_poll_cb(gpointer user_data)
{
    struct sailscale_data *data = user_data;
    struct vpn_provider *provider = data->provider;
    JsonNode *root;
    gchar *state_str;
    gchar *address = NULL;
    enum sailscale_cli_state state;
    struct connman_ipaddress *ipaddress;

    root = sailscale_status_node();
    if (!root) {
        /* Daemon not responsive: if it has exited, vpn_died() will have
         * already torn us down. Nothing to relay. */
        return G_SOURCE_CONTINUE;
    }

    state_str = sailscale_status_get_string(root, "state");
    state = sailscale_state_from_string(state_str);
    g_free(state_str);

    if (state == SAILSCALE_STATE_RUNNING) {
        address = sailscale_status_first_address(root);

        if (address && g_strcmp0(address, data->last_address) != 0) {
            DBG("relaying address %s", address);

            ipaddress = connman_ipaddress_alloc(AF_INET);
            if (ipaddress) {
                connman_ipaddress_set_ipv4(ipaddress, address, NULL, NULL);
                vpn_provider_set_ipaddress(provider, ipaddress);
                connman_ipaddress_free(ipaddress);
            }

            g_free(data->last_address);
            data->last_address = g_strdup(address);

            if (!data->cb) {
                /* Restart/reconfigure case: refresh the address. */
                vpn_provider_change_address(provider);
            }
        }

        if (data->last_state != SAILSCALE_STATE_RUNNING) {
            vpn_provider_set_state(provider, VPN_PROVIDER_STATE_READY);
            data->last_state = SAILSCALE_STATE_RUNNING;
        }

        /* The connect() callback is completed on first READY. */
        sailscale_connect_done(data, 0);
    } else if (state == SAILSCALE_STATE_NEEDS_LOGIN ||
               state == SAILSCALE_STATE_STARTING) {
        /* Keep the provider in CONNECT while the user approves. */
        if (data->last_state != state) {
            vpn_provider_set_state(provider, VPN_PROVIDER_STATE_CONNECT);
            data->last_state = state;
        }
    } else if (state == SAILSCALE_STATE_STOPPED ||
               state == SAILSCALE_STATE_UNKNOWN) {
        if (data->last_state != state) {
            vpn_provider_set_state(provider, VPN_PROVIDER_STATE_DISCONNECT);
            data->last_state = state;
        }
    }

    g_free(address);
    json_node_unref(root);

    return G_SOURCE_CONTINUE;
}

/*
 * Callback fired when tailscaled dies. tunnel state is lost; connman handles
 * the provider teardown and calls our disconnect().
 */
static void sailscale_died(struct connman_task *task, int exit_code,
                           void *user_data)
{
    struct sailscale_data *data = user_data;

    DBG("tailscaled died exit %d", exit_code);

    sailscale_connect_done(data, exit_code == 0 ? 0 : ECONNRESET);

    vpn_died(task, exit_code, data->provider);

    /* vpn_died() tears down connman's own vpn_data; our private plugin data
     * is separate and released here (mirrors openvpn's free_private_data). */
    sailscale_free(data);
}

static int sailscale_connect(struct vpn_provider *provider,
                             struct connman_task *task, const char *if_name,
                             vpn_provider_connect_cb_t cb,
                             const char *dbus_sender, void *user_data)
{
    struct sailscale_data *data;
    int err;

    data = g_try_new0(struct sailscale_data, 1);
    if (!data)
        return -ENOMEM;

    vpn_provider_set_plugin_data(provider, data);
    data->provider = vpn_provider_ref(provider);
    data->dbus_sender = g_strdup(dbus_sender);
    data->cb = cb;
    data->user_data = user_data;
    data->task = task;
    data->last_state = SAILSCALE_STATE_UNKNOWN;
    data->last_address = NULL;

    /*
     * Tailscale owns its own tun and route table; we do not use connman's
     * hand-off device (if_name is ignored). We only spawn the resident
     * daemon and point it at the unprivileged user's state/socket paths.
     */
    connman_task_add_argument(task, "--state", SAILSCALE_STATE_FILE);
    connman_task_add_argument(task, "--socket", SAILSCALE_SOCKET);
    /*
     * Kernel networking is tailscaled's default (auto-detects tun); we pass no
     * --tun, so it creates its own tun interface and route table. A device
     * without /dev/net/tun degrades to userspace per tailscaled's own fallback.
     */

    err = connman_task_run(task, sailscale_died, data, NULL, NULL, NULL);
    if (err < 0) {
        connman_error("sailscale failed to start tailscaled: %s",
                      strerror(-err));
        sailscale_free(data);
        return -EIO;
    }

    data->poll_id = g_timeout_add(SAILSCALE_POLL_INTERVAL_MS,
                                  sailscale_poll_cb, data);

    /* Actual completion is reported asynchronously by the poller. */
    return -EINPROGRESS;
}

static void sailscale_disconnect(struct vpn_provider *provider)
{
    struct sailscale_data *data = vpn_provider_get_plugin_data(provider);

    if (!data)
        return;

    sailscale_connect_done(data, EINTR);
    sailscale_stop_poll(data);

    /* Tailscaled is stopped by connman via connman_task_stop(); we just
     * mark the provider as disconnecting so state flows to IDLE via
     * vpn_died(). */
    vpn_provider_set_state(provider, VPN_PROVIDER_STATE_DISCONNECT);
}

/*
 * Tailscale owns its own tun; declare NO_TUN so connman-vpnd does not try to
 * create/hand off a tun device to tailscaled. We DO run a daemon (tailscaled),
 * so VPN_FLAG_NO_DAEMON is intentionally NOT set.
 */
static const struct vpn_driver vpn_driver = {
    .flags = VPN_FLAG_NO_TUN,
    .connect = sailscale_connect,
    .disconnect = sailscale_disconnect,
};

static int sailscale_init(void)
{
    return vpn_register("sailscale", &vpn_driver, SAILSCALE_TAILSCALED);
}

static void sailscale_exit(void)
{
    vpn_unregister("sailscale");
}

CONNMAN_PLUGIN_DEFINE(sailscale, "Sailscale VPN plugin", VERSION,
                      CONNMAN_PLUGIN_PRIORITY_DEFAULT, sailscale_init,
                      sailscale_exit)