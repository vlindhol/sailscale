//! Shim that execs the bundled tailscale CLI and translates its output.

use std::fs;
use std::io::{ErrorKind, Write};
use std::os::unix::net::UnixStream;
use std::path::Path;
use std::process::{Command, Stdio};

use crate::schema::{CLIVersion, DaemonStatus, LoginView, UpJsonBlock, VersionView};

/// UID of the device owner on Sailfish OS. Its name varies (nemo, defaultuser).
const OWNER_UID: &str = "100000";

/// Sailscale's state directory under the device owner's home, read from
/// /etc/passwd. The VPN plugin does the same lookup, so both agree on the path.
pub fn owner_state_dir() -> Option<String> {
    owner_state_dir_from(&fs::read_to_string("/etc/passwd").ok()?)
}

fn owner_state_dir_from(passwd: &str) -> Option<String> {
    passwd
        .lines()
        .map(|l| l.split(':').collect::<Vec<_>>())
        .find(|f| f.len() >= 6 && f[2] == OWNER_UID)
        .map(|f| format!("{}/.local/share/sailscale", f[5]))
}

/// Another Tailscale on the device (such as harbour-tailscale) uses the default
/// tun name and control socket. Ours uses sailscale0 and its own socket, so
/// either default being in use means a second Tailscale is running.
pub fn other_tailscale() -> bool {
    other_tailscale_at(
        Path::new("/sys/class/net/tailscale0"),
        Path::new("/run/tailscale/tailscaled.sock"),
    )
}

fn other_tailscale_at(tun: &Path, socket: &Path) -> bool {
    if tun.exists() {
        return true;
    }
    // A stale socket file refuses connections; only a live daemon counts.
    // PermissionDenied means a root-only socket exists, which a live daemon has.
    match UnixStream::connect(socket) {
        Ok(_) => true,
        Err(e) => e.kind() == ErrorKind::PermissionDenied,
    }
}

/// Read `--login-server URL` (or `--login-server=URL`) from the login arguments.
///
/// The URL is the control server, for example a Headscale server. It must start
/// with http:// or https://. An empty value means the default Tailscale server.
fn login_server_arg(cmd_args: &[String]) -> Result<Option<String>, String> {
    let mut value: Option<&str> = None;
    let mut i = 0;
    while i < cmd_args.len() {
        let arg = cmd_args[i].as_str();
        if arg == "--login-server" {
            value = Some(
                cmd_args
                    .get(i + 1)
                    .ok_or("--login-server requires a URL")?
                    .as_str(),
            );
            i += 2;
        } else if let Some(v) = arg.strip_prefix("--login-server=") {
            value = Some(v);
            i += 1;
        } else {
            return Err(format!("login: unknown argument {:?}", arg));
        }
    }
    match value.map(str::trim) {
        None | Some("") => Ok(None),
        Some(url) if url.starts_with("https://") || url.starts_with("http://") => {
            Ok(Some(url.to_string()))
        }
        Some(url) => Err(format!(
            "--login-server must start with https:// or http://, got {:?}",
            url
        )),
    }
}

/// Shim execs the bundled tailscale CLI's local features and re-emits a narrow,
/// stable JSON contract. It owns no Tailscale logic; everything is delegated.
pub struct Shim {
    /// Path to the bundled CLI to exec.
    tailscale_path: String,
    /// Optional tailscaled control socket to target.
    socket: Option<String>,
}

impl Shim {
    /// Create a new shim with the given CLI path and optional socket.
    pub fn new(tailscale_path: &str, socket: Option<&str>) -> Self {
        Self {
            tailscale_path: tailscale_path.to_string(),
            socket: socket.map(|s| s.to_string()),
        }
    }

    /// Build the CLI argument list, prefixing --socket when one was requested.
    fn cli_args(&self, args: &[&str]) -> Vec<String> {
        let mut out = Vec::with_capacity(args.len() + 2);
        if let Some(ref sock) = self.socket {
            out.push("--socket".to_string());
            out.push(sock.clone());
        }
        for arg in args {
            out.push(arg.to_string());
        }
        out
    }

    /// Bring the tailnet online by exec'ing `tailscale up`.
    pub fn up(&self) -> Result<(), String> {
        self.run(&["up"])
    }

