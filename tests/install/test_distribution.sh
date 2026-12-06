#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Neko AI
# Distribution integration tests. These run against a real AvanT build and
# exercise the installer lifecycle plus the npm platform-package launcher.

set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)"
AVANT_BIN="${AVANT_BIN:-$ROOT/build/dev/avant}"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/avant-distribution.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT INT TERM

fail() {
  printf '%s %s\n' "FAIL:" "$*" >&2
  exit 1
}

pass() {
  printf '%s %s\n' "PASS:" "$*"
}

assert_file() {
  [ -f "$1" ] || fail "expected file: $1"
}

assert_not_file() {
  [ ! -e "$1" ] || fail "unexpected path: $1"
}

assert_eq() {
  [ "$1" = "$2" ] || fail "expected '$2', got '$1'"
}

sha256_file() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  else
    shasum -a 256 "$1" | awk '{print $1}'
  fi
}

[ -x "$AVANT_BIN" ] || fail "AvanT build not found at $AVANT_BIN; configure and build first"
command -v node >/dev/null 2>&1 || fail "node is required"
command -v npm >/dev/null 2>&1 || fail "npm is required"

printf '%s\n' "==> installer: install a real native release archive"
real_stage="$TMP/real-stage"
real_release="$TMP/real-release"
mkdir -p "$real_release"
cmake --install "$ROOT/build/dev" --prefix "$real_stage" > "$TMP/real-install.log"
real_archive="$real_release/avant-linux-x86_64.tar.gz"
tar -czf "$real_archive" -C "$real_stage" .
sha256_file "$real_archive" > "$real_archive.sha256"
real_prefix="$TMP/real-prefix"
AVANT_TARBALL_URL="file://$real_archive" "$ROOT/install.sh" --release-only --prefix "$real_prefix" > "$TMP/real-bootstrap.log"
assert_eq "$("$real_prefix/bin/avant" version)" "AvanT 0.3.0"
"$real_prefix/bin/avant" doctor --json | grep -q "avant.capabilities/v1" || fail "installed native CLI did not produce discovery JSON"
"$ROOT/install.sh" --verify --prefix "$real_prefix" > "$TMP/real-verify.log"
grep -q "verified" "$TMP/real-verify.log" || fail "real installation verification failed"
printf '\n# tampered\n' >> "$real_prefix/bin/avant"
if "$ROOT/install.sh" --verify --prefix "$real_prefix" > "$TMP/tampered.log" 2>&1; then
  fail "verification accepted a modified installed file"
fi
grep -q "checksum mismatch" "$TMP/tampered.log" || fail "tampered installation was not reported"
"$ROOT/install.sh" --uninstall --prefix "$real_prefix" > "$TMP/real-uninstall.log"
assert_not_file "$real_prefix/bin/avant"
pass "installer with a real native archive"

printf '%s\n' "==> installer: create a local release archive"
release="$TMP/release"
stage="$TMP/stage"
mkdir -p "$release" "$stage/bin" "$stage/include/avant" "$stage/lib"
cat > "$stage/bin/avant" <<'EOF'
#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Neko AI
if [ "${1:-}" = "version" ]; then
  echo "AvanT 0.3.0"
  exit 0
fi
echo "fake avant $*"
EOF
chmod +x "$stage/bin/avant"
printf '%s\n' "// fake header" > "$stage/include/avant/fake.hpp"
printf '%s\n' "// removed in the next release" > "$stage/include/avant/old.hpp"
printf '%s\n' "fake library" > "$stage/lib/libavant_fake.a"
archive="$release/avant-linux-x86_64.tar.gz"
tar -czf "$archive" -C "$stage" .
sha256_file "$archive" > "$archive.sha256"

printf '%s\n' "==> installer: install, verify, preserve unrelated files, uninstall"
prefix="$TMP/prefix"
AVANT_TARBALL_URL="file://$archive" "$ROOT/install.sh" --release-only --prefix "$prefix" > "$TMP/install.log"
assert_file "$prefix/bin/avant"
assert_file "$prefix/include/avant/fake.hpp"
assert_file "$prefix/include/avant/old.hpp"
assert_file "$prefix/share/avant/install-manifest"
assert_eq "$(awk -F= '$1 == "version" {print $2; exit}' "$prefix/share/avant/install-manifest")" "0.3.0"
assert_eq "$("$prefix/bin/avant" version)" "AvanT 0.3.0"

printf '%s\n' "==> installer: update removes files that are no longer part of the package"
rm "$stage/include/avant/old.hpp"
tar -czf "$archive" -C "$stage" .
sha256_file "$archive" > "$archive.sha256"
AVANT_TARBALL_URL="file://$archive" "$ROOT/install.sh" --release-only --prefix "$prefix" > "$TMP/update.log"
assert_not_file "$prefix/include/avant/old.hpp"
assert_file "$prefix/include/avant/fake.hpp"

