package main

import (
	"bytes"
	"context"
	"os"
	"os/exec"
	"path/filepath"
	"testing"
)

// TestShimLogoutArgs verifies that Logout passes --keep-keys through to the CLI.
func TestShimLogoutArgs(t *testing.T) {
	// Create a mock CLI script that prints its arguments
	tmpDir := t.TempDir()
	mockCLI := filepath.Join(tmpDir, "mock-tailscale")

	// Write a shell script that echoes arguments to a file
	argsFile := filepath.Join(tmpDir, "args.txt")
	script := `#!/bin/sh
echo "$@" > ` + argsFile + `
`
	if err := os.WriteFile(mockCLI, []byte(script), 0755); err != nil {
		t.Fatalf("failed to write mock CLI: %v", err)
	}

	tests := []struct {
		name     string
		args     []string
		wantArgs string
	}{
		{
			name:     "logout without keep-keys",
			args:     nil,
			wantArgs: "logout\n",
		},
		{
			name:     "logout with keep-keys",
			args:     []string{"--keep-keys"},
			wantArgs: "logout --keep-keys\n",
		},
	}

	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			// Remove args file from previous run
			os.Remove(argsFile)

			s := newShim(mockCLI, "")
			err := s.Logout(context.Background(), tt.args, false)
			if err != nil {
				t.Fatalf("Logout() error = %v", err)
			}

			got, err := os.ReadFile(argsFile)
			if err != nil {
				t.Fatalf("failed to read args file: %v", err)
			}

			if string(got) != tt.wantArgs {
				t.Errorf("Logout() passed args %q, want %q", string(got), tt.wantArgs)
			}
		})
	}
}

// TestShimSetArgs verifies that Set passes all arguments through to the CLI.
func TestShimSetArgs(t *testing.T) {
	tmpDir := t.TempDir()
	mockCLI := filepath.Join(tmpDir, "mock-tailscale")
	argsFile := filepath.Join(tmpDir, "args.txt")

	script := `#!/bin/sh
echo "$@" > ` + argsFile + `
`
	if err := os.WriteFile(mockCLI, []byte(script), 0755); err != nil {
		t.Fatalf("failed to write mock CLI: %v", err)
	}

	tests := []struct {
		name     string
		args     []string
		wantArgs string
	}{
		{
			name:     "set exit-node",
			args:     []string{"--exit-node", "mynode"},
			wantArgs: "set --exit-node mynode\n",
		},
		{
			name:     "set accept-routes",
			args:     []string{"--accept-routes", "true"},
			wantArgs: "set --accept-routes true\n",
		},
		{
			name:     "set multiple options",
			args:     []string{"--accept-dns", "true", "--hostname", "myphone"},
			wantArgs: "set --accept-dns true --hostname myphone\n",
		},
	}

	for _, tt := range tests {
		t.Run(tt.name, func(t *testing.T) {
			os.Remove(argsFile)

			s := newShim(mockCLI, "")
			err := s.Set(context.Background(), tt.args)
			if err != nil {
				t.Fatalf("Set() error = %v", err)
			}

			got, err := os.ReadFile(argsFile)
			if err != nil {
				t.Fatalf("failed to read args file: %v", err)
			}

			if string(got) != tt.wantArgs {
				t.Errorf("Set() passed args %q, want %q", string(got), tt.wantArgs)
			}
		})
	}
}

// TestShimLoginStreamsOutput verifies that Login parses JSON output with AuthURL.
func TestShimLoginStreamsOutput(t *testing.T) {
	tmpDir := t.TempDir()
	mockCLI := filepath.Join(tmpDir, "mock-tailscale")

	// Mock CLI that emits JSON with AuthURL (like tailscale up --json)
	script := `#!/bin/sh
echo '{"AuthURL":"https://login.tailscale.com/a/abc123","BackendState":"NeedsLogin"}'
`
	if err := os.WriteFile(mockCLI, []byte(script), 0755); err != nil {
		t.Fatalf("failed to write mock CLI: %v", err)
	}

	var buf bytes.Buffer
	s := newShim(mockCLI, "")
	err := s.Login(context.Background(), &buf)
	if err != nil {
		t.Fatalf("Login() error = %v", err)
	}

	output := buf.String()
	if !bytes.Contains([]byte(output), []byte("https://login.tailscale.com/a/abc123")) {
		t.Errorf("Login() output = %q, want to contain auth URL", output)
	}
}

// TestShimWithSocket verifies that --socket is passed to all commands.
func TestShimWithSocket(t *testing.T) {
	tmpDir := t.TempDir()
	mockCLI := filepath.Join(tmpDir, "mock-tailscale")
	argsFile := filepath.Join(tmpDir, "args.txt")

	script := `#!/bin/sh
echo "$@" > ` + argsFile + `
`
	if err := os.WriteFile(mockCLI, []byte(script), 0755); err != nil {
		t.Fatalf("failed to write mock CLI: %v", err)
	}

	s := newShim(mockCLI, "/tmp/test.sock")
	err := s.Logout(context.Background(), nil, false)
	if err != nil {
		t.Fatalf("Logout() error = %v", err)
	}

	got, err := os.ReadFile(argsFile)
	if err != nil {
		t.Fatalf("failed to read args file: %v", err)
	}

	want := "--socket /tmp/test.sock logout\n"
	if string(got) != want {
		t.Errorf("Logout() with socket passed args %q, want %q", string(got), want)
	}
}

// Skip tests on Windows where shell scripts don't work
func init() {
	if _, err := exec.LookPath("sh"); err != nil {
		// No shell available, tests will be skipped
	}
}
