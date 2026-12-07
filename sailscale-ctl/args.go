package main

import (
	"fmt"

	c "github.com/vlindhol/sailscale/sailscale-ctl/internal/sailscale"
)

// parseArgs splits the argument list into the command, the bundled tailscale
// CLI path (from --tailscale/--tailscale=PATH), the tailscaled control socket
// to target (from --socket/--socket=PATH), and the --purge flag. The socket is
// empty when unset (tailscaled's own default is used). It returns an error when
// a flag is malformed, and "" for cmd when no command is present.
func parseArgs(args []string) (cmd, tailscalePath, socket string, purge bool, err error) {
	tailscalePath = c.TailscaleCLI
	for i := 0; i < len(args); i++ {
		a := args[i]
		switch {
		case a == "--tailscale":
			if i+1 >= len(args) {
				return "", "", "", false, fmt.Errorf("--tailscale requires a path")
			}
			tailscalePath = args[i+1]
			i++
		case len(a) >= len("--tailscale=") && a[:len("--tailscale=")] == "--tailscale=":
			tailscalePath = a[len("--tailscale="):]
		case a == "--socket":
			if i+1 >= len(args) {
				return "", "", "", false, fmt.Errorf("--socket requires a path")
			}
			socket = args[i+1]
			i++
		case len(a) >= len("--socket=") && a[:len("--socket=")] == "--socket=":
			socket = a[len("--socket="):]
		case a == "--purge":
			purge = true
		default:
			if cmd == "" {
				cmd = a
			} else {
				return "", "", "", false, fmt.Errorf("unexpected argument %q", a)
			}
		}
	}
	return cmd, tailscalePath, socket, purge, nil
}
