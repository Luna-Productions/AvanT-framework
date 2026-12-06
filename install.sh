#!/bin/sh
# Install, verify or uninstall AvanT without cloning the repository.
#
#   curl -fsSL https://raw.githubusercontent.com/Luna-Productions/AvanT-framework/main/install.sh | sh
#   curl -fsSL .../install.sh | sh -s -- --version 0.3.0
#   ./install.sh --from-source --prefix "$HOME/.local"
#   ./install.sh --verify --prefix "$HOME/.local"
#   ./install.sh --uninstall --prefix "$HOME/.local"
#
# The installer prefers a published release archive and falls back to the
# source tarball, building it with CMake. No git checkout is required.

set -eu

REPO="${AVANT_REPO:-Luna-Productions/AvanT-framework}"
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
UNINSTALL=0
VERIFY=0
ALLOW_UNVERIFIED="${AVANT_ALLOW_UNVERIFIED:-0}"

usage() {
  cat <<EOF
AvanT installer

Usage:
  install.sh [options]

Options:
  --prefix DIR       Install prefix (default: \$HOME/.local).
  --version VERSION  Release version, or "main" for the latest source.
  --from-source      Build from the source tarball instead of a release.
  --release-only     Fail if a prebuilt release archive is unavailable.
  --allow-unverified Explicitly allow a release without a usable checksum.
                     This is insecure and must be opted into.
  --verify           Check the installed files against the install manifest.
  --uninstall        Remove only files recorded by the install manifest.
  --dry-run          Print the selected URLs, paths or removals only.
  --no-color         Accepted for compatibility; output is monochrome.
  -h, --help         Show this help.

Environment:
  AVANT_PREFIX, AVANT_VERSION, AVANT_REPO
  AVANT_RELEASE_BASE_URL, AVANT_SOURCE_BASE_URL
  AVANT_TARBALL_URL, AVANT_SOURCE_URL
  AVANT_OS, AVANT_ARCH (override detection for testing or cross-target dry runs)
  NO_COLOR (accepted; output is monochrome), AVANT_JOBS

Examples:
  curl -fsSL https://raw.githubusercontent.com/$REPO/main/install.sh | sh
  curl -fsSL .../install.sh | sh -s -- --version 0.3.0 --prefix "\$HOME/.local"
  ./install.sh --from-source --prefix "\$HOME/.local"
  ./install.sh --verify --prefix "\$HOME/.local"
  ./install.sh --uninstall --prefix "\$HOME/.local"
EOF
}

info() {
  printf '%s %s\n' "==>" "$*"
}

ok() {
  printf '%s %s\n' "ok:" "$*"
}

warn() {
  printf '%s %s\n' "warning:" "$*" >&2
}

die() {
  printf '%s %s\n' "error:" "$*" >&2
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
    --verify)
      VERIFY=1
      shift
      ;;
    --uninstall)
      UNINSTALL=1
      shift
      ;;
    --dry-run)
      DRY_RUN=1
      shift
      ;;
    --no-color)
      # The installer is monochrome; keep the flag for script compatibility.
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

[ -n "$PREFIX" ] || die "install prefix must not be empty"
[ "$UNINSTALL" = 1 ] && [ "$VERIFY" = 1 ] && die "--uninstall and --verify cannot be combined"
VERSION="${VERSION#v}"

OS="${AVANT_OS:-}"
if [ -z "$OS" ]; then
  case "$(uname -s)" in
    Linux) OS="linux" ;;
    Darwin) OS="macos" ;;
    *) die "unsupported operating system: $(uname -s)" ;;
  esac
fi
case "$OS" in
  linux|macos) ;;
  *) die "unsupported operating system: $OS (supported: linux, macos)" ;;
esac

ARCH="${AVANT_ARCH:-}"
if [ -z "$ARCH" ]; then
  case "$(uname -m)" in
    x86_64|amd64) ARCH="x86_64" ;;
    arm64|aarch64) ARCH="arm64" ;;
    *) die "unsupported architecture: $(uname -m)" ;;
  esac
fi
case "$ARCH" in
  x86_64|arm64) ;;
  *) die "unsupported architecture: $ARCH (supported: x86_64, arm64)" ;;
esac

