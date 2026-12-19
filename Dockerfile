from debian:trixie as base

run apt update

# build tools
run apt install -y \
  build-essential \
  pkg-config \
  inotify-tools \
  git \
  scdoc 

# dependencies
run apt install -y \
  libwayland-dev \
  libcairo2-dev \
  libxkbcommon-dev

entrypoint bash

from base as tooling

# development tools
run apt install -y clangd bear man

workdir /src
entrypoint bash
