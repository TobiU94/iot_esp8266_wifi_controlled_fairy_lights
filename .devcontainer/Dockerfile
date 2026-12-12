FROM mcr.microsoft.com/devcontainers/base:ubuntu-22.04

# Avoid interactive prompts during package installation (build-time only)
ARG DEBIAN_FRONTEND=noninteractive

# uv manages Python dependencies (PlatformIO, gcovr) and Python CLI tools (Spec Kit)
COPY --from=ghcr.io/astral-sh/uv:0.13.10 /uv /uvx /usr/local/bin/

# Serial/USB access for flashing and the serial monitor: the vscode user needs
# dialout/plugdev to open /dev/ttyUSB*. The udev rules only take effect where
# udev runs; inside the container device permissions come from the host.
RUN mkdir -p /etc/udev/rules.d \
    && curl -fsSL https://raw.githubusercontent.com/platformio/platformio-core/v6.2.0/platformio/assets/system/99-platformio-udev.rules \
        -o /etc/udev/rules.d/99-platformio-udev.rules \
    && groupadd -f plugdev \
    && usermod -a -G dialout,plugdev vscode

# Workflow linting: actionlint (pinned and checksum-verified in the install
# script, which CI uses too) and shellcheck, which actionlint uses to check
# the run: scripts. The .githooks/pre-push hook runs it before every push.
RUN apt-get update \
    && apt-get install -y --no-install-recommends shellcheck \
    && rm -rf /var/lib/apt/lists/*
COPY scripts/install-actionlint.sh /tmp/install-actionlint.sh
RUN sh /tmp/install-actionlint.sh /usr/local/bin && rm /tmp/install-actionlint.sh

# The workspace .venv may belong to the Windows host, so the container keeps
# its own project environment outside the bind mount.
ENV UV_PROJECT_ENVIRONMENT=/opt/venv \
    UV_LINK_MODE=copy \
    PATH="/opt/venv/bin:/home/vscode/.local/bin:${PATH}"

RUN mkdir -p /opt/venv && chown vscode:vscode /opt/venv

# Install as vscode so PlatformIO packages land in the user's ~/.platformio
USER vscode

# Install the locked Python dependencies (PlatformIO, gcovr). uv downloads the
# Python version named in .python-version into the vscode user's home.
COPY --chown=vscode:vscode pyproject.toml uv.lock .python-version /tmp/uv-project/
RUN cd /tmp/uv-project && uv sync --frozen && rm -rf /tmp/uv-project

# Pre-download ESP8266 platform (to speed up first build)
RUN pio pkg install --global --platform espressif8266

# Spec Kit CLI (specify)
RUN uv tool install specify-cli --from git+https://github.com/github/spec-kit.git@v1.4.5

USER root

WORKDIR /workspace