    /// Take the tailnet offline by exec'ing `tailscale down`.
    pub fn down(&self) -> Result<(), String> {
        self.run(&["down"])
    }

    /// Initiate interactive login by exec'ing `tailscale up --json`.
    ///
    /// We use `up` instead of `login` because `up --json` provides structured
    /// output with the auth URL, while `login` only prints to stderr.
    pub fn login<W: Write>(&self, w: &mut W, cmd_args: &[String]) -> Result<(), String> {
        let mut up_args = vec![
            "up".to_string(),
            "--json".to_string(),
            "--timeout=5s".to_string(),
        ];
        if let Some(server) = login_server_arg(cmd_args)? {
            up_args.push(format!("--login-server={}", server));
        }
        let up_args: Vec<&str> = up_args.iter().map(|a| a.as_str()).collect();
        let args = self.cli_args(&up_args);

        let output = Command::new(&self.tailscale_path)
            .args(&args)
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .output()
            .map_err(|e| format!("failed to exec tailscale: {}", e))?;

        // We expect it to timeout while waiting for browser auth.
        // The first JSON block with AuthURL is emitted immediately.
        let stdout = String::from_utf8_lossy(&output.stdout);

        if stdout.is_empty() {
            let stderr = String::from_utf8_lossy(&output.stderr);
            let msg = stderr.trim();
            if !msg.is_empty() {
                return Err(format!("tailscale up: {}", msg));
            }
            return Err("tailscale up: no output".to_string());
        }

        // Parse JSON blocks looking for AuthURL
        let mut auth_url = String::new();
        for line in stdout.lines() {
            // Each line might be a complete JSON object
            if let Ok(block) = serde_json::from_str::<UpJsonBlock>(line) {
                if !block.error.is_empty() {
                    return Err(format!("tailscale up: {}", block.error));
                }
                if !block.auth_url.is_empty() {
                    auth_url = block.auth_url;
                    break;
                }
                // If already running, no auth needed
                if block.backend_state == "Running" {
                    break;
                }
            }
        }

        // Also try parsing the whole output as a single JSON object
        if auth_url.is_empty() {
            if let Ok(block) = serde_json::from_str::<UpJsonBlock>(&stdout) {
                if !block.error.is_empty() {
                    return Err(format!("tailscale up: {}", block.error));
                }
                auth_url = block.auth_url;
            }
        }

        write_json(w, &LoginView { auth_url })
    }

    /// Sign out of the tailnet by exec'ing `tailscale logout`.
    ///
    /// If purge is true, local state files are removed after logout.
    /// If args contains --keep-keys, it passes --keep-keys to logout.
    pub fn logout(&self, args: &[String], purge: bool) -> Result<(), String> {
        let mut cli_args = vec!["logout"];
        for arg in args {
            if arg == "--keep-keys" {
                cli_args.push("--keep-keys");
            }
        }

        self.run(&cli_args)?;

        if purge {
            // Remove tailscaled's state file so re-auth gets a fresh node identity.
            // The state file sits next to the socket (see the VPN plugin).
            if let Some(dir) = self
                .socket
                .as_deref()
                .and_then(|s| s.strip_suffix("/tailscaled.sock"))
            {
                // Ignore errors: the file may not exist yet.
                let _ = fs::remove_file(format!("{}/tailscaled.state", dir));
            }
        }

        Ok(())
    }

    /// Change tailscale settings by exec'ing `tailscale set` with the given args.
    pub fn set(&self, args: &[String]) -> Result<(), String> {
        let mut cli_args = vec!["set"];
        for arg in args {
            cli_args.push(arg);
        }
        self.run(&cli_args)
    }

    /// Exec `tailscale status --json`, parse, and re-emit the narrow stable view.
    pub fn status<W: Write>(&self, w: &mut W) -> Result<(), String> {
        let output = self.output(&["status", "--json"])?;

        let status: DaemonStatus = serde_json::from_str(&output)
            .map_err(|e| format!("parsing `tailscale status --json`: {}", e))?;

        write_json(w, &status.to_view())
    }

