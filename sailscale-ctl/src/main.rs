//! sailscale-ctl: Sailscale control binary
//!
//! A thin shim over the bundled tailscale CLI. It execs the CLI's local features
//! (up, down, login, logout, set, status, version) that talk to tailscaled over
//! its LocalAPI, and translates their JSON output for a narrow machine contract.
//!
//! Boundary: sailscale-ctl owns no Tailscale logic and does not talk to the
//! LocalAPI itself — peer negotiation, DERP, WireGuard, routing, and DNS all
//! live in tailscaled. Every action here is delegated to the bundled CLI.

mod args;
mod schema;
mod shim;

use std::io;
use std::process::ExitCode;

use args::Args;
use shim::Shim;

const USAGE: &str = r#"sailscale-ctl — drive a local tailscaled via the bundled tailscale CLI

Usage:
  sailscale-ctl [--tailscale PATH] [--socket PATH] <command> [args...]

Commands (local features only):
  up       bring the tailnet online
  down     take the tailnet offline
  login    start interactive login (prints auth URL)
           --login-server URL  use this control server, for example Headscale
  logout   sign out of the tailnet (--purge to wipe local state, --keep-keys to preserve keys)
  set      change settings (--exit-node, --accept-routes, --accept-dns, --hostname)
  status   print self status, Tailscale IPs, and peers (JSON)
  version  print the bundled and client tailscale versions (JSON)
  conflict print whether another Tailscale runs on this device (JSON)

Flags:
  --tailscale PATH   path to the bundled tailscale CLI
                     (default: /usr/bin/sailscale-tailscale)
  --socket PATH      tailscaled control socket to target
                     (default: tailscaled.sock in the state directory
                     under UID 100000's home)
  --purge            with logout: remove local state/keys (default: false)
  -h, --help         show this help
"#;

/// The bundled Tailscale version, set at build time via:
///   SAILSCALE_TAILSCALE_VERSION=x.y.z cargo build
/// Falls back to "unknown" if not set.
const BUNDLED_TAILSCALE_VERSION: &str = match option_env!("SAILSCALE_TAILSCALE_VERSION") {
    Some(v) => v,
    None => "unknown",
};

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();

    if args.iter().any(|a| a == "-h" || a == "--help") {
        print!("{}", USAGE);
        return ExitCode::SUCCESS;
    }

    let parsed = match Args::parse(&args) {
        Ok(a) => a,
        Err(e) => {
            eprintln!("sailscale-ctl: {}\n\n{}", e, USAGE);
            return ExitCode::from(2);
        }
    };

    let socket = parsed
        .socket
        .or_else(|| shim::owner_state_dir().map(|d| format!("{}/tailscaled.sock", d)));
    let shim = Shim::new(&parsed.tailscale_path, socket.as_deref());
    let mut stdout = io::stdout().lock();

    let result = match parsed.command.as_deref() {
        Some("up") => shim.up(),
        Some("down") => shim.down(),
        Some("login") => shim.login(&mut stdout, &parsed.cmd_args),
        Some("logout") => shim.logout(&parsed.cmd_args, parsed.purge),
        Some("set") => shim.set(&parsed.cmd_args),
        Some("status") => shim.status(&mut stdout),
        Some("version") => shim.version(&mut stdout, BUNDLED_TAILSCALE_VERSION),
        Some("conflict") => shim::write_json(
            &mut stdout,
            &serde_json::json!({ "otherTailscale": shim::other_tailscale() }),
        ),
        Some(cmd) => {
            eprintln!("sailscale-ctl: unknown command {:?}\n\n{}", cmd, USAGE);
            return ExitCode::from(2);
        }
        None => {
            eprint!("{}", USAGE);
            return ExitCode::from(2);
        }
    };

    if let Err(e) = result {
        eprintln!("sailscale-ctl: {}", e);
        return ExitCode::FAILURE;
    }

    ExitCode::SUCCESS
}
