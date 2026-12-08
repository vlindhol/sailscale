//! Argument parsing for sailscale-ctl.

/// Default path to the bundled tailscale CLI.
pub const DEFAULT_TAILSCALE_CLI: &str = "/usr/bin/sailscale-tailscale";

/// Parsed command-line arguments.
#[derive(Debug)]
pub struct Args {
    /// Path to the bundled tailscale CLI.
    pub tailscale_path: String,
    /// Optional tailscaled control socket path.
    pub socket: Option<String>,
    /// The subcommand (up, down, login, logout, set, status, version).
    pub command: Option<String>,
    /// Arguments to pass to the subcommand.
    pub cmd_args: Vec<String>,
    /// Whether --purge was specified (for logout).
    pub purge: bool,
}

impl Args {
    /// Parse command-line arguments.
    ///
    /// Returns an error if a flag is malformed.
    pub fn parse(args: &[String]) -> Result<Self, String> {
        let mut tailscale_path = DEFAULT_TAILSCALE_CLI.to_string();
        let mut socket: Option<String> = None;
        let mut command: Option<String> = None;
        let mut cmd_args: Vec<String> = Vec::new();
        let mut purge = false;

        let mut i = 0;
        while i < args.len() {
            let arg = &args[i];

            // Once we have the command, collect remaining args as command arguments
            if command.is_some() {
                cmd_args.push(arg.clone());
                i += 1;
                continue;
            }

            if arg == "--tailscale" {
                if i + 1 >= args.len() {
                    return Err("--tailscale requires a path".to_string());
                }
                tailscale_path = args[i + 1].clone();
                i += 2;
            } else if let Some(path) = arg.strip_prefix("--tailscale=") {
                tailscale_path = path.to_string();
                i += 1;
            } else if arg == "--socket" {
                if i + 1 >= args.len() {
                    return Err("--socket requires a path".to_string());
                }
                socket = Some(args[i + 1].clone());
                i += 2;
            } else if let Some(path) = arg.strip_prefix("--socket=") {
                socket = Some(path.to_string());
                i += 1;
            } else if arg == "--purge" {
                purge = true;
                i += 1;
            } else {
                command = Some(arg.clone());
                i += 1;
            }
        }

        Ok(Args {
            tailscale_path,
            socket,
            command,
            cmd_args,
            purge,
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn args(s: &[&str]) -> Vec<String> {
        s.iter().map(|x| x.to_string()).collect()
    }

    #[test]
    fn test_no_args() {
        let parsed = Args::parse(&[]).unwrap();
        assert!(parsed.command.is_none());
        assert!(parsed.cmd_args.is_empty());
        assert_eq!(parsed.tailscale_path, DEFAULT_TAILSCALE_CLI);
        assert!(parsed.socket.is_none());
        assert!(!parsed.purge);
    }

    #[test]
    fn test_command_only() {
        let parsed = Args::parse(&args(&["status"])).unwrap();
        assert_eq!(parsed.command, Some("status".to_string()));
    }

    #[test]
    fn test_tailscale_flag_before_command() {
        let parsed = Args::parse(&args(&["--tailscale", "/tmp/tailscale", "status"])).unwrap();
        assert_eq!(parsed.command, Some("status".to_string()));
        assert_eq!(parsed.tailscale_path, "/tmp/tailscale");
    }

    #[test]
    fn test_command_with_args() {
        let parsed = Args::parse(&args(&[
            "set",
            "--exit-node",
            "mynode",
            "--accept-routes",
            "true",
        ]))
        .unwrap();
        assert_eq!(parsed.command, Some("set".to_string()));
        assert_eq!(
            parsed.cmd_args,
            vec!["--exit-node", "mynode", "--accept-routes", "true"]
        );
    }

    #[test]
    fn test_tailscale_equals_form() {
        let parsed = Args::parse(&args(&["--tailscale=/tmp/tailscale", "down"])).unwrap();
        assert_eq!(parsed.tailscale_path, "/tmp/tailscale");
    }

    #[test]
    fn test_socket_flag() {
        let parsed = Args::parse(&args(&["--socket", "/tmp/s.sock", "status"])).unwrap();
        assert_eq!(parsed.command, Some("status".to_string()));
        assert_eq!(parsed.socket, Some("/tmp/s.sock".to_string()));
    }

    #[test]
    fn test_socket_equals_form() {
        let parsed = Args::parse(&args(&["--socket=/tmp/s.sock", "status"])).unwrap();
        assert_eq!(parsed.socket, Some("/tmp/s.sock".to_string()));
    }

    #[test]
    fn test_tailscale_no_value() {
        let err = Args::parse(&args(&["--tailscale"])).unwrap_err();
        assert!(err.contains("requires a path"));
    }

    #[test]
    fn test_socket_no_value() {
        let err = Args::parse(&args(&["--socket"])).unwrap_err();
        assert!(err.contains("requires a path"));
    }

    #[test]
    fn test_logout_keep_keys() {
        let parsed = Args::parse(&args(&["logout", "--keep-keys"])).unwrap();
        assert_eq!(parsed.command, Some("logout".to_string()));
        assert_eq!(parsed.cmd_args, vec!["--keep-keys"]);
    }

    #[test]
    fn test_purge_flag() {
        let parsed = Args::parse(&args(&["--purge", "logout"])).unwrap();
        assert_eq!(parsed.command, Some("logout".to_string()));
        assert!(parsed.purge);
    }
}
