# The build machine for the H700 card: Ubuntu 22.04 (glibc 2.35, the newest
# the BaseOS 1.5.5 root can load), its aarch64 cross-compiler, and a sysroot
# made of the arm64 packages the binaries link against, unpacked into /sysroot.
#
#   docker build -t tortosxx-build build/
#   docker run --rm -v "$PWD":/src -v <downloads>:/dl -v <out>:/out tortosxx-build sh /src/build/build-all.sh
FROM ubuntu:22.04
ENV DEBIAN_FRONTEND=noninteractive
RUN sed -i 's/^deb /deb [arch=amd64] /' /etc/apt/sources.list \
 && printf '%s\n' \
      'deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports jammy main universe' \
      'deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports jammy-updates main universe' \
      > /etc/apt/sources.list.d/arm64.list \
 && dpkg --add-architecture arm64 \
 && apt-get update \
 && apt-get install -y --no-install-recommends \
      gcc-aarch64-linux-gnu g++-aarch64-linux-gnu binutils-aarch64-linux-gnu \
      make patch pkg-config file xz-utils ca-certificates zip unzip \
 && mkdir -p /tmp/debs /sysroot && cd /tmp/debs \
 && apt-get download \
      libasound2:arm64 libasound2-dev:arm64 \
      libsqlite3-0:arm64 libsqlite3-dev:arm64 \
      zlib1g:arm64 zlib1g-dev:arm64 \
      libegl1:arm64 libegl-dev:arm64 libgles2:arm64 libgles-dev:arm64 libglvnd0:arm64 \
 && for d in *.deb; do dpkg -x "$d" /sysroot; done \
 && rm -rf /tmp/debs /var/lib/apt/lists/*
