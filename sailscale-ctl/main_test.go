package main

import (
	"testing"

	c "github.com/vlindhol/sailscale/sailscale-ctl/internal/sailscale"
)

func TestParseArgs(t *testing.T) {
	t.Run("no args", func(t *testing.T) {
		cmd, cli, sock, purge, err := parseArgs(nil)
		if err != nil {
			t.Fatalf("unexpected error: %v", err)
		}
		if cmd != "" {
			t.Errorf("cmd = %q, want empty", cmd)
		}
		if cli != c.TailscaleCLI {
			t.Errorf("tailscale = %q, want default %q", cli, c.TailscaleCLI)
		}
		if sock != "" {
			t.Errorf("socket = %q, want empty", sock)
		}
		if purge {
			t.Error("purge = true, want false")
		}
	})

	t.Run("command only", func(t *testing.T) {
		cmd, _, _, _, err := parseArgs([]string{"status"})
		if err != nil {
			t.Fatalf("unexpected error: %v", err)
		}
		if cmd != "status" {
			t.Errorf("cmd = %q, want %q", cmd, "status")
		}
	})

	t.Run("tailscale flag before command", func(t *testing.T) {
		cmd, cli, _, _, err := parseArgs([]string{"--tailscale", "/tmp/tailscale", "status"})
		if err != nil {
			t.Fatalf("unexpected error: %v", err)
		}
		if cmd != "status" {
			t.Errorf("cmd = %q, want %q", cmd, "status")
		}
		if cli != "/tmp/tailscale" {
			t.Errorf("tailscale = %q, want /tmp/tailscale", cli)
		}
	})

	t.Run("tailscale flag after command", func(t *testing.T) {
		cmd, cli, _, _, err := parseArgs([]string{"up", "--tailscale", "/tmp/tailscale"})
		if err != nil {
			t.Fatalf("unexpected error: %v", err)
		}
		if cmd != "up" {
			t.Errorf("cmd = %q, want %q", cmd, "up")
		}
		if cli != "/tmp/tailscale" {
			t.Errorf("tailscale = %q, want /tmp/tailscale", cli)
		}
	})

	t.Run("tailscale equals form", func(t *testing.T) {
		_, cli, _, _, err := parseArgs([]string{"--tailscale=/tmp/tailscale", "down"})
		if err != nil {
			t.Fatalf("unexpected error: %v", err)
		}
		if cli != "/tmp/tailscale" {
			t.Errorf("tailscale = %q, want /tmp/tailscale", cli)
		}
	})

	t.Run("socket flag", func(t *testing.T) {
		cmd, _, sock, _, err := parseArgs([]string{"--socket", "/tmp/s.sock", "status"})
		if err != nil {
			t.Fatalf("unexpected error: %v", err)
		}
		if cmd != "status" {
			t.Errorf("cmd = %q, want status", cmd)
		}
		if sock != "/tmp/s.sock" {
			t.Errorf("socket = %q, want /tmp/s.sock", sock)
		}
	})

	t.Run("socket equals form", func(t *testing.T) {
		_, _, sock, _, err := parseArgs([]string{"--socket=/tmp/s.sock", "status"})
		if err != nil {
			t.Fatalf("unexpected error: %v", err)
		}
		if sock != "/tmp/s.sock" {
			t.Errorf("socket = %q, want /tmp/s.sock", sock)
		}
	})

	t.Run("--tailscale with no value", func(t *testing.T) {
		_, _, _, _, err := parseArgs([]string{"--tailscale"})
		if err == nil {
			t.Fatal("expected error for --tailscale without a path")
		}
	})

	t.Run("--socket with no value", func(t *testing.T) {
		_, _, _, _, err := parseArgs([]string{"--socket"})
		if err == nil {
			t.Fatal("expected error for --socket without a path")
		}
	})

	t.Run("extra positional arg", func(t *testing.T) {
		_, _, _, _, err := parseArgs([]string{"status", "extra"})
		if err == nil {
			t.Fatal("expected error for unexpected positional argument")
		}
	})

	t.Run("--purge flag", func(t *testing.T) {
		cmd, _, _, purge, err := parseArgs([]string{"logout", "--purge"})
		if err != nil {
			t.Fatalf("unexpected error: %v", err)
		}
		if cmd != "logout" {
			t.Errorf("cmd = %q, want logout", cmd)
		}
		if !purge {
			t.Error("purge = false, want true")
		}
	})
}

func TestCliArgs(t *testing.T) {
	t.Run("no socket", func(t *testing.T) {
		s := newShim("/tmp/tailscale", "")
		got := s.cliArgs("status", "--json")
		want := []string{"status", "--json"}
		if len(got) != len(want) {
			t.Fatalf("cliArgs = %v, want %v", got, want)
		}
		for i := range want {
			if got[i] != want[i] {
				t.Fatalf("cliArgs = %v, want %v", got, want)
			}
		}
	})

	t.Run("with socket", func(t *testing.T) {
		s := newShim("/tmp/tailscale", "/tmp/s.sock")
		got := s.cliArgs("status", "--json")
		want := []string{"--socket", "/tmp/s.sock", "status", "--json"}
		if len(got) != len(want) {
			t.Fatalf("cliArgs = %v, want %v", got, want)
		}
		for i := range want {
			if got[i] != want[i] {
				t.Fatalf("cliArgs = %v, want %v", got, want)
			}
		}
	})
}

func TestParseAuthURL(t *testing.T) {
	t.Run("typical output", func(t *testing.T) {
		output := `To authenticate, visit:

	https://login.tailscale.com/a/abc123def456

`
		got := parseAuthURL(output)
		want := "https://login.tailscale.com/a/abc123def456"
		if got != want {
			t.Errorf("parseAuthURL = %q, want %q", got, want)
		}
	})

	t.Run("no URL", func(t *testing.T) {
		output := "Some error message without a URL"
		got := parseAuthURL(output)
		if got != "" {
			t.Errorf("parseAuthURL = %q, want empty", got)
		}
	})

	t.Run("empty", func(t *testing.T) {
		got := parseAuthURL("")
		if got != "" {
			t.Errorf("parseAuthURL = %q, want empty", got)
		}
	})
}
