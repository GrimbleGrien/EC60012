# PVM 3.4.6 via Docker (WSL)

This repo uses a Docker image to run **PVM 3.4.6** with C/C++ support on Windows 11 + WSL.

## Host Setup (WSL + Docker)

**Install WSL Ubuntu 20.04 (PowerShell, Admin):**

```bash
wsl --install -d Ubuntu-20.04
wsl --set-default-version 2
```

**Install Docker in WSL (Ubuntu 20.04):**

```bash
sudo apt update && sudo apt upgrade -y
sudo apt install docker.io -y
sudo service docker start
```

## Quick Start

**Build the image (from this folder):**

```bash
docker build -t pvm346 .
```

**Start PVM (Terminal 1):**

```bash
docker run -it --rm --name pvm346 -v "$PWD:/workspace" pvm346
pvm
```

**Build + run demo (Terminal 2):**

```bash
docker exec -it pvm346 /bin/bash
source /etc/profile.d/pvm.sh
make -C /workspace run
```

**View logs:**

```bash
cat /workspace/pvm_demo.log
# or fallback
cat /tmp/pvm_demo.log
```

## Useful PVM Commands

Inside the PVM console:

```text
conf
halt
```

## Build/Run Notes

- The container starts in `/workspace` by default.
- The image also includes `/opt/pvm_demo.c` if you do not mount the workspace.
- `PVM_DPATH` includes `/workspace`, so `spawn pvm_demo` should work.
- If it does not: `spawn /workspace/pvm_demo`.

## Compose (Optional)

```bash
docker compose up --build
```

## Make Targets

```bash
make        # build demo
make run    # build + run demo (clears lock)
make clean
```
