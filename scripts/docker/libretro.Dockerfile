# The base image is pinned by digest so a rebuilt lane image cannot silently
# move to a different Ubuntu 24.04 snapshot. The in-container lane also asserts
# the recorded toolchain versions (scripts/check-libretro-lane.sh).
FROM ubuntu:24.04@sha256:168a88cc61bdd95c8f871e3903d4e0a525e340c2b28a70dadd6d1503ecc7c391

# Toolchain for the Linux x86_64 libretro lane. The image is provisioned once
# with network access; every lane run uses --network none.
RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        binutils \
        file \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/*
