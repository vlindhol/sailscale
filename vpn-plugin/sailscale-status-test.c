/*
 *  Unit tests for sailscale-status (the pure status-parsing logic).
 *
 *  Uses GLib's test framework (glib/gtestutils.h), which is already a
 *  dependency of the module. No ConnMan/Sailfish SDK is needed; build and run
 *  via the Makefile in this directory.
 *
 *  Copyright (C) 2026 Sailscale contributors.
 *  SPDX-License-Identifier: BSD-3-Clause
 */

#include <glib.h>
#include <glib/gtestutils.h>

#include "sailscale-status.h"

static void test_state_mapping(void)
{
    g_assert_cmpint(sailscale_state_from_string("Running"), ==,
                    SAILSCALE_STATE_RUNNING);
    g_assert_cmpint(sailscale_state_from_string("NeedsLogin"), ==,
                    SAILSCALE_STATE_NEEDS_LOGIN);
    g_assert_cmpint(sailscale_state_from_string("Starting"), ==,
                    SAILSCALE_STATE_STARTING);
    g_assert_cmpint(sailscale_state_from_string("Stopped"), ==,
                    SAILSCALE_STATE_STOPPED);
    g_assert_cmpint(sailscale_state_from_string("SomethingElse"), ==,
                    SAILSCALE_STATE_UNKNOWN);
    g_assert_cmpint(sailscale_state_from_string(NULL), ==,
                    SAILSCALE_STATE_UNKNOWN);
    g_assert_cmpint(sailscale_state_from_string(""), ==,
                    SAILSCALE_STATE_UNKNOWN);
}

static void test_status_parse_running(void)
{
    const gchar *json =
        "{\"state\":\"Running\",\"version\":\"1.104.7\","
        "\"tun\":true,\"tailscaleIPs\":[\"100.64.0.1\",\"fd7a::1\"]}";
    gchar *address = NULL;

    g_assert_cmpint(sailscale_status_parse(json, &address), ==,
                    SAILSCALE_STATE_RUNNING);
    g_assert_nonnull(address);
    g_assert_cmpstr(address, ==, "100.64.0.1");
    g_free(address);
}

static void test_status_parse_needs_login(void)
{
    const gchar *json = "{\"state\":\"NeedsLogin\",\"tailscaleIPs\":[]}";
    gchar *address = NULL;

    g_assert_cmpint(sailscale_status_parse(json, &address), ==,
                    SAILSCALE_STATE_NEEDS_LOGIN);
    /* Empty array => no address. */
    g_assert_null(address);
}

static void test_status_parse_malformed(void)
{
    gchar *address = NULL;

    g_assert_cmpint(sailscale_status_parse("not json at all", &address), ==,
                    SAILSCALE_STATE_UNKNOWN);
    g_assert_null(address);
}

static void test_status_parse_no_address_field(void)
{
    const gchar *json = "{\"state\":\"Running\"}";
    gchar *address = NULL;

    g_assert_cmpint(sailscale_status_parse(json, &address), ==,
                    SAILSCALE_STATE_RUNNING);
    g_assert_null(address);
}

static void test_conflict_parse(void)
{
    g_assert_true(sailscale_conflict_parse("{\"otherTailscale\":true}"));
    g_assert_false(sailscale_conflict_parse("{\"otherTailscale\":false}"));
    g_assert_false(sailscale_conflict_parse("{}"));
    g_assert_false(sailscale_conflict_parse("not json"));
    g_assert_false(sailscale_conflict_parse(NULL));
}

int main(int argc, char *argv[])
{
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/sailscale/status/state_mapping", test_state_mapping);
    g_test_add_func("/sailscale/status/parse_running", test_status_parse_running);
    g_test_add_func("/sailscale/status/parse_needs_login",
                    test_status_parse_needs_login);
    g_test_add_func("/sailscale/status/parse_malformed",
                    test_status_parse_malformed);
    g_test_add_func("/sailscale/status/parse_no_address_field",
                    test_status_parse_no_address_field);

    g_test_add_func("/sailscale/status/conflict_parse", test_conflict_parse);

    return g_test_run();
}