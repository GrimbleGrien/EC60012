# syntax=docker/dockerfile:1
# PVM 3.4.6 on Ubuntu 20.04 with libtirpc compatibility (WSL + Docker)
# Build: docker build -t pvm346 .
# Run:   docker run -it --rm pvm346
# In container compile: g++ myprog.cpp -o myprog -L$PVM_ROOT/lib/$PVM_ARCH -lpvm3
# Start PVM: pvm  (then: conf)

FROM ubuntu:20.04

ENV DEBIAN_FRONTEND=noninteractive \
    PVM_ROOT=/opt/pvm3 \
    PVM_ALLOW_ROOT=1

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
    build-essential \
    g++ \
    wget \
    tcsh \
    m4 \
    libtirpc-dev \
    rpcbind \
    ca-certificates \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /opt
RUN wget -q http://www.netlib.org/pvm3/pvm3.4.6.tgz \
 && rm -rf /opt/pvm_src "$PVM_ROOT" \
 && mkdir -p /opt/pvm_src \
 && tar -xzf pvm3.4.6.tgz -C /opt/pvm_src \
 && rm pvm3.4.6.tgz \
 && if [ -f /opt/pvm_src/lib/pvmgetarch ]; then mv /opt/pvm_src "$PVM_ROOT"; \
    elif [ -f /opt/pvm_src/pvm3/lib/pvmgetarch ]; then mv /opt/pvm_src/pvm3 "$PVM_ROOT"; \
    elif [ -f /opt/pvm_src/pvm3.4.6/lib/pvmgetarch ]; then mv /opt/pvm_src/pvm3.4.6 "$PVM_ROOT"; \
    else echo "PVM source dir not found after extract" && exit 1; fi

# Include demo source in the image for quick testing
COPY pvm_demo.c /opt/pvm_demo.c

# libtirpc compatibility for legacy RPC includes
RUN if [ ! -e /usr/include/rpc ]; then ln -s /usr/include/tirpc/rpc /usr/include/rpc; fi

# Build PVM with libtirpc headers and libs
RUN export CFLAGS="-I/usr/include/tirpc" \
 && export CPPFLAGS="-I/usr/include/tirpc" \
 && export LDFLAGS="-ltirpc" \
 && export LIBS="-ltirpc" \
 && export PVM_ARCH=$($PVM_ROOT/lib/pvmgetarch) \
 && cd $PVM_ROOT \
 && make

# Load PVM env vars for interactive shells
RUN printf '%s\n' \
  'export PVM_ROOT=/opt/pvm3' \
  'export PVM_ARCH=$($PVM_ROOT/lib/pvmgetarch)' \
  'export CPATH=$PVM_ROOT/include:$CPATH' \
  'export PATH=$PATH:$PVM_ROOT/lib:$PVM_ROOT/bin/$PVM_ARCH' \
  'export PVM_ALLOW_ROOT=1' \
  'export PVM_DPATH=/workspace:$PVM_ROOT/bin/$PVM_ARCH' \
  'export PVM_PATH=$PVM_DPATH' \
  > /etc/profile.d/pvm.sh

WORKDIR /workspace
CMD ["/bin/bash", "-l"]
