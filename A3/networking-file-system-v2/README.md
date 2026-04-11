# Distributed Filesystem v2 (Docker + Ubuntu + PVM Container)

This module runs in the same Ubuntu Docker container used by `A3`.  
Path inside container: `/workspace/networking-file-system-v2`.

## Distributed Simulation Modes (Confirmed)

This project is designed to be simulated as a distributed system in **multiple deployment modes**:

- **Single Docker container (current quick-start):** run `nm`, `ss`, and `client` as separate processes/terminals.
- **Multiple Docker containers:** run each role (`nm`, `ss`, `client`) in separate containers on the same Docker network.
- **Multiple machines/VMs:** run `nm` and one or more `ss` nodes on different hosts and point configs to reachable IP/port values.

As long as each node can reach the configured host/port endpoints over TCP, the same binaries and protocol flow apply.

## Tailscale Setup (WSL / Internet)

For internet-connected machines behind NAT/Wi-Fi routers, use Tailscale IPs (`100.x.x.x`) instead of public IP + port forwarding.

Install in WSL Ubuntu (both machines):

```bash
curl -fsSL https://tailscale.com/install.sh | sh
sudo tailscale up
tailscale ip -4
```

Use those IPs in config:

- Machine A (`nm`): set `configs/nm.yaml` `bind.host` to `A_TS_IP`
- Machine B (`ss`): set `configs/ss.yaml` `bind.host` to `B_TS_IP`, `nm.host` to `A_TS_IP`
- Machine B (`client`): set `configs/client.yaml` `nm.host` to `A_TS_IP`

Important for cross-machine reads/writes:

- `client -> ss` is a direct connection.
- If A's client reads files stored on B, A must also reach B's `ss` endpoint.
- With different Tailscale accounts, use device sharing in both directions if both sides need direct access.

Full 2-machine templates: see `setup.md`.

Useful Tailscale connectivity checks:

```bash
# local node + peers
tailscale status

# network health (DERP/UDP/NAT)
tailscale netcheck

# show this machine's tailnet IPv4
tailscale ip -4

# test direct reachability to peer (replace with peer TS IP)
tailscale ping <PEER_TS_IP>

# on peer machine, verify service port (replace values)
nc -vz <PEER_TS_IP> 9000
nc -vz <PEER_TS_IP> 9101
```

Expected before DFS start:

- Both machines visible in `tailscale status`
- `tailscale ping` succeeds both ways when both sides need direct `client -> ss` access
- `tailscale netcheck` shows a valid nearest DERP (not `unknown`)

## What It Provides

- Naming/metadata service (`nm`) with registry, routing, health monitor, and lock manager
- Storage service (`ss`) with lock-token enforced file operations
- Client CLI with `read`, `write`, `info`, `create`, `delete`, `copy`
- Snapshot + WAL durability
- Configurable YAML-style runtime settings

## Build (Inside Container)

```bash
cd /workspace/networking-file-system-v2
chmod +x scripts/build.sh scripts/test.sh
./scripts/build.sh
```

## Terminal-by-terminal quick start

Open 4 host terminals.

Terminal 1:

```bash
cd /mnt/c/Users/rajad/ACADEMIC/EC60012/A3
docker run -it --rm --name pvm346 -v "$PWD:/workspace" pvm346
source /etc/profile.d/pvm.sh
cd /workspace/networking-file-system-v2
chmod +x scripts/build.sh scripts/test.sh scripts/start_nm.sh scripts/start_ss.sh scripts/start_client.sh
./scripts/start_nm.sh
```

Terminal 2:

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ./scripts/start_ss.sh"
```

Terminal 3:

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ./scripts/start_client.sh"
```

Terminal 4:

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && tail -f state/nm.log state/ss.log state/client.log"
```

Client smoke test choices:
- `4` then `alpha`
- `2` then `alpha` then `hello`
- `1` then `alpha`
- `3` then `alpha`
- `5` then `alpha`
- `7`

If you get `Failed to route request`, reset and restart:

```bash
docker exec -it pvm346 /bin/bash -lc "pkill -f './bin/nm|./bin/ss|./bin/client' || true; cd /workspace/networking-file-system-v2 && rm -f state/*.log state/*.wal state/*.snapshot"
```

Quick helper (build + start NM):

```bash
cd /workspace/networking-file-system-v2
chmod +x scripts/start_nm.sh scripts/start_ss.sh scripts/start_client.sh
./scripts/start_nm.sh
```

Quick helper (start SS in another terminal):

```bash
cd /workspace/networking-file-system-v2
./scripts/start_ss.sh
```

Quick helper (start client in another terminal):

```bash
cd /workspace/networking-file-system-v2
./scripts/start_client.sh
```

## Run Tests

```bash
cd /workspace/networking-file-system-v2
./scripts/test.sh
```

## Run Services + Client

Terminal 1:

```bash
cd /workspace/networking-file-system-v2
./bin/nm configs/nm.yaml | tee state/nm.log
```

Terminal 2:

```bash
cd /workspace/networking-file-system-v2
./bin/ss configs/ss.yaml | tee state/ss.log
```

Terminal 3:

```bash
cd /workspace/networking-file-system-v2
./bin/client configs/client.yaml | tee state/client.log
```

## Logging

Tail all logs:

```bash
cd /workspace/networking-file-system-v2
tail -f state/nm.log state/ss.log state/client.log
```

Show first 200 lines of each:

```bash
cd /workspace/networking-file-system-v2
sed -n '1,200p' state/nm.log
sed -n '1,200p' state/ss.log
sed -n '1,200p' state/client.log
```

## Protocol Summary

- Framed TCP JSON messages (`uint32_be length` + JSON payload)
- Client -> NM: route + lock acquire/release
- Client -> SS: data plane operations
- SS -> NM: registration, heartbeat, metadata updates

## Health and Locking

- Health states: `HEALTHY -> SUSPECT -> UNHEALTHY -> RECOVERING -> HEALTHY`
- NM reroutes away from unhealthy nodes
- Per-file RW lock tokens are issued by NM and validated by SS
