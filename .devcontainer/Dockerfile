# check=skip=InvalidDefaultArgInFrom
# Devcontainer with every tool the scripts need, on a Docker Hardened Image (DHI).
# BASE_IMAGE comes from .env through compose.yaml: REGISTRY_DHI_IO/DEVCONTAINER_BASE.
ARG BASE_IMAGE
FROM ${BASE_IMAGE}

SHELL ["/bin/bash", "-euo", "pipefail", "-c"]
USER root

# python3-venv: yamllint; docker: the host's Docker through the mounted socket
# confold: keep the configuration files of the image (such as /etc/pam.d/sudo) when a package updates them
RUN apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends -o Dpkg::Options::=--force-confold ca-certificates curl docker-cli git openssl python3-venv sudo unzip xxd xz-utils zip \
 && ldconfig \
 && rm -rf /var/lib/apt/lists/* \
 && groupadd -f docker \
 && usermod -aG docker vscode

COPY scripts/ /tmp/tools/scripts/
RUN /tmp/tools/scripts/tools.sh install --pinned --dir /usr/local/bin \
 && install -d /usr/local/lib/docker/cli-plugins \
 && ldconfig \
 && ln -s /usr/local/bin/docker-buildx /usr/local/lib/docker/cli-plugins/docker-buildx \
 && rm -rf /tmp/tools

# uid of vscode in the DHI image
USER 1000