    /// Exec `tailscale version --json` and re-emit a narrow view.
    pub fn version<W: Write>(&self, w: &mut W, bundled_version: &str) -> Result<(), String> {
        let output = self.output(&["version", "--json"])?;

        let v: CLIVersion = serde_json::from_str(&output)
            .map_err(|e| format!("parsing `tailscale version --json`: {}", e))?;

        let view = VersionView {
            tailscale: bundled_version.to_string(),
            client: Some(v.long),
            daemon: v.daemon_long,
        };

        write_json(w, &view)
    }

    /// Run the CLI with the given args, streaming stdout/stderr to our own.
    fn run(&self, args: &[&str]) -> Result<(), String> {
        let cli_args = self.cli_args(args);

        let status = Command::new(&self.tailscale_path)
            .args(&cli_args)
            .stdin(Stdio::inherit())
            .stdout(Stdio::inherit())
            .stderr(Stdio::inherit())
            .status()
            .map_err(|e| format!("failed to exec tailscale: {}", e))?;

        if !status.success() {
            return Err(format!(
                "tailscale {}: exit code {}",
                args.first().unwrap_or(&""),
                status.code().unwrap_or(-1)
            ));
        }

        Ok(())
    }

    /// Run the CLI and capture its stdout for parsing.
    fn output(&self, args: &[&str]) -> Result<String, String> {
        let cli_args = self.cli_args(args);

        let output = Command::new(&self.tailscale_path)
            .args(&cli_args)
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .output()
            .map_err(|e| format!("failed to exec tailscale: {}", e))?;

        if !output.status.success() {
            let stderr = String::from_utf8_lossy(&output.stderr);
            let msg = stderr.trim();
            if !msg.is_empty() {
                return Err(format!(
                    "tailscale {}: {}",
                    args.first().unwrap_or(&""),
                    msg
                ));
            }
            return Err(format!(
                "tailscale {}: exit code {}",
                args.first().unwrap_or(&""),
                output.status.code().unwrap_or(-1)
            ));
        }

        Ok(String::from_utf8_lossy(&output.stdout).to_string())
    }
}

