FROM debian:bookworm-slim@sha256:e67eeead736ff7bbe258ef088bff683635c561b1fcfefad0806c1df4ab49ce0e

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential ca-certificates cpio device-tree-compiler file gawk \
        gettext libncurses-dev python3 python3-distutils rsync squashfs-tools u-boot-tools \
        unzip wget xz-utils zlib1g-dev zstd \
    && apt-get clean

COPY build-image.sh packages.txt /opt/pyd1/
COPY files/ /opt/pyd1/files/
ENTRYPOINT ["/bin/bash", "/opt/pyd1/build-image.sh"]