manifest_path() {
  printf '%s/share/avant/install-manifest\n' "$PREFIX"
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

write_manifest() {
  root="$1"
  source="$2"
  manifest_dir="$PREFIX/share/avant"
  manifest="$manifest_dir/install-manifest"
  manifest_version="$VERSION"
  if [ -x "$root/bin/avant" ]; then
    detected="$("$root/bin/avant" version 2>/dev/null | awk 'NR==1 {print $2}' || true)"
    case "$detected" in
      [0-9]*) manifest_version="$detected" ;;
    esac
  fi
  mkdir -p "$manifest_dir"
  tmp="$manifest.tmp.$$"
  {
    printf 'schema=avant.install-manifest/v1\n'
    printf 'version=%s\n' "$manifest_version"
    printf 'source=%s\n' "$source"
    printf 'prefix=%s\n' "$PREFIX"
    printf 'installed_at=%s\n' "$(date -u '+%Y-%m-%dT%H:%M:%SZ')"
    printf 'files:\n'
    (cd "$root" && find . -type f -print | LC_ALL=C sort | while IFS= read -r relative; do
      relative="${relative#./}"
      case "$relative" in
        share/avant/install-manifest) continue ;;
        ''|/*|*..*) die "unsafe path in installation tree: $relative" ;;
      esac
      hash="$(sha256_of "$root/$relative" 2>/dev/null || true)"
      [ -n "$hash" ] || hash="-"
      printf '%s %s\n' "$hash" "$relative"
    done)
  } > "$tmp"
  mv "$tmp" "$manifest"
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

remove_old_manifest_files() {
  new_root="$1"
  old_manifest="$(manifest_path)"
  [ -f "$old_manifest" ] || return 0
  in_files=0
  while IFS= read -r line; do
    case "$line" in
      files:) in_files=1; continue ;;
    esac
    [ "$in_files" = 1 ] || continue
    [ -n "$line" ] || continue
    relative="${line#* }"
    case "$relative" in
      ''|/*|*..*) die "unsafe path in existing install manifest: $relative" ;;
    esac
    [ -f "$new_root/$relative" ] && continue
    target="$PREFIX/$relative"
    if [ -f "$target" ] || [ -L "$target" ]; then
      rm -f "$target"
    fi
  done < "$old_manifest"
}

install_tree() {
  root="$1"
  source="$2"
  [ -x "$root/bin/avant" ] || die "archive does not contain bin/avant"
  if [ "$DRY_RUN" = 1 ]; then
    info "would install $root -> $PREFIX"
    return 0
  fi
  mkdir -p "$PREFIX"
  remove_old_manifest_files "$root"
  cp -R "$root/." "$PREFIX/"
  write_manifest "$root" "$source"
  ok "installed to $PREFIX"
}

verify_install() {
  manifest="$(manifest_path)"
  [ -f "$manifest" ] || die "no AvanT install manifest at $manifest; refusing to verify an unowned prefix"
  [ -x "$PREFIX/bin/avant" ] || die "missing executable: $PREFIX/bin/avant"
  if [ "$DRY_RUN" = 1 ]; then
    info "would verify $PREFIX against $manifest"
    return 0
  fi
  expected_version="$(awk -F= '$1 == "version" {print $2; exit}' "$manifest")"
  actual_version="$("$PREFIX/bin/avant" version 2>/dev/null | awk 'NR==1 {print $2}' || true)"
  [ -n "$actual_version" ] || die "could not execute $PREFIX/bin/avant version"
  if [ -n "$expected_version" ] && [ "$expected_version" != "$actual_version" ]; then
    die "installed version $actual_version does not match manifest version $expected_version"
  fi
  in_files=0
  checked=0
  while IFS= read -r line; do
    case "$line" in
      files:) in_files=1; continue ;;
    esac
    [ "$in_files" = 1 ] || continue
    [ -n "$line" ] || continue
    hash="${line%% *}"
    relative="${line#* }"
    case "$relative" in
      ''|/*|*..*) die "unsafe path in install manifest: $relative" ;;
    esac
    target="$PREFIX/$relative"
    [ -f "$target" ] || die "missing installed file: $relative"
    if [ "$hash" != "-" ]; then
      actual="$(sha256_of "$target" || true)"
      [ -n "$actual" ] || die "no sha256 tool found; cannot verify $relative"
      [ "$actual" = "$hash" ] || die "checksum mismatch for installed file: $relative"
    fi
    checked=$((checked + 1))
  done < "$manifest"
  ok "verified $checked files for AvanT $actual_version"
}

uninstall_install() {
  case "$PREFIX" in
    /|"") die "refusing to uninstall from an empty or root prefix" ;;
    /*) ;;
    *) die "--prefix must be absolute for --uninstall" ;;
  esac
  manifest="$(manifest_path)"
  [ -f "$manifest" ] || die "no AvanT install manifest at $manifest; refusing to remove files the installer does not own"
  in_files=0
  removed=0
  while IFS= read -r line; do
    case "$line" in
      files:) in_files=1; continue ;;
    esac
    [ "$in_files" = 1 ] || continue
    [ -n "$line" ] || continue
    relative="${line#* }"
    case "$relative" in
      ''|/*|*..*) die "unsafe path in install manifest: $relative" ;;
    esac
    target="$PREFIX/$relative"
    if [ "$DRY_RUN" = 1 ]; then
      info "would remove $target"
      continue
    fi
    if [ -f "$target" ] || [ -L "$target" ]; then
      rm -f "$target"
      removed=$((removed + 1))
    fi
  done < "$manifest"
  if [ "$DRY_RUN" = 0 ]; then
    rm -f "$manifest"
    for directory in "$PREFIX/share/avant" "$PREFIX/bin" "$PREFIX/include/avant" \
      "$PREFIX/lib/cmake/AvanT" "$PREFIX/lib"; do
      [ -d "$directory" ] && rmdir "$directory" 2>/dev/null || true
    done
    ok "removed $removed installed files from $PREFIX"
  fi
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

download() {
  url="$1"
  destination="$2"
  if [ "$DRY_RUN" = 1 ]; then
    info "would download $url"
    return 0
  fi
  curl -fsSL --retry 3 --connect-timeout 10 --max-time 300 -o "$destination" "$url"
}

build_from_source() {
  archive="$1"
  source="$2"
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
  cmake -S "$source_root" -B "$WORK/build" \
    -DCMAKE_BUILD_TYPE=Release \
    -DAVANT_BUILD_TESTS=OFF \
    -DCMAKE_INSTALL_PREFIX="$WORK/stage"
  jobs="${AVANT_JOBS:-}"
  if [ -n "$jobs" ]; then
    cmake --build "$WORK/build" --parallel "$jobs"
  else
    cmake --build "$WORK/build" --parallel
  fi
  cmake --install "$WORK/build"
  install_tree "$WORK/stage" "source:$source"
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
  install_tree "$root" "$archive_url"
}

try_source() {
  archive="$WORK/avant-source.tar.gz"
  url="$(source_url)"
  info "source: $url"
  if ! download "$url" "$archive"; then
    if [ "$VERSION" != "latest" ] && [ "$VERSION" != "main" ] && [ -z "${AVANT_SOURCE_URL:-}" ]; then
      fallback="$SOURCE_BASE/refs/tags/v$VERSION"
      warn "tag v$VERSION not found; trying $fallback"
      download "$fallback" "$archive" || die "could not download AvanT source"
    else
      die "could not download AvanT source"
    fi
  fi
  if [ "$DRY_RUN" = 1 ]; then
    build_from_source "$archive" "$url"
    return 0
  fi
  build_from_source "$archive" "$url"
}

if [ "$UNINSTALL" = 1 ]; then
  uninstall_install
  exit 0
fi

if [ "$VERIFY" = 1 ]; then
  verify_install
  exit 0
fi

command -v curl >/dev/null 2>&1 || die "curl is required"
command -v tar >/dev/null 2>&1 || die "tar is required"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/avant-install.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT INT TERM

printf '%s\n' "AvanT installer"
printf '%s\n' "repo:   $REPO"
printf '%s\n' "target: $PREFIX"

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
    if [ -t 1 ]; then
      "$PREFIX/bin/avant" --logo || true
    fi
    "$PREFIX/bin/avant" version || true
    case ":$PATH:" in
      *":$PREFIX/bin:"*) ;;
      *) printf '%s\n' "Add $PREFIX/bin to PATH to run 'avant' directly." ;;
    esac
  fi
fi
