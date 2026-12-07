//! JSON schema types for sailscale-ctl.
//!
//! This module pins the subset of the bundled tailscale CLI's JSON output that
//! sailscale-ctl depends on, and defines the narrow, stable JSON it re-emits.

use serde::{Deserialize, Deserializer, Serialize};
use std::collections::HashMap;

/// Deserialize a value that might be null as the default.
fn deserialize_null_default<'de, D, T>(deserializer: D) -> Result<T, D::Error>
where
    D: Deserializer<'de>,
    T: Default + Deserialize<'de>,
{
    let opt = Option::deserialize(deserializer)?;
    Ok(opt.unwrap_or_default())
}

// ============================================================================
// Output views (the stable JSON sailscale-ctl emits)
// ============================================================================

/// The stable JSON sailscale-ctl emits for a status command.
#[derive(Debug, Serialize)]
pub struct StatusView {
    pub state: String,
    pub version: String,
    pub tun: bool,
    #[serde(rename = "tailscaleIPs", skip_serializing_if = "Vec::is_empty")]
    pub tailscale_ips: Vec<String>,
    #[serde(rename = "authURL", skip_serializing_if = "Option::is_none")]
    pub auth_url: Option<String>,
    #[serde(rename = "self", skip_serializing_if = "Option::is_none")]
    pub self_peer: Option<PeerView>,
    pub peers: Vec<PeerView>,
}

/// A single peer as sailscale-ctl surfaces it.
#[derive(Debug, Serialize)]
pub struct PeerView {
    pub name: String,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub ips: Vec<String>,
    pub online: bool,
}

/// The stable JSON sailscale-ctl emits for a version command.
#[derive(Debug, Serialize)]
pub struct VersionView {
    pub tailscale: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub client: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub daemon: Option<String>,
}

/// The stable JSON sailscale-ctl emits for a login command.
#[derive(Debug, Serialize)]
pub struct LoginView {
    /// The URL the user must visit to authenticate. Empty string if the device
    /// is already authenticated or if login failed to produce a URL.
    #[serde(rename = "authURL")]
    pub auth_url: String,
}

// ============================================================================
// Daemon types (the CLI's JSON we parse)
// ============================================================================

/// Subset of the CLI's `status --json` (ipnstate.Status) that we read.
#[derive(Debug, Deserialize)]
#[serde(rename_all = "PascalCase")]
pub struct DaemonStatus {
    pub version: String,
    pub backend_state: String,
    #[serde(rename = "TUN")]
    pub tun: bool,
    #[serde(
        default,
        rename = "TailscaleIPs",
        deserialize_with = "deserialize_null_default"
    )]
    pub tailscale_ips: Vec<String>,
    #[serde(default, rename = "AuthURL")]
    pub auth_url: String,
    #[serde(rename = "Self")]
    pub self_peer: Option<PeerStatus>,
    #[serde(default, deserialize_with = "deserialize_null_default")]
    pub peer: HashMap<String, PeerStatus>,
}

impl DaemonStatus {
    /// Project the daemon status into the narrow, stable status view.
    pub fn to_view(&self) -> StatusView {
        let self_peer = self.self_peer.as_ref().map(|p| PeerView {
            name: p.name(),
            ips: p.tailscale_ips.clone(),
            online: p.online,
        });

        let mut peers: Vec<PeerView> = self
            .peer
            .values()
            .map(|p| PeerView {
                name: p.name(),
                ips: p.tailscale_ips.clone(),
                online: p.online,
            })
            .collect();
        peers.sort_by(|a, b| a.name.cmp(&b.name));

        StatusView {
            state: self.backend_state.clone(),
            version: self.version.clone(),
            tun: self.tun,
            tailscale_ips: self.tailscale_ips.clone(),
            auth_url: if self.auth_url.is_empty() {
                None
            } else {
                Some(self.auth_url.clone())
            },
            self_peer,
            peers,
        }
    }
}

/// Subset of a peer's status we read.
#[derive(Debug, Deserialize)]
#[serde(rename_all = "PascalCase")]
pub struct PeerStatus {
    #[serde(default, rename = "DNSName")]
    pub dns_name: String,
    #[serde(default)]
    pub host_name: String,
    #[serde(
        default,
        rename = "TailscaleIPs",
        deserialize_with = "deserialize_null_default"
    )]
    pub tailscale_ips: Vec<String>,
    #[serde(default)]
    pub online: bool,
}

