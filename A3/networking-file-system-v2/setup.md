# Two-Machine Internet Setup (Machine A: NM, Machine B: SS + Client)

This template configures:

- `Machine A` as Naming Manager (`nm`)
- `Machine B` as Storage Server (`ss`) + Client (`client`)

Assume:

- `A_PUBLIC_IP` = public IP or DNS of Machine A
- `B_PUBLIC_IP` = public IP or DNS of Machine B

## 1) Machine A Config (`configs/nm.yaml`)

```yaml
bind:
  host: 0.0.0.0
  port: 9000
health:
  heartbeat_interval_ms: 1000
  miss_threshold: 5
  stabilization_ticks: 2
lock:
  ttl_ms: 10000
  wait_ms: 5000
  poll_ms: 50
storage:
  wal_path: state/nm.wal
  snapshot_path: state/nm.snapshot
pvm:
  enabled: false
```

## 2) Machine B Config (`configs/ss.yaml`)

```yaml
node:
  id: ss-1
  root_path: data/ss1
  epoch: 1
bind:
  host: 0.0.0.0
  port: 9101
nm:
  host: A_PUBLIC_IP
  port: 9000
health:
  heartbeat_interval_ms: 1000
pvm:
  enabled: false
```

## 3) Machine B Client Config (`configs/client.yaml`)

```yaml
nm:
  host: A_PUBLIC_IP
  port: 9000
client:
  request_timeout_ms: 4000
  retry_count: 3
  retry_backoff_ms: 300
  client_id: cli-b1
```

## 4) Firewall / Network Rules

- On Machine A, allow inbound `TCP 9000`
- On Machine B, allow inbound `TCP 9101`
- Machine B must reach `A_PUBLIC_IP:9000` (register + heartbeats + route)
- Clients must reach `B_PUBLIC_IP:9101` (data operations)

## 5) Start Order

1. Start `nm` on Machine A
2. Start `ss` on Machine B
3. Start `client` on Machine B

## 6) Verify

- On Machine B `ss.log`: should show `register ok`
- On Machine A `nm.log`: should show route requests and healthy heartbeats
- Create/read from client should succeed

## 7) Topology Note

This is hub-and-spoke, not full peer-to-peer:

- `nm` is the coordinator
- `ss` nodes are storage peers registering to `nm`
- `client` routes via `nm`, then talks directly to selected `ss`

## 8) Security Note

Current transport is plain TCP JSON (no TLS/auth). For internet deployment, use a VPN/tunnel (WireGuard/Tailscale/SSH tunnel) or add TLS + authentication before exposing ports publicly.

## 9) Tailscale on WSL Ubuntu (Recommended)

Use this when both machines are behind Wi-Fi routers/NAT and you want direct connectivity without port forwarding.

### Important WSL note

- If you run Tailscale on Windows host and inside WSL 2 at the same time, connectivity can break.
- For this setup, run Tailscale in WSL Ubuntu only for the DFS nodes.

### Step A: Install Tailscale inside WSL Ubuntu (both machines)

```bash
curl -fsSL https://tailscale.com/install.sh | sh
sudo tailscale up
tailscale ip -4
```
**Note:** Use mobile data to download if `curl` fails.

Copy each machine's Tailscale IPv4:

- `A_TS_IP` for Machine A (NM)
- `B_TS_IP` for Machine B (SS/client)

### Step B: Use Tailscale IPs in DFS configs
**Note.** You need to share devices to each other to allow two way file transfer. In Tailscale Admin Console, use email id to share link. For best results use mobile data for connection.

Machine A (`configs/nm.yaml`):

```yaml
bind:
  host: A_TS_IP
  port: 9000
health:
  heartbeat_interval_ms: 1000
  miss_threshold: 5
  stabilization_ticks: 2
lock:
  ttl_ms: 10000
  wait_ms: 5000
  poll_ms: 50
storage:
  wal_path: state/nm.wal
  snapshot_path: state/nm.snapshot
pvm:
  enabled: false
```

Machine B (`configs/ss.yaml`):

```yaml
node:
  id: ss-1
  root_path: data/ss1
  epoch: 1
bind:
  host: B_TS_IP
  port: 9101
nm:
  host: A_TS_IP
  port: 9000
health:
  heartbeat_interval_ms: 1000
pvm:
  enabled: false
```

Machine B (`configs/client.yaml`):

```yaml
nm:
  host: A_TS_IP
  port: 9000
client:
  request_timeout_ms: 4000
  retry_count: 3
  retry_backoff_ms: 300
  client_id: cli-b1
```

### Step C: Run

1. Start NM on Machine A
2. Start SS on Machine B
3. Start client on Machine B

### Step D: Verify

```bash
tailscale status
ping A_TS_IP
ping B_TS_IP
```

Then run DFS create/read/write from client.
