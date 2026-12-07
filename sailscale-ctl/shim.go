package main

import (
	"bytes"
	"context"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"os/exec"
	"strings"

	"github.com/vlindhol/sailscale/sailscale-ctl/internal/schema"
)

// shim execs the bundled tailscale CLI's local features and re-emits a narrow,
// stable JSON contract. It owns no Tailscale logic; everything is delegated.
type shim struct {
	// tailscalePath is the bundled CLI to exec (overridable for tests).
	tailscalePath string
	// socket is the tailscaled control socket to target; empty means the
	// CLI's own default.
	socket string
}

func newShim(path, socket string) *shim {
	return &shim{tailscalePath: path, socket: socket}
}

// cliArgs builds the tailscale CLI argument list for a local feature, prefixing
// --socket when one was requested.
func (s *shim) cliArgs(args ...string) []string {
	if s.socket == "" {
		return args
	}
	out := make([]string, 0, len(args)+2)
	out = append(out, "--socket", s.socket)
	out = append(out, args...)
	return out
}

// Up brings the tailnet online by exec'ing `tailscale up`.
func (s *shim) Up(ctx context.Context) error {
	return s.run(ctx, "up")
}

// Down takes the tailnet offline by exec'ing `tailscale down`.
func (s *shim) Down(ctx context.Context) error {
	return s.run(ctx, "down")
}

// Login starts interactive authentication by exec'ing `tailscale login`.
// It streams output to w so the caller can see the auth URL.
func (s *shim) Login(ctx context.Context, w io.Writer) error {
	cmd := exec.CommandContext(ctx, s.tailscalePath, s.cliArgs("login")...)
	cmd.Stdout = w
	cmd.Stderr = os.Stderr
	if err := cmd.Run(); err != nil {
		return fmt.Errorf("tailscale login: %w", err)
	}
	return nil
}

// Logout signs out of the tailnet by exec'ing `tailscale logout`.
// If purge is true, local state files are removed after logout.
// If args contains --keep-keys, it passes --keep-keys to logout to preserve keys.
func (s *shim) Logout(ctx context.Context, args []string, purge bool) error {
	cliArgs := []string{"logout"}
	for _, arg := range args {
		if arg == "--keep-keys" {
			cliArgs = append(cliArgs, "--keep-keys")
		}
	}
	if err := s.run(ctx, cliArgs...); err != nil {
		return err
	}
	if purge {
		// Remove tailscaled state to force fresh auth on next login
		statePath := "/var/lib/tailscale/tailscaled.state"
		if err := os.Remove(statePath); err != nil && !os.IsNotExist(err) {
			return fmt.Errorf("remove state: %w", err)
		}
	}
	return nil
}

// Set changes tailscale settings by exec'ing `tailscale set` with the given args.
// Supported args: --exit-node, --accept-routes, --accept-dns, --hostname
func (s *shim) Set(ctx context.Context, args []string) error {
	cliArgs := append([]string{"set"}, args...)
	return s.run(ctx, cliArgs...)
}

// run execs the CLI with the given args, streaming its stdout/stderr to our own
// so the user sees the CLI's messages verbatim. Exit codes propagate as errors.
func (s *shim) run(ctx context.Context, args ...string) error {
	cmd := exec.CommandContext(ctx, s.tailscalePath, s.cliArgs(args...)...)
	cmd.Stdout = os.Stdout
	cmd.Stderr = os.Stderr
	if err := cmd.Run(); err != nil {
		return fmt.Errorf("tailscale %s: %w", args[0], err)
	}
	return nil
}

// Status execs `tailscale status --json`, parses the daemon's status, and
// re-emits the narrow stable view as JSON to w.
func (s *shim) Status(ctx context.Context, w io.Writer) error {
	out, err := s.output(ctx, "status", "--json")
	if err != nil {
		return err
	}
	var st schema.DaemonStatus
	if err := json.Unmarshal(out, &st); err != nil {
		return fmt.Errorf("parsing `tailscale status --json`: %w", err)
	}
	return writeJSON(w, st.ToView())
}

// Version execs `tailscale version --json` (client version, no daemon required)
// and re-emits a narrow view (bundled tailscale + client versions) as JSON to
// w. The running daemon's version is surfaced by Status instead.
func (s *shim) Version(ctx context.Context, w io.Writer) error {
	out, err := s.output(ctx, "version", "--json")
	if err != nil {
		return err
	}
	var v schema.CLIVersion
	if err := json.Unmarshal(out, &v); err != nil {
		return fmt.Errorf("parsing `tailscale version --json`: %w", err)
	}
	view := schema.VersionView{
		Tailscale: bundledTailscaleVersion,
		Client:    v.Long,
		Daemon:    v.DaemonLong,
	}
	return writeJSON(w, view)
}