"$ROOT/install.sh" --verify --prefix "$prefix" > "$TMP/verify.log"
grep -q "verified" "$TMP/verify.log" || fail "verify did not report success"
printf '%s\n' "unrelated" > "$prefix/keep.txt"
"$ROOT/install.sh" --uninstall --prefix "$prefix" > "$TMP/uninstall.log"
assert_not_file "$prefix/bin/avant"
assert_not_file "$prefix/include/avant/fake.hpp"
assert_not_file "$prefix/share/avant/install-manifest"
assert_file "$prefix/keep.txt"
pass "installer install/verify/uninstall lifecycle"

printf '%s\n' "==> installer: dry run does not write the prefix"
AVANT_TARBALL_URL="file://$archive" "$ROOT/install.sh" --dry-run --release-only --prefix "$TMP/dry-prefix" > "$TMP/dry.log"
assert_not_file "$TMP/dry-prefix/bin/avant"
grep -q "would verify" "$TMP/dry.log" || fail "dry run did not report checksum verification"

printf '%s\n' "==> installer: version selection is explicit"
version_output="$(AVANT_OS=linux AVANT_ARCH=x86_64 AVANT_VERSION=0.3.0 "$ROOT/install.sh" --dry-run --release-only --prefix "$TMP/version-prefix")"
printf '%s\n' "$version_output" | grep -q "avant-0.3.0-linux-x86_64.tar.gz" || fail "pinned release URL was not selected"
source_output="$(AVANT_VERSION=main "$ROOT/install.sh" --dry-run --from-source --prefix "$TMP/source-prefix")"
printf '%s\n' "$source_output" | grep -q "refs/heads/main" || fail "source main URL was not selected"
tag_output="$(AVANT_VERSION=0.3.0 "$ROOT/install.sh" --dry-run --from-source --prefix "$TMP/tag-prefix")"
printf '%s\n' "$tag_output" | grep -q "refs/tags/v0.3.0" || fail "source tag URL was not selected"
pass "installer version selection"

printf '%s\n' "==> installer: checksum failures fail closed"
bad="$TMP/bad"
mkdir -p "$bad"
cp "$archive" "$bad/avant-linux-x86_64.tar.gz"
printf '%s  %s\n' "0000000000000000000000000000000000000000000000000000000000000000" "avant-linux-x86_64.tar.gz" > "$bad/avant-linux-x86_64.tar.gz.sha256"
if AVANT_TARBALL_URL="file://$bad/avant-linux-x86_64.tar.gz" "$ROOT/install.sh" --release-only --prefix "$TMP/bad-prefix" > "$TMP/bad.log" 2>&1; then
  fail "installer accepted a bad checksum"
fi
assert_not_file "$TMP/bad-prefix/bin/avant"
grep -q "checksum mismatch" "$TMP/bad.log" || fail "checksum mismatch was not reported"

missing="$TMP/missing"
mkdir -p "$missing"
cp "$archive" "$missing/avant-linux-x86_64.tar.gz"
if AVANT_TARBALL_URL="file://$missing/avant-linux-x86_64.tar.gz" "$ROOT/install.sh" --release-only --prefix "$TMP/missing-prefix" > "$TMP/missing.log" 2>&1; then
  fail "installer accepted a release without a checksum"
fi
assert_not_file "$TMP/missing-prefix/bin/avant"
grep -q "no checksum" "$TMP/missing.log" || fail "missing checksum was not reported"
pass "installer checksum policy fails closed"

printf '%s\n' "==> installer: explicit unverified override and platform rejection"
AVANT_TARBALL_URL="file://$missing/avant-linux-x86_64.tar.gz" "$ROOT/install.sh" \
  --release-only --allow-unverified --prefix "$TMP/unverified-prefix" > "$TMP/unverified.log"
assert_file "$TMP/unverified-prefix/bin/avant"
if AVANT_OS=plan9 "$ROOT/install.sh" --dry-run --prefix "$TMP/plan9" > "$TMP/plan9.log" 2>&1; then
  fail "installer accepted an unsupported operating system"
fi
grep -q "unsupported operating system" "$TMP/plan9.log" || fail "unsupported OS was not reported"
pass "installer override and platform rejection"

printf '%s\n' "==> npm: reject a package version that disagrees with the native build"
if node "$ROOT/scripts/package-npm.mjs" --version 9.9.9 --platform linux-x64 \
  --binary "$AVANT_BIN" --out "$TMP/npm-bad" > "$TMP/npm-bad.log" 2>&1; then
  fail "packaging accepted a mismatched version"
fi
grep -q "declares" "$TMP/npm-bad.log" || fail "version mismatch was not reported"

