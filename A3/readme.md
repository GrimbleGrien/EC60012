# PVM + Distributed Filesystem v2 via Docker (WSL)

This project runs on a Docker image with **PVM 3.4.6** and Ubuntu.  
It supports both:
- `A3/pvm_demo.c` (PVM demo)
- `A3/networking-file-system-v2` (distributed filesystem v2)

## Host Setup (WSL + Docker)

Install WSL Ubuntu 20.04 (PowerShell, Admin):

```bash
wsl --install -d Ubuntu-20.04
wsl --set-default-version 2
```

Install Docker in WSL (Ubuntu 20.04):

```bash
sudo apt update && sudo apt upgrade -y
sudo apt install docker.io -y
sudo service docker start
```

## Build Container

From `A3/`:

```bash
docker build -t pvm346 .
```

Start the container:

```bash
docker run -it --rm --name pvm346 -v "$PWD:/workspace" pvm346
source /etc/profile.d/pvm.sh
```

## Run PVM Demo

Terminal 1 (inside container):

```bash
pvm
```

Terminal 2 (host shell):

```bash
docker exec -it pvm346 /bin/bash -lc "source /etc/profile.d/pvm.sh && make -C /workspace run"
```

View logs:

```bash
docker exec -it pvm346 /bin/bash -lc "cat /workspace/pvm_demo.log || cat /tmp/pvm_demo.log"
```

## Run Distributed Filesystem v2

The v2 code is at `/workspace/networking-file-system-v2`.

### Terminal-by-terminal quick start (recommended)

Open 4 WSL terminals on host.

Terminal 1 (host): start container shell

```bash
cd /mnt/c/Users/rajad/ACADEMIC/EC60012/A3
docker run -it --rm --name pvm346 -v "$PWD:/workspace" pvm346
source /etc/profile.d/pvm.sh
cd /workspace/networking-file-system-v2
chmod +x scripts/build.sh scripts/test.sh scripts/start_nm.sh scripts/start_ss.sh scripts/start_client.sh
./scripts/start_nm.sh
```

Terminal 2 (host): start storage server

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ./scripts/start_ss.sh"
```

Terminal 3 (host): start client

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ./scripts/start_client.sh"
```

Terminal 4 (host): watch logs

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && tail -f state/nm.log state/ss.log state/client.log"
```

### Client test sequence

In Terminal 3, type these choices one by one when prompted:
- `4` then `alpha`
- `2` then `alpha` then `hello`
- `1` then `alpha`
- `3` then `alpha`
- `5` then `alpha`
- `7`

### If routing fails (`Failed to route request`)

Run this hard reset from any host terminal:

```bash
docker exec -it pvm346 /bin/bash -lc "pkill -f './bin/nm|./bin/ss|./bin/client' || true; cd /workspace/networking-file-system-v2 && rm -f state/*.log state/*.wal state/*.snapshot"
```

Then restart Terminal 1, 2, and 3 commands above in order.

### Manual build/test commands (optional)

Build v2 binaries:

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && chmod +x scripts/build.sh scripts/test.sh && ./scripts/build.sh"
```

Run unit tests:

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ./scripts/test.sh"
```

Terminal 1 (NM service):

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ./bin/nm configs/nm.yaml | tee state/nm.log"
```

Terminal 2 (SS service):

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ./bin/ss configs/ss.yaml | tee state/ss.log"
```

Terminal 3 (Client CLI):

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ./bin/client configs/client.yaml | tee state/client.log"
```

## DFS Logs

Live tail logs:

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && tail -f state/nm.log state/ss.log state/client.log"
```

Read full logs:

```bash
docker exec -it pvm346 /bin/bash -lc "cd /workspace/networking-file-system-v2 && ls -lah state && sed -n '1,200p' state/nm.log && sed -n '1,200p' state/ss.log && sed -n '1,200p' state/client.log"
```

## Useful PVM Commands

Inside the `pvm` console:

```text
conf
halt
```

## Compose (Optional)

```bash
docker compose up --build
```

## Notes

- Container working directory is `/workspace`.
- `PVM_DPATH` includes `/workspace`, so `spawn pvm_demo` should work.
- If not, use `spawn /workspace/pvm_demo`.
- DFS service logs are stored in `A3/networking-file-system-v2/state/`.
