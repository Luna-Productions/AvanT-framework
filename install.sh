#!/bin/sh
# Install AvanT without cloning the repository.
#
#   curl -fsSL https://raw.githubusercontent.com/g3stavo73/AvanT-framework/main/install.sh | sh
#   curl -fsSL .../install.sh | sh -s -- --version 0.3.0
#   ./install.sh --from-source --prefix "$HOME/.local"
#
# The installer prefers a published release archive and falls back to the
# source tarball, building it with CMake. No git checkout is required.

set -eu

REPO="${AVANT_REPO:-g3stavo73/AvanT-framework}"
if [ -n "${AVANT_PREFIX:-}" ]; then
  PREFIX="$AVANT_PREFIX"
elif [ -n "${HOME:-}" ]; then
  PREFIX="$HOME/.local"
else
  PREFIX="/usr/local"
fi
VERSION="${AVANT_VERSION:-latest}"
RELEASE_BASE="${AVANT_RELEASE_BASE_URL:-https://github.com/$REPO/releases}"
SOURCE_BASE="${AVANT_SOURCE_BASE_URL:-https://codeload.github.com/$REPO/tar.gz}"
FROM_SOURCE=0
RELEASE_ONLY=0
DRY_RUN=0
ALLOW_UNVERIFIED="${AVANT_ALLOW_UNVERIFIED:-0}"

if [ -t 1 ] && [ "${NO_COLOR:-}" = "" ]; then
  BOLD="$(printf '\033[1m')"
  DIM="$(printf '\033[2m')"
  BLUE="$(printf '\033[1;36m')"
  GREEN="$(printf '\033[32m')"
  YELLOW="$(printf '\033[33m')"
  RED="$(printf '\033[1;31m')"
  RESET="$(printf '\033[0m')"
else
  BOLD=""
  DIM=""
  BLUE=""
  GREEN=""
  YELLOW=""
  RED=""
  RESET=""
fi

usage() {
  cat <<EOF
${BOLD}AvanT installer${RESET}

Usage:
  install.sh [options]

Options:
  --prefix DIR       Install prefix (default: \$HOME/.local).
  --version VERSION  Release version, or "main" for the latest source.
  --from-source      Build from the source tarball instead of a release.
  --release-only     Fail if a prebuilt release archive is unavailable.
  --allow-unverified Explicitly allow a release without a usable checksum.
                     This is insecure and must be opted into.
  --dry-run          Print the selected URLs and install path only.
  --no-color         Disable ANSI color.
  -h, --help         Show this help.

Environment:
  AVANT_PREFIX, AVANT_VERSION, AVANT_REPO
  AVANT_RELEASE_BASE_URL, AVANT_SOURCE_BASE_URL
  AVANT_TARBALL_URL, AVANT_SOURCE_URL
  NO_COLOR, AVANT_JOBS

Examples:
  curl -fsSL https://raw.githubusercontent.com/$REPO/main/install.sh | sh
  curl -fsSL .../install.sh | sh -s -- --version 0.3.0 --prefix "\$HOME/.local"
  ./install.sh --from-source --prefix "\$HOME/.local"
EOF
}

info() {
  printf '%s %s\n' "${BLUE}==>${RESET}" "$*"
}

ok() {
  printf '%s %s\n' "${GREEN}ok:${RESET}" "$*"
}

warn() {
  printf '%s %s\n' "${YELLOW}warning:${RESET}" "$*" >&2
}

die() {
  printf '%s %s\n' "${RED}error:${RESET}" "$*" >&2
  exit 1
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --prefix)
      [ "$#" -ge 2 ] || die "--prefix requires a directory"
      PREFIX="$2"
      shift 2
      ;;
    --prefix=*)
      PREFIX="${1#*=}"
      shift
      ;;
    --version)
      [ "$#" -ge 2 ] || die "--version requires a version"
      VERSION="$2"
      shift 2
      ;;
    --version=*)
      VERSION="${1#*=}"
      shift
      ;;
    --from-source)
      FROM_SOURCE=1
      shift
      ;;
    --release-only)
      RELEASE_ONLY=1
      shift
      ;;
    --allow-unverified)
      ALLOW_UNVERIFIED=1
      shift
      ;;
    --dry-run)
      DRY_RUN=1
      shift
      ;;
    --no-color)
      BOLD=""
      DIM=""
      BLUE=""
      GREEN=""
      YELLOW=""
      RED=""
      RESET=""
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      die "unknown option: $1 (try --help)"
      ;;
  esac