/// Write a value as pretty-printed JSON.
pub fn write_json<W: Write, T: serde::Serialize>(w: &mut W, v: &T) -> Result<(), String> {
    serde_json::to_writer_pretty(&mut *w, v).map_err(|e| format!("failed to write JSON: {}", e))?;
    writeln!(w).map_err(|e| format!("failed to write newline: {}", e))?;
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs;
    use std::os::unix::fs::PermissionsExt;

    #[test]
    fn test_owner_state_dir_from() {
        let passwd = "root:x:0:0::/root:/bin/sh\nnemo:x:100000:100000::/home/nemo:/bin/bash\n";
        assert_eq!(
            owner_state_dir_from(passwd).as_deref(),
            Some("/home/nemo/.local/share/sailscale")
        );
        assert_eq!(owner_state_dir_from("root:x:0:0::/root:/bin/sh\n"), None);
    }

    #[test]
    fn test_other_tailscale_at() {
        let dir = std::env::temp_dir().join(format!("sailscale-ot-{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        let tun = dir.join("tailscale0");
        let sock = dir.join("tailscaled.sock");

        assert!(!other_tailscale_at(&tun, &sock));

        let listener = std::os::unix::net::UnixListener::bind(&sock).unwrap();
        assert!(other_tailscale_at(&tun, &sock));
        // A stale socket file (no listener) does not count. Use a plain file here: a
        // dropped listener can stay alive for a moment in a child that another test forks.
        drop(listener);
        fs::remove_file(&sock).unwrap();
        fs::write(&sock, "").unwrap();
        assert!(!other_tailscale_at(&tun, &sock));

        fs::write(&tun, "").unwrap();
        assert!(other_tailscale_at(&tun, &sock));

        fs::remove_dir_all(&dir).unwrap();
    }

    fn strs(a: &[&str]) -> Vec<String> {
        a.iter().map(|s| s.to_string()).collect()
    }

    #[test]
    fn test_login_server_arg() {
        assert_eq!(login_server_arg(&[]), Ok(None));
        assert_eq!(login_server_arg(&strs(&["--login-server", ""])), Ok(None));
        assert_eq!(
            login_server_arg(&strs(&["--login-server", "https://hs.example.com"])),
            Ok(Some("https://hs.example.com".to_string()))
        );
        assert_eq!(
            login_server_arg(&strs(&["--login-server=https://hs.example.com"])),
            Ok(Some("https://hs.example.com".to_string()))
        );
        assert!(login_server_arg(&strs(&["--login-server"])).is_err());
        assert!(login_server_arg(&strs(&["--login-server", "hs.example.com"])).is_err());
        assert!(login_server_arg(&strs(&["--bogus"])).is_err());
    }

    #[test]
    fn test_cli_args_no_socket() {
        let shim = Shim::new("/usr/bin/tailscale", None);
        let args = shim.cli_args(&["status", "--json"]);
        assert_eq!(args, vec!["status", "--json"]);
    }

    #[test]
    fn test_cli_args_with_socket() {
        let shim = Shim::new("/usr/bin/tailscale", Some("/tmp/s.sock"));
        let args = shim.cli_args(&["status", "--json"]);
        assert_eq!(args, vec!["--socket", "/tmp/s.sock", "status", "--json"]);
    }

    /// Integration test: create a mock CLI script, run the shim, verify output.
    #[test]
    fn test_shim_status_integration() {
        let tmp = std::env::temp_dir().join("sailscale-shim-test");
        fs::create_dir_all(&tmp).unwrap();

        // Create a mock tailscale CLI that outputs fixture JSON
        let mock_cli = tmp.join("mock-tailscale");
        let status_json = r#"{"Version":"1.50.0","BackendState":"Running","TUN":true,"TailscaleIPs":["100.64.0.1"],"AuthURL":"","Self":{"DNSName":"myphone.tail1234.ts.net.","HostName":"myphone","TailscaleIPs":["100.64.0.1"],"Online":true},"Peer":{}}"#;

        fs::write(
            &mock_cli,
            format!(
                r#"#!/bin/sh
case "$1" in
    status) echo '{}';;
    version) echo '{{"long":"1.50.0","short":"1.50.0","daemonLong":"1.50.0"}}';;
    *) exit 1;;
esac
"#,
                status_json
            ),
        )
        .unwrap();

        // Make it executable
        let mut perms = fs::metadata(&mock_cli).unwrap().permissions();
        perms.set_mode(0o755);
        fs::set_permissions(&mock_cli, perms).unwrap();

        // Run the shim
        let shim = Shim::new(mock_cli.to_str().unwrap(), None);
        let mut output = Vec::new();
        shim.status(&mut output).expect("status should succeed");

        let output_str = String::from_utf8(output).unwrap();
        let parsed: serde_json::Value = serde_json::from_str(&output_str).unwrap();

        // Verify the stable output format
        assert_eq!(parsed["state"], "Running");
        assert_eq!(parsed["version"], "1.50.0");
        assert_eq!(parsed["tun"], true);
        assert_eq!(parsed["tailscaleIPs"][0], "100.64.0.1");
        // Check the renamed field
        assert!(parsed["self"].is_object(), "self field should exist");
        assert_eq!(parsed["self"]["name"], "myphone.tail1234.ts.net.");

        // Clean up
        let _ = fs::remove_dir_all(&tmp);
    }

    #[test]
    fn test_shim_version_integration() {
        let tmp = std::env::temp_dir().join("sailscale-shim-version-test");
        fs::create_dir_all(&tmp).unwrap();

        let mock_cli = tmp.join("mock-tailscale");
        fs::write(
            &mock_cli,
            r#"#!/bin/sh
echo '{"long":"1.50.0","short":"1.50.0","daemonLong":"1.50.0"}'
"#,
        )
        .unwrap();

        let mut perms = fs::metadata(&mock_cli).unwrap().permissions();
        perms.set_mode(0o755);
        fs::set_permissions(&mock_cli, perms).unwrap();

        let shim = Shim::new(mock_cli.to_str().unwrap(), None);
        let mut output = Vec::new();
        shim.version(&mut output, "1.50.0-bundled")
            .expect("version should succeed");

        let output_str = String::from_utf8(output).unwrap();
        let parsed: serde_json::Value = serde_json::from_str(&output_str).unwrap();

        assert_eq!(parsed["tailscale"], "1.50.0-bundled");
        assert_eq!(parsed["client"], "1.50.0");
        assert_eq!(parsed["daemon"], "1.50.0");

        let _ = fs::remove_dir_all(&tmp);
    }
}