printf '%s\n' "==> npm: build platform package and main launcher"
packages="$TMP/npm"
node "$ROOT/scripts/package-npm.mjs" \
  --platform linux-x64 --binary "$AVANT_BIN" --out "$packages" > "$TMP/package.log"
assert_file "$packages/avant-framework/package.json"
assert_file "$packages/avant-framework-linux-x64/bin/avant"
node -e '
  const fs = require("node:fs");
  const main = JSON.parse(fs.readFileSync(process.argv[1], "utf8"));
  const platform = JSON.parse(fs.readFileSync(process.argv[2], "utf8"));
  if (main.name !== "avant-framework") process.exit(1);
  if (!main.optionalDependencies["avant-framework-linux-x64"]) process.exit(1);
  if (platform.os[0] !== "linux" || platform.cpu[0] !== "x64") process.exit(1);
' "$packages/avant-framework/package.json" "$packages/avant-framework-linux-x64/package.json" ||
  fail "generated npm package metadata is invalid"

tarballs="$TMP/tarballs"
mkdir -p "$tarballs"
(cd "$packages/avant-framework" && npm pack --pack-destination "$tarballs" >/dev/null)
(cd "$packages/avant-framework-linux-x64" && npm pack --pack-destination "$tarballs" >/dev/null)
main_tgz="$(find "$tarballs" -name 'avant-framework-0.3.0.tgz' -print -quit)"
platform_tgz="$(find "$tarballs" -name 'avant-framework-linux-x64-0.3.0.tgz' -print -quit)"
[ -n "$main_tgz" ] || fail "main npm tarball was not created"
[ -n "$platform_tgz" ] || fail "platform npm tarball was not created"

printf '%s\n' "==> npm: install tarballs in a clean project and execute the native CLI"
project="$TMP/npm-project"
mkdir -p "$project"
(cd "$project" && npm init -y >/dev/null 2>&1 && npm install --no-audit --no-fund "$platform_tgz" "$main_tgz" >/dev/null)
assert_eq "$("$project/node_modules/.bin/avant" version)" "AvanT 0.3.0"
assert_eq "$(cd "$project" && npx --no-install avant-framework version)" "AvanT 0.3.0"
"$project/node_modules/.bin/avant" version --json | grep -q "avant.version/v1" || fail "npm launcher did not preserve JSON output"
if "$project/node_modules/.bin/avant" evolve --workload attention --operation attention --matrix-size 32 --json > "$TMP/evolve.log" 2>&1; then
  fail "npm launcher did not preserve the native exit code"
else
  code=$?
  assert_eq "$code" "2"
fi
grep -q "no executable kernel" "$TMP/evolve.log" || fail "native error text was not preserved"
pass "npm install and native execution"

printf '%s\n' "==> npm: global install and removal"
global_prefix="$TMP/npm-global"
npm install -g --prefix "$global_prefix" --no-audit --no-fund "$platform_tgz" "$main_tgz" >/dev/null
assert_eq "$("$global_prefix/bin/avant" version)" "AvanT 0.3.0"
npm uninstall -g --prefix "$global_prefix" avant-framework >/dev/null
assert_not_file "$global_prefix/bin/avant"
pass "npm global install and removal"

printf '%s\n' "==> release manifest: generated from actual artifacts"
manifest_dir="$TMP/manifest"
mkdir -p "$manifest_dir"
cp "$archive" "$manifest_dir/"
cp "$main_tgz" "$manifest_dir/"
node "$ROOT/scripts/release-manifest.mjs" \
  --version 0.3.0 --tag v0.3.0 --commit test-commit \
  --dir "$manifest_dir" --out "$manifest_dir/release-manifest.json" > "$TMP/manifest.log"
node -e '
  const fs = require("node:fs");
  const manifest = JSON.parse(fs.readFileSync(process.argv[1], "utf8"));
  if (manifest.schema !== "avant.release/v1") process.exit(1);
  if (manifest.version !== "0.3.0" || manifest.tag !== "v0.3.0") process.exit(1);
  if (manifest.artifacts.length !== 2) process.exit(1);
  if (!manifest.artifacts.some((artifact) => artifact.kind === "npm")) process.exit(1);
' "$manifest_dir/release-manifest.json" || fail "release manifest is invalid"
pass "release manifest"

printf '%s\n' "==> npm: launcher diagnostics"
if AVANT_PLATFORM=android-arm64 node "$packages/avant-framework/bin/avant.js" version > "$TMP/unsupported.log" 2>&1; then
  fail "launcher accepted an unsupported npm platform"
fi
grep -q "no native npm package" "$TMP/unsupported.log" || fail "unsupported npm platform was not reported"
assert_eq "$(AVANT_BINARY="$AVANT_BIN" node "$packages/avant-framework/bin/avant.js" version)" "AvanT 0.3.0"
pass "npm launcher diagnostics"

printf '%s\n' "All distribution tests passed."