done

VERSION="${VERSION#v}"

case "$(uname -s)" in
  Linux) OS="linux" ;;
  Darwin) OS="macos" ;;
  *) die "unsupported operating system: $(uname -s)" ;;
esac

case "$(uname -m)" in
  x86_64|amd64) ARCH="x86_64" ;;
  arm64|aarch64) ARCH="arm64" ;;
  *) die "unsupported architecture: $(uname -m)" ;;
esac

command -v curl >/dev/null 2>&1 || die "curl is required"
command -v tar >/dev/null 2>&1 || die "tar is required"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/avant-install.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT INT TERM

download() {
  url="$1"
  destination="$2"
  if [ "$DRY_RUN" = 1 ]; then
    info "would download $url"
    return 0
  fi
  curl -fL --retry 3 --connect-timeout 10 --max-time 300 -o "$destination" "$url"
}

sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  elif command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | awk '{print $1}'
  else
    return 1
  fi
}

verify_checksum() {
  archive="$1"
  checksum_url="$2"
  checksum_file="$WORK/asset.sha256"
  if [ "$DRY_RUN" = 1 ]; then
    info "would verify $checksum_url"
    return 0
  fi
  if ! download "$checksum_url" "$checksum_file" >/dev/null 2>&1; then
    if [ "$ALLOW_UNVERIFIED" = 1 ]; then
      warn "no checksum published for $(basename "$archive"); continuing because --allow-unverified was set"
      return 0
    fi
    die "no checksum published for $(basename "$archive"); refusing an unverified release (use --allow-unverified only if you accept the risk)"
  fi
  expected="$(awk '{print $1; exit}' "$checksum_file")"
  if [ -z "$expected" ]; then
    if [ "$ALLOW_UNVERIFIED" = 1 ]; then
      warn "empty checksum file; continuing because --allow-unverified was set"
      return 0
    fi
    die "checksum file is empty; refusing an unverified release"
  fi
  actual="$(sha256_of "$archive" || true)"
  if [ -z "$actual" ]; then
    if [ "$ALLOW_UNVERIFIED" = 1 ]; then
      warn "no sha256 tool found; continuing because --allow-unverified was set"
      return 0
    fi
    die "no sha256 tool found; refusing an unverified release"
  fi
  if [ "$expected" != "$actual" ]; then
    die "checksum mismatch for $(basename "$archive")"
  fi
  ok "checksum verified"
}

install_tree() {
  root="$1"
  [ -x "$root/bin/avant" ] || die "archive does not contain bin/avant"
  if [ "$DRY_RUN" = 1 ]; then
    info "would install $root -> $PREFIX"
    return 0
  fi
  mkdir -p "$PREFIX"
  cp -R "$root/." "$PREFIX/"
  ok "installed to $PREFIX"
}

