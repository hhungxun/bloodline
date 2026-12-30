#!/bin/sh
# bloodline one-line installer
# Usage: curl -fsSL https://hhungxun.github.io/bloodline/install.sh | sh
set -eu

REPO_URL="${BLOODLINE_REPO:-https://github.com/hhungxun/bloodline.git}"
PREFIX="${PREFIX:-$HOME/.local}"
SYSTEM_INSTALL=0
DRY_RUN=0

for arg in "$@"; do
  case "$arg" in
    --system) SYSTEM_INSTALL=1; PREFIX="/usr/local" ;;
    --dry-run) DRY_RUN=1 ;;
    --prefix=*) PREFIX="${arg#--prefix=}" ;;
    -h|--help)
      printf "bloodline installer\n"
      printf "  --prefix=<dir>  Install prefix (default: ~/.local)\n"
      printf "  --system        Install system-wide to /usr/local (uses sudo)\n"
      printf "  --dry-run       Show steps without making changes\n"
      exit 0
      ;;
  esac
done

RED='\033[38;2;255;71;105m'
PULSE='\033[38;2;255;130;146m'
MUTED='\033[38;2;153;146;159m'
RESET='\033[0m'

info() { printf "${RED}▸${RESET} %s\n" "$1"; }
warn() { printf "${PULSE}!${RESET} %s\n" "$1" >&2; }

printf "\n${RED}bloodline${RESET} ${MUTED}— Hybrid Wayland Window Manager${RESET}\n"
printf "${MUTED}Installing to %s${RESET}\n\n" "$PREFIX"

# 1. Check Linux & system build dependencies
if [ "$(uname -s)" != "Linux" ]; then
  warn "bloodline is a Linux Wayland compositor (detected: $(uname -s))."
  exit 1
fi

MISSING_DEPS=""
command -v clang >/dev/null 2>&1 || MISSING_DEPS="$MISSING_DEPS clang"
command -v make >/dev/null 2>&1 || MISSING_DEPS="$MISSING_DEPS make"
command -v git >/dev/null 2>&1 || MISSING_DEPS="$MISSING_DEPS git"
if ! pkg-config --exists wlroots-0.20 2>/dev/null && [ ! -d /usr/include/wlroots-0.20 ]; then
  MISSING_DEPS="$MISSING_DEPS wlroots-0.20"
fi

if [ -n "$MISSING_DEPS" ]; then
  warn "Missing build dependencies:$MISSING_DEPS"
  if [ -f /etc/os-release ]; then
    . /etc/os-release
    case "${ID:-}" in
      fedora|rhel|centos)
        info "Install on Fedora: sudo dnf install clang lld make git wlroots-devel wayland-protocols-devel libxkbcommon-devel pixman-devel" ;;
      arch|cachyos|endeavouros|manjaro)
        info "Install on Arch:   sudo pacman -S clang lld make git wlroots0.20 wayland-protocols libxkbcommon pixman" ;;
      ubuntu|debian|pop)
        info "Install on Debian/Ubuntu: sudo apt install clang lld make git libwlroots-dev wayland-protocols libxkbcommon-dev libpixman-1-dev" ;;
      *)
        info "Install clang, lld, make, git, wlroots-0.20, wayland-protocols, libxkbcommon, and pixman via your package manager." ;;
    esac
  fi
  [ "$DRY_RUN" = "1" ] || exit 1
fi

# 2. Ensure Blood toolchain is available
export PATH="$HOME/.blood/bin:$PATH"
if ! command -v blood >/dev/null 2>&1; then
  info "Installing the Blood toolchain (https://blood-lang.org/install.sh)..."
  if [ "$DRY_RUN" = "0" ]; then
    curl -fsSL https://blood-lang.org/install.sh | sh
    export PATH="$HOME/.blood/bin:$PATH"
  fi
else
  info "Found Blood toolchain: $(command -v blood)"
fi

# 3. Locate or clone repository
WORK_DIR=""
CLEANUP_DIR=""
if [ -f "./package.blood" ] && grep -q 'name: "bloodline"' ./package.blood 2>/dev/null; then
  WORK_DIR="$(pwd)"
  info "Using local bloodline checkout: $WORK_DIR"
else
  WORK_DIR="${XDG_CACHE_HOME:-$HOME/.cache}/bloodline-src"
  if [ "$DRY_RUN" = "1" ]; then
    info "[dry-run] Would clone/update $REPO_URL -> $WORK_DIR"
  else
    if [ -d "$WORK_DIR/.git" ]; then
      info "Updating existing source checkout in $WORK_DIR..."
      git -C "$WORK_DIR" pull --ff-only
    else
      info "Cloning $REPO_URL -> $WORK_DIR..."
      mkdir -p "$(dirname "$WORK_DIR")"
      git clone --depth 1 "$REPO_URL" "$WORK_DIR"
    fi
  fi
fi

# 4. Build & install
if [ "$DRY_RUN" = "1" ]; then
  info "[dry-run] Would run: make build && make PREFIX=$PREFIX install"
else
  cd "$WORK_DIR"
  info "Building bloodline suite (compositor, blctl, launcher, files, bar, welcome)..."
  make build

  if [ "$SYSTEM_INSTALL" = "1" ]; then
    info "Installing system-wide to $PREFIX (sudo required)..."
    sudo make PREFIX="$PREFIX" BLOOD="$(command -v blood)" install
  else
    info "Installing user binaries & desktop files to $PREFIX..."
    make PREFIX="$PREFIX" BLOOD="$(command -v blood)" install
  fi

  # Seed default config if not present
  CFG_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/bloodline"
  if [ ! -f "$CFG_DIR/bloodline.conf" ]; then
    mkdir -p "$CFG_DIR"
    cp "$WORK_DIR/bloodline.conf" "$CFG_DIR/bloodline.conf"
    info "Created default config at $CFG_DIR/bloodline.conf"
  fi
fi

printf "\n${PULSE}✓ bloodline installed successfully!${RESET}\n\n"
case ":$PATH:" in
  *":$PREFIX/bin:"*) ;;
  *) printf "${MUTED}Add to your shell PATH:${RESET}\n  export PATH=\"%s/bin:\$PATH\"\n\n" "$PREFIX" ;;
esac
printf "${MUTED}Next steps:${RESET}\n"
printf "  1. Run ${RED}bloodline${RESET} to launch nested right now (First-Run Tutorial pops up automatically)\n"
printf "  2. Or run ${RED}bloodline-welcome --quick${RESET} for the keybind cheat sheet\n"
printf "  3. For login manager (GDM/SDDM/greetd) entry: ${RED}sudo make install${RESET}\n\n"