impl PeerStatus {
    /// Returns the peer's DNS name, falling back to its host name.
    pub fn name(&self) -> String {
        if !self.dns_name.is_empty() {
            self.dns_name.clone()
        } else {
            self.host_name.clone()
        }
    }
}

/// Subset of `tailscale version --json` that we read.
#[derive(Debug, Deserialize)]
pub struct CLIVersion {
    pub long: String,
    #[serde(default)]
    #[allow(dead_code)]
    pub short: String,
    #[serde(rename = "daemonLong")]
    pub daemon_long: Option<String>,
}

/// JSON block from `tailscale up --json` output.
#[derive(Debug, Deserialize)]
#[serde(rename_all = "PascalCase")]
pub struct UpJsonBlock {
    #[serde(default, rename = "AuthURL")]
    pub auth_url: String,
    #[serde(default)]
    pub backend_state: String,
    #[serde(default)]
    pub error: String,
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_daemon_status_to_view() {
        let json = r#"{
            "Version": "1.50.0",
            "BackendState": "Running",
            "TUN": true,
            "TailscaleIPs": ["100.64.0.1"],
            "AuthURL": "",
            "Self": {
                "DNSName": "myphone.tail1234.ts.net.",
                "HostName": "myphone",
                "TailscaleIPs": ["100.64.0.1"],
                "Online": true
            },
            "Peer": {
                "abc123": {
                    "DNSName": "laptop.tail1234.ts.net.",
                    "HostName": "laptop",
                    "TailscaleIPs": ["100.64.0.2"],
                    "Online": true
                }
            }
        }"#;

        let status: DaemonStatus = serde_json::from_str(json).unwrap();
        let view = status.to_view();

        assert_eq!(view.state, "Running");
        assert_eq!(view.version, "1.50.0");
        assert!(view.tun);
        assert_eq!(view.tailscale_ips, vec!["100.64.0.1"]);
        assert!(view.auth_url.is_none());
        assert!(view.self_peer.is_some());
        assert_eq!(view.peers.len(), 1);
        assert_eq!(view.peers[0].name, "laptop.tail1234.ts.net.");
    }

    /// Test parsing real CLI output where many fields are null (from CI).
    #[test]
    fn test_daemon_status_with_nulls() {
        // This is the actual JSON from `tailscale status --json` when not logged in
        let json = r#"{
            "Version": "1.104.7-tfb3b9b296-g0651cc45e",
            "TUN": false,
            "BackendState": "NeedsLogin",
            "AuthURL": "",
            "TailscaleIPs": null,
            "Self": {
                "ID": "",
                "NodeID": 0,
                "PublicKey": "nodekey:0000000000000000000000000000000000000000000000000000000000000000",
                "HostName": "runnervm",
                "DNSName": "",
                "OS": "linux",
                "UserID": 0,
                "TailscaleIPs": null,
                "Addrs": [],
                "CurAddr": "",
                "Relay": "",
                "RxBytes": 0,
                "TxBytes": 0,
                "Online": false,
                "ExitNode": false,
                "Active": false,
                "PeerAPIURL": null,
                "InNetworkMap": false,
                "InMagicSock": false,
                "InEngine": false
            },
            "Health": ["Tailscale is stopped."],
            "MagicDNSSuffix": "",
            "CurrentTailnet": null,
            "CertDomains": null,
            "Peer": null,
            "User": null,
            "ClientVersion": null
        }"#;

        let status: DaemonStatus = serde_json::from_str(json).unwrap();
        let view = status.to_view();

        assert_eq!(view.state, "NeedsLogin");
        assert_eq!(view.version, "1.104.7-tfb3b9b296-g0651cc45e");
        assert!(!view.tun);
        assert!(view.tailscale_ips.is_empty());
        assert!(view.auth_url.is_none());
        assert!(view.self_peer.is_some());
        assert!(view.peers.is_empty());
    }

    #[test]
    fn test_cli_version_parse() {
        let json = r#"{"long":"1.50.0","short":"1.50.0","daemonLong":"1.50.0"}"#;
        let v: CLIVersion = serde_json::from_str(json).unwrap();
        assert_eq!(v.long, "1.50.0");
        assert_eq!(v.daemon_long, Some("1.50.0".to_string()));
    }

    #[test]
    fn test_up_json_block_parse() {
        let json =
            r#"{"AuthURL":"https://login.tailscale.com/a/abc123","BackendState":"NeedsLogin"}"#;
        let block: UpJsonBlock = serde_json::from_str(json).unwrap();
        assert_eq!(block.auth_url, "https://login.tailscale.com/a/abc123");
        assert_eq!(block.backend_state, "NeedsLogin");
    }
}