find_install_root() {
  directory="$1"
  for candidate in "$directory" "$directory"/*; do
    if [ -f "$candidate/bin/avant" ]; then
      printf '%s\n' "$candidate"
      return 0
    fi
  done
  return 1
}

find_source_root() {
  directory="$1"
  if [ -f "$directory/CMakeLists.txt" ]; then
    printf '%s\n' "$directory"
    return 0
  fi
  for candidate in "$directory"/*; do
    if [ -f "$candidate/CMakeLists.txt" ]; then
      printf '%s\n' "$candidate"
      return 0
    fi
  done
  return 1
}

source_url() {
  if [ -n "${AVANT_SOURCE_URL:-}" ]; then
    printf '%s\n' "$AVANT_SOURCE_URL"
    return 0
  fi
  if [ "$VERSION" = "latest" ] || [ "$VERSION" = "main" ]; then
    printf '%s/refs/heads/main\n' "$SOURCE_BASE"
  else
    printf '%s/refs/tags/v%s\n' "$SOURCE_BASE" "$VERSION"
  fi
}

build_from_source() {
  archive="$1"
  if [ "$DRY_RUN" = 1 ]; then
    info "would extract $archive and build from source into $PREFIX"
    return 0
  fi
  mkdir -p "$WORK/source"
  info "extracting source archive"
  tar -xzf "$archive" -C "$WORK/source"
  source_root="$(find_source_root "$WORK/source" || true)"
  [ -n "$source_root" ] || die "source archive does not contain CMakeLists.txt"
  command -v cmake >/dev/null 2>&1 || die "cmake is required to build from source"
  info "configuring Release build for $PREFIX"
  if [ "$DRY_RUN" = 1 ]; then
    info "would run cmake -S $source_root -B $WORK/build -DCMAKE_BUILD_TYPE=Release -DAVANT_BUILD_TESTS=OFF -DCMAKE_INSTALL_PREFIX=$PREFIX"
    info "would run cmake --build $WORK/build --parallel and cmake --install $WORK/build"
    return 0
  fi
  cmake -S "$source_root" -B "$WORK/build" \
    -DCMAKE_BUILD_TYPE=Release \
    -DAVANT_BUILD_TESTS=OFF \
    -DCMAKE_INSTALL_PREFIX="$PREFIX"
  jobs="${AVANT_JOBS:-}"
  if [ -n "$jobs" ]; then
    cmake --build "$WORK/build" --parallel "$jobs"
  else
    cmake --build "$WORK/build" --parallel
  fi
  cmake --install "$WORK/build"
  ok "built and installed AvanT"
}

try_release() {
  if [ -n "${AVANT_TARBALL_URL:-}" ]; then
    archive_url="$AVANT_TARBALL_URL"
  elif [ "$VERSION" = "latest" ] || [ "$VERSION" = "main" ]; then
    archive_url="$RELEASE_BASE/latest/download/avant-$OS-$ARCH.tar.gz"
  else
    archive_url="$RELEASE_BASE/download/v$VERSION/avant-$VERSION-$OS-$ARCH.tar.gz"
  fi
  archive="$WORK/avant-$OS-$ARCH.tar.gz"
  info "release: $archive_url"
  if ! download "$archive_url" "$archive"; then
    return 1
  fi
  if [ "$DRY_RUN" = 1 ]; then
    verify_checksum "$archive" "$archive_url.sha256"
    return 0
  fi
  verify_checksum "$archive" "$archive_url.sha256"
  mkdir -p "$WORK/release"
  info "extracting release archive"
  tar -xzf "$archive" -C "$WORK/release"
  root="$(find_install_root "$WORK/release" || true)"
  [ -n "$root" ] || die "release archive does not contain bin/avant"
  install_tree "$root"
}

try_source() {
  archive="$WORK/avant-source.tar.gz"
  url="$(source_url)"
  info "source: $url"
  if ! download "$url" "$archive"; then
    if [ "$VERSION" != "latest" ] && [ "$VERSION" != "main" ] && [ -z "${AVANT_SOURCE_URL:-}" ]; then
      fallback="$SOURCE_BASE/refs/tags/$VERSION"
      warn "tag v$VERSION not found; trying $fallback"
      download "$fallback" "$archive" || die "could not download AvanT source"
    else
      die "could not download AvanT source"
    fi
  fi
  if [ "$DRY_RUN" = 1 ]; then
    build_from_source "$archive"
    return 0
  fi
  build_from_source "$archive"
}

printf '%s\n' "${BOLD}AvanT installer${RESET}"
printf '%s\n' "${DIM}repo:   $REPO${RESET}"
printf '%s\n' "${DIM}target: $PREFIX${RESET}"

if [ "$FROM_SOURCE" = 1 ]; then
  try_source
else
  if try_release; then
    :
  elif [ "$RELEASE_ONLY" = 1 ]; then
    die "no release archive is available for $OS/$ARCH version $VERSION"
  else
    warn "prebuilt archive unavailable; falling back to a source build"
    try_source
  fi
fi

if [ "$DRY_RUN" = 0 ]; then
  if [ -x "$PREFIX/bin/avant" ]; then
    printf '%s\n' ""
    "$PREFIX/bin/avant" version || true
    case ":$PATH:" in
      *":$PREFIX/bin:"*) ;;
      *) printf '%s\n' "${DIM}Add $PREFIX/bin to PATH to run 'avant' directly.${RESET}" ;;
    esac
  fi
fi
