#!/usr/bin/env node
// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const ARTIFACT_PATTERN = /\.(?:tar\.gz|tgz|zip|whl)$/;

function fail(message) {
  process.stderr.write(`release-manifest: ${message}\n`);
  process.exit(1);
}

function parseArgs(argv) {
  const args = {};
  for (let index = 0; index < argv.length; index += 1) {
    const arg = argv[index];
    if (!arg.startsWith('--')) fail(`unexpected argument: ${arg}`);
    const body = arg.slice(2);
    const separator = body.indexOf('=');
    if (separator !== -1) {
      args[body.slice(0, separator)] = body.slice(separator + 1);
      continue;
    }
    const key = body;
    const value = argv[index + 1];
    if (value === undefined || value.startsWith('--')) fail(`missing value for --${key}`);
    args[key] = value;
    index += 1;
  }
  return args;
}

function headerVersion() {
  const text = fs.readFileSync(path.join(ROOT, 'include', 'avant', 'version.hpp'), 'utf8');
  const match = text.match(/kVersion\s*=\s*"([^"]+)"/);
  if (!match) fail('could not read kVersion from include/avant/version.hpp');
  return match[1];
}

function sha256(file) {
  const hash = crypto.createHash('sha256');
  hash.update(fs.readFileSync(file));
  return hash.digest('hex');
}

function platformOf(name) {
  const match = name.match(/(linux|macos|darwin|windows|win32)-(x86_64|arm64|x64)/i);
  if (!match) return null;
  return `${match[1].toLowerCase()}-${match[2].toLowerCase()}`;
}

function main() {
  const args = parseArgs(process.argv.slice(2));
  const version = args.version ?? headerVersion();
  const tag = args.tag ?? `v${version}`;
  if (tag !== `v${version}`) fail(`tag ${tag} does not match version ${version}`);
  const directory = path.resolve(args.dir ?? path.join(ROOT, 'dist'));
  if (!fs.existsSync(directory) || !fs.statSync(directory).isDirectory()) {
    fail(`artifact directory does not exist: ${directory}`);
  }
  const out = path.resolve(args.out ?? path.join(directory, 'release-manifest.json'));
  const commit = args.commit ?? process.env.GITHUB_SHA ?? '';

  const artifacts = fs
    .readdirSync(directory)
    .filter((name) => ARTIFACT_PATTERN.test(name))
    .sort()
    .map((name) => {
      const file = path.join(directory, name);
      const stat = fs.statSync(file);
      return {
        name,
        kind: name.endsWith('.tgz')
          ? 'npm'
          : name.endsWith('.whl')
            ? 'python-wheel'
            : 'archive',
        platform: name.endsWith('.whl') ? 'python' : platformOf(name),
        size_bytes: stat.size,
        sha256: sha256(file),
      };
    });

  if (artifacts.length === 0) fail(`no release artifacts found in ${directory}`);

  const manifest = {
    schema: 'avant.release/v1',
    version,
    tag,
    commit,
    generated_at: new Date().toISOString(),
    artifacts,
  };
  fs.mkdirSync(path.dirname(out), { recursive: true });
  fs.writeFileSync(out, `${JSON.stringify(manifest, null, 2)}\n`);
  process.stdout.write(`wrote ${out} with ${artifacts.length} artifact(s)\n`);
}

main();
