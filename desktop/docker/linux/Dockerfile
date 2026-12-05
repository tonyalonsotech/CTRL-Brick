# Build image for tools/build_vst3_linux.sh: Ubuntu 24.04 (the desktop it targets), gcc, and the VST3 editor's libraries.
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    build-essential pkg-config libcairo2-dev libfreetype-dev libx11-dev python3 python3-pil xvfb xauth binutils file \
 && rm -rf /var/lib/apt/lists/*
