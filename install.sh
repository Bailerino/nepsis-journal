#!/usr/bin/env bash
# Run as your normal user on Arch Linux or Omarchy. Keep the invocation last
# so a download interrupted inside the function cannot start the installation.
install_nepsis() (
    set -euo pipefail
    if (( EUID == 0 )); then
        echo "Run this installer as your normal user, without sudo." >&2
        exit 1
    fi
    if ! command -v pacman >/dev/null || [[ ! -f /etc/arch-release ]]; then
        echo "This installer needs Arch Linux or Omarchy." >&2
        exit 1
    fi
    local packages=(git openssh base-devel cmake dbus qt6-base qt6-declarative qt6-svg)
    if ! pacman -T "${packages[@]}" >/dev/null; then
        echo "Installing missing build dependencies with pacman."
        # The terminal supplies pacman prompts while Bash reads the script from curl.
        # shellcheck disable=SC2024
        sudo pacman -S --needed "${packages[@]}" </dev/tty
    fi

    local work
    work=$(mktemp -d /tmp/nepsis-install.XXXXXXXX)
    trap 'rm -rf -- "$work"' EXIT
    echo "Fetching Nepsis from Bailerino/nepsis-journal..."
    git clone --quiet --depth 1 --single-branch --branch master --no-tags \
        https://github.com/Bailerino/nepsis-journal.git "$work/source"
    cd "$work/source"

    # Only the maintainer's public SSH signing key is trusted for builds.
    printf '%s\n' 'Bailerino namespaces="git" ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIEDgPtXiKPm5q6CoPxqLZtX4rHG0Gb8CXea3BoIBNrm9' > "$work/signers"
    local signature
    signature=$(git -c gpg.ssh.allowedSignersFile="$work/signers" show -s --format='%G? %GF' HEAD)
    if [[ $signature != "G SHA256:QMeNwLH9cunkqYKH1/WDlf9c8whv9fi7bt629UFUyn4" ]]; then
        echo "Could not verify the Nepsis signature. Stopping before the build." >&2
        exit 1
    fi

    echo "Building Nepsis $(git rev-parse --short HEAD)..."
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    local jobs
    jobs=$(nproc)
    if (( jobs > 4 )); then jobs=4; fi
    cmake --build build --parallel "$jobs"
    cmake --install build --prefix "$HOME/.local"
    echo "Installed. Open Nepsis from the launcher or run $HOME/.local/bin/nepsis"
)

install_nepsis