// Login initiates interactive login by exec'ing `tailscale up`. We use `up`
// instead of `login` because `up --json` provides structured output with the
// auth URL, while `login` only prints to stderr.
//
// The daemon enters NeedsLogin state; the caller polls status to get the
// authURL and detect when the user approves the device.
func (s *shim) Login(ctx context.Context, w io.Writer) error {
	// tailscale up --json emits JSON with AuthURL when login is needed.
	// It blocks waiting for auth, so we run it briefly and parse the first
	// JSON block which contains the auth URL.
	cmd := exec.CommandContext(ctx, s.tailscalePath, s.cliArgs("up", "--json", "--timeout=5s")...)
	var stdout, stderr bytes.Buffer
	cmd.Stdout = &stdout
	cmd.Stderr = &stderr

	// Run and ignore timeout errors — we expect it to timeout while waiting
	// for browser auth. The first JSON block with AuthURL is emitted immediately.
	_ = cmd.Run()

	// Parse the first JSON object from stdout
	out := stdout.Bytes()
	if len(out) == 0 {
		// No output — check stderr for error message
		msg := strings.TrimSpace(stderr.String())
		if msg != "" {
			return fmt.Errorf("tailscale up: %s", msg)
		}
		return fmt.Errorf("tailscale up: no output")
	}

	// The CLI may emit multiple JSON blocks; we want the first one with AuthURL
	var authURL string
	dec := json.NewDecoder(bytes.NewReader(out))
	for dec.More() {
		var block struct {
			AuthURL      string `json:"AuthURL"`
			BackendState string `json:"BackendState"`
			Error        string `json:"Error"`
		}
		if err := dec.Decode(&block); err != nil {
			break
		}
		if block.Error != "" {
			return fmt.Errorf("tailscale up: %s", block.Error)
		}
		if block.AuthURL != "" {
			authURL = block.AuthURL
			break
		}
		// If already running, no auth needed
		if block.BackendState == "Running" {
			break
		}
	}

	return writeJSON(w, schema.LoginView{AuthURL: authURL})
}

// parseAuthURL extracts the auth URL from tailscale login's stderr output.
// Kept for reference but no longer used — we now use `tailscale up --json`.
func parseAuthURL(output string) string {
	for _, line := range strings.Split(output, "\n") {
		line = strings.TrimSpace(line)
		if strings.HasPrefix(line, "https://") {
			return line
		}
	}
	return ""
}

// Logout signs out of the tailnet by exec'ing `tailscale logout`. When purge
// is true, local node keys are removed so re-auth creates a fresh identity.
func (s *shim) Logout(ctx context.Context, purge bool) error {
	// The tailscale CLI's logout command does not have a --purge flag; instead,
	// signing out always deauthorizes the node. To fully wipe local state, we
	// remove the state file after logout completes.
	if err := s.run(ctx, "logout"); err != nil {
		return err
	}
	if purge {
		// Remove tailscaled's state file so re-auth gets a fresh node identity.
		// The path matches SAILSCALE_STATE_FILE in the vpn-plugin.
		statePath := "/home/nemo/.local/share/sailscale/tailscaled.state"
		if s.socket != "" {
			// If a custom socket was provided, the state file is likely in the
			// same directory. This is a best-effort heuristic.
			dir := strings.TrimSuffix(s.socket, "/tailscaled.sock")
			if dir != s.socket {
				statePath = dir + "/tailscaled.state"
			}
		}
		// Ignore errors: the file may not exist yet.
		_ = os.Remove(statePath)
	}
	return nil
}

// output execs the CLI and captures its stdout for parsing.
func (s *shim) output(ctx context.Context, args ...string) ([]byte, error) {
	cmd := exec.CommandContext(ctx, s.tailscalePath, s.cliArgs(args...)...)
	var stderr bytes.Buffer
	cmd.Stderr = &stderr
	out, err := cmd.Output()
	if err != nil {
		msg := strings.TrimSpace(stderr.String())
		if msg != "" {
			return nil, fmt.Errorf("tailscale %s: %s", args[0], msg)
		}
		return nil, fmt.Errorf("tailscale %s: %w", args[0], err)
	}
	return out, nil
}

func writeJSON(w io.Writer, v any) error {
	enc := json.NewEncoder(w)
	enc.SetIndent("", "  ")
	return enc.Encode(v)
}

// bundledTailscaleVersion is the Tailscale release bundled in the Sailscale
// RPM. It is set at build time via:
//
//	-ldflags "-X main.bundledTailscaleVersion=<version>"
//
// so the bundled version is surfaced independently of the running daemon.
var bundledTailscaleVersion = "unknown"
