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

/*
 * ConnMan's in-tree plugins get VERSION from an autotools-generated <config.h>;
 * we build with plain gcc, so define the plugin's own version here. It is only
 * an identification string consumed by CONNMAN_PLUGIN_DEFINE.
 */
#ifndef VERSION
#define VERSION "0.1.0"
#endif

#include <errno.h>
#include <pwd.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>

#include <glib.h>
#include <glib/gstdio.h>

#define CONNMAN_API_SUBJECT_TO_CHANGE
#include <connman/plugin.h>
#include <connman/log.h>
#include <connman/task.h>
#include <connman/dbus.h>
#include <connman/ipconfig.h>

/*
 * The ConnMan VPN plugin API, installed by the `connman-devel` package (see the
 * RPM spec's BuildRequires). This single header pulls in the vpn-provider API.
 * It is the same header ConnMan's own bundled plugins build against, and the
 * one external Sailfish VPN plugins (e.g. the WireGuard plugin) use.
 */
#include <connman/vpn/plugins/vpn.h>

/* Pure status-parsing logic (glib/json-c only), unit-tested separately. */
#include "sailscale-status.h"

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
 * Runtime state lives under the device owner's home (see spec 001). The owner
 * is looked up by UID because its name differs between devices (nemo on
 * upgraded devices, defaultuser on newer ones). The plugin passes these paths
 * to tailscaled so connman's spawned process and the poller agree on where the
 * control socket lives. sailscale-ctl does the same lookup.
 */
#define SAILSCALE_OWNER_UID 100000
static gchar *sailscale_socket;
static gchar *sailscale_state_file;
static gchar *sailscale_owner_name;
static uid_t sailscale_owner_uid;
static gid_t sailscale_owner_gid;

/* Poll interval for reading tailscaled's self-reported state. */
#define SAILSCALE_POLL_INTERVAL_MS 1000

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
    SailscaleState last_state;
    /* Last address we set, so a re-poll with the same result is a no-op. */
    char *last_address;

    /* tailscaled runs as root. The owner must be its operator, so that the app
     * and sailscale-ctl (which run as the owner) can change settings and log in. */
    gboolean operator_set;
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
 * Run `sailscale-ctl --socket ... <command>` and return its raw JSON stdout as
 * a heap string (caller frees), or NULL if the child failed to run or exited
 * non-zero. The actual parsing lives in the pure sailscale-status module.
 */
static gchar *sailscale_ctl_json(const gchar *command)
{
    gchar *stdout_buf = NULL;
    gchar *stderr_buf = NULL;
    gint exit_status = 0;
    gchar *argv[] = {
        (gchar *)SAILSCALE_CTL,
        (gchar *)"--socket",
        sailscale_socket,
        (gchar *)command,
        NULL,
    };
    GError *error = NULL;

    if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
                      &stdout_buf, &stderr_buf, &exit_status, &error)) {
        /* Control binary not runnable yet; not an error condition. */
        g_clear_error(&error);
        g_free(stdout_buf);
        g_free(stderr_buf);
        return NULL;
    }

    g_free(stderr_buf);

    if (exit_status != 0) {
        /* tailscaled absent => sailscale-ctl status exits non-zero. This maps
         * to STOPPED, not a failure, and the caller treats NULL as "no state". */
        g_free(stdout_buf);
        return NULL;
    }

    return stdout_buf;
}

/*
 * Make the device owner the operator of tailscaled: `tailscale set --operator`.
 * Returns TRUE if sailscale-ctl succeeded. Needs root, which the plugin has.
 */
static gboolean sailscale_set_operator(void)
{
    gchar *operator_arg = g_strdup_printf("--operator=%s", sailscale_owner_name);
    gchar *argv[] = {
        (gchar *)SAILSCALE_CTL,
        (gchar *)"--socket",
        sailscale_socket,
        (gchar *)"set",
        operator_arg,
        NULL,
    };
    gint exit_status = 0;
    GError *error = NULL;
    gboolean ok;

    ok = g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
                      NULL, NULL, &exit_status, &error);
    g_clear_error(&error);
    g_free(operator_arg);

    return ok && exit_status == 0;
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
    gchar *json;
    gchar *address = NULL;
    SailscaleState state;
    struct connman_ipaddress *ipaddress;

    json = sailscale_ctl_json("status");
    if (json == NULL) {
        /* Daemon not responsive: if it has exited, vpn_died() will have
         * already torn us down. Nothing to relay. */
        return G_SOURCE_CONTINUE;
    }

    state = sailscale_status_parse(json, &address);
    g_free(json);

    if (!data->operator_set && sailscale_set_operator())
        data->operator_set = TRUE;

    if (state == SAILSCALE_STATE_RUNNING) {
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
    gchar *conflict_json;
    gchar *dir;
    gboolean conflict;
    int err;

    (void)if_name;  /* unused - tailscaled manages its own tun device */

    /* Two Tailscale daemons share route table 52 and its rule priorities, so
     * running ours next to another one can break both. Refuse instead. */
    conflict_json = sailscale_ctl_json("conflict");
    conflict = sailscale_conflict_parse(conflict_json);
    g_free(conflict_json);
    if (conflict) {
        connman_error("sailscale: another Tailscale is running; not connecting");
        return -EBUSY;
    }

    data = g_try_new0(struct sailscale_data, 1);
    if (!data)
        return -ENOMEM;

    /* tailscaled runs as root and creates its socket and state here. */
    dir = g_path_get_dirname(sailscale_socket);
    if (g_mkdir_with_parents(dir, 0700) == 0 &&
        chown(dir, sailscale_owner_uid, sailscale_owner_gid) != 0)
        connman_error("sailscale: cannot change the owner of %s", dir);
    g_free(dir);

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
    connman_task_add_argument(task, "--state", sailscale_state_file);
    connman_task_add_argument(task, "--socket", sailscale_socket);
    /*
     * Kernel networking with our own tun name. The default name (tailscale0)
     * is left to other Tailscale installs, so sailscale-ctl can treat it as a
     * sign that one is running. A device without /dev/net/tun degrades to
     * userspace per tailscaled's own fallback.
     */
    connman_task_add_argument(task, "--tun", "sailscale0");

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
    struct passwd *owner = getpwuid(SAILSCALE_OWNER_UID);

    if (!owner) {
        connman_error("sailscale: no user with UID %d", SAILSCALE_OWNER_UID);
        return -ENOENT;
    }

    sailscale_owner_name = g_strdup(owner->pw_name);
    sailscale_owner_uid = owner->pw_uid;
    sailscale_owner_gid = owner->pw_gid;
    sailscale_socket = g_strdup_printf("%s/.local/share/sailscale/tailscaled.sock",
                                       owner->pw_dir);
    sailscale_state_file = g_strdup_printf("%s/.local/share/sailscale/tailscaled.state",
                                           owner->pw_dir);

    return vpn_register("sailscale", &vpn_driver, SAILSCALE_TAILSCALED);
}

static void sailscale_exit(void)
{
    vpn_unregister("sailscale");
    g_free(sailscale_socket);
    g_free(sailscale_state_file);
    g_free(sailscale_owner_name);
}

CONNMAN_PLUGIN_DEFINE(sailscale, "Sailscale VPN plugin", VERSION,
                      CONNMAN_PLUGIN_PRIORITY_DEFAULT, sailscale_init,
                      sailscale_exit)