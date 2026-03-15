# PVM with Fortran via Docker on WSL (Windows 11)

A minimal, working setup for running **PVM (Parallel Virtual Machine) 3.4.6** with **Fortran (gfortran)** support using an Ubuntu 20.04 Docker container inside WSL.

## 1. Host Setup: WSL & Docker

Run these commands to initialize your environment.

**In Windows PowerShell (Administrator):**

```bash
# Install WSL Ubuntu and enforce WSL 2
wsl --install -d Ubuntu
wsl --set-default-version 2

# Launch WSL
wsl

```

**In WSL (Ubuntu) Terminal:**

```bash
# Update host and install Docker
sudo apt update && sudo apt upgrade -y
sudo apt install docker.io -y

# Start Docker and launch a Ubuntu 20.04 container
sudo service docker start
docker run -it ubuntu:20.04 /bin/bash

```

## 2. Container Setup: Build PVM

You are now **inside the Docker container**. Run the following to install dependencies, fetch PVM, and compile it.

```bash
# Install dependencies
apt update && apt install -y build-essential gfortran tcsh wget m4

# Download and extract PVM
cd /root
wget http://www.netlib.org/pvm3/pvm3.4.6.tgz
tar -xzf pvm3.4.6.tgz
cd pvm3

# Set environment variables
cat << 'EOF' >> ~/.bashrc
export PVM_ROOT=$HOME/pvm3
export PVM_ARCH=`$PVM_ROOT/lib/pvmgetarch`
export PATH=$PATH:$PVM_ROOT/lib:$PVM_ROOT/bin/$PVM_ARCH
export PVM_ALLOW_ROOT=1
EOF

# Apply variables and compile
source ~/.bashrc
make

```

*(Note: A successful build will populate `~/pvm3/lib/LINUX64/` with binaries like `pvm`, `pvmd3`, `libpvm3.a`, and `libfpvm3.a`)*.

## 3. Usage: Running PVM & Compiling Fortran

**Starting & Testing PVM:**

```bash
# Launch the PVM console
pvm

# Verify the daemon is running (should output: 1 host, 1 data format)
pvm> conf

```

**Compiling and Running a Fortran Program:**
*(Execute the compile command in the standard bash shell, then run the executable from inside the PVM console).*

```bash
# Compile
gfortran program.f -o program -L$PVM_ROOT/lib/$PVM_ARCH -lpvm3 -lfpvm3

# Run (inside PVM console)
pvm> spawn program

```

## 4. Lifecycle & Quick Reference

### Shutting Down Safely

```bash
# 1. Stop PVM (Inside PVM console)
pvm> halt 

# Fallback if pvmd3 daemon hangs: pkill pvmd3

# 2. Exit the container
exit

# 3. Shutdown WSL completely (Optional - in PowerShell)
wsl --shutdown

```

### Resuming Work Later (Summary Workflow)

When you return to WSL, your compiled environment is saved in the container.

```bash
# 1. Start Docker service
sudo service docker start

# 2. Find your container ID
docker ps -a

# 3. Restart and attach to the container
docker start -ai <container_id>

# 4. Start PVM
pvm

```