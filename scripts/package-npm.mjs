#!/usr/bin/env node
// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const MAIN_SOURCE = path.join(ROOT, 'packaging', 'npm');
const VERSION_PATTERN = /^\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?$/;

const PLATFORMS = {
  'linux-x64': {
    packageName: 'avant-framework-linux-x64',
    os: 'linux',
    cpu: 'x64',
    libc: ['glibc'],
    binaryName: 'avant',
    description: 'Linux x86_64 (glibc)',
  },
  'linux-arm64': {
    packageName: 'avant-framework-linux-arm64',
    os: 'linux',
    cpu: 'arm64',
    libc: ['glibc'],
    binaryName: 'avant',
    description: 'Linux ARM64 (glibc)',
  },
  'darwin-x64': {
    packageName: 'avant-framework-darwin-x64',
    os: 'darwin',
    cpu: 'x64',
    binaryName: 'avant',
    description: 'macOS x86_64',
  },
  'darwin-arm64': {
    packageName: 'avant-framework-darwin-arm64',
    os: 'darwin',
    cpu: 'arm64',
    binaryName: 'avant',
    description: 'macOS ARM64',
  },
  'win32-x64': {
    packageName: 'avant-framework-win32-x64',
    os: 'win32',
    cpu: 'x64',
    binaryName: 'avant.exe',
    description: 'Windows x86_64',
  },
};

function fail(message) {
  process.stderr.write(`package-npm: ${message}\n`);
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

function readText(relative) {
  return fs.readFileSync(path.join(ROOT, relative), 'utf8');
}

function headerVersion() {
  const match = readText('include/avant/version.hpp').match(/kVersion\s*=\s*"([^"]+)"/);
  if (!match) fail('could not read kVersion from include/avant/version.hpp');
  return match[1];
}

function cmakeVersion() {
  const match = readText('CMakeLists.txt').match(/project\(AvanT\s+VERSION\s+([^\s)]+)/);
  if (!match) fail('could not read the project version from CMakeLists.txt');
  return match[1];
}

function copyFile(source, destination, mode) {
  fs.mkdirSync(path.dirname(destination), { recursive: true });
  fs.copyFileSync(source, destination);
  if (mode !== undefined) fs.chmodSync(destination, mode);
}

function writeJson(file, value) {
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, `${JSON.stringify(value, null, 2)}\n`);
}

function main() {
  const args = parseArgs(process.argv.slice(2));
  const version = args.version ?? headerVersion();
  if (!VERSION_PATTERN.test(version)) fail(`invalid version: ${version}`);
  if (version !== headerVersion()) {
    fail(`requested ${version} but include/avant/version.hpp declares ${headerVersion()}`);
  }
  if (version !== cmakeVersion()) {
    fail(`requested ${version} but CMakeLists.txt declares ${cmakeVersion()}`);
  }

  const platformKey = args.platform;
  if (!platformKey) fail('--platform is required');
  const platform = PLATFORMS[platformKey];
  if (!platform) {
    fail(`unsupported npm platform ${platformKey}; expected one of ${Object.keys(PLATFORMS).join(', ')}`);
  }
  if (!args.binary) fail('--binary is required');
  const binary = path.resolve(args.binary);
  if (!fs.existsSync(binary) || !fs.statSync(binary).isFile()) {
    fail(`native binary does not exist: ${binary}`);
  }

  const out = path.resolve(args.out ?? path.join(ROOT, 'dist', 'npm'));
  const mainDir = path.join(out, 'avant-framework');
  const platformDir = path.join(out, platform.packageName);
  fs.rmSync(mainDir, { recursive: true, force: true });
  fs.rmSync(platformDir, { recursive: true, force: true });

  copyFile(
    path.join(MAIN_SOURCE, 'main', 'bin', 'avant.js'),
    path.join(mainDir, 'bin', 'avant.js'),
    0o755,
  );
  copyFile(
    path.join(MAIN_SOURCE, 'main', 'lib', 'launcher.js'),
    path.join(mainDir, 'lib', 'launcher.js'),
  );
  copyFile(path.join(MAIN_SOURCE, 'README.md'), path.join(mainDir, 'README.md'));
  copyFile(path.join(ROOT, 'LICENSE'), path.join(mainDir, 'LICENSE'));
  copyFile(path.join(ROOT, 'NOTICE'), path.join(mainDir, 'NOTICE'));

  const optionalDependencies = {};
  for (const definition of Object.values(PLATFORMS)) {
    optionalDependencies[definition.packageName] = version;
  }

  writeJson(path.join(mainDir, 'package.json'), {
    name: 'avant-framework',
    version,
    description:
      'Native C++20 artificial computing framework: measured hardware, artificial devices, construction, execution and architecture evolution.',
    license: 'Apache-2.0',
    author: 'Neko AI',
    homepage: 'https://github.com/Luna-Productions/AvanT-framework#readme',
    repository: {
      type: 'git',
      url: 'git+https://github.com/Luna-Productions/AvanT-framework.git',
    },
    bugs: { url: 'https://github.com/Luna-Productions/AvanT-framework/issues' },
    bin: { avant: 'bin/avant.js' },
    main: 'lib/launcher.js',
    files: ['bin', 'lib', 'README.md', 'LICENSE', 'NOTICE'],
    engines: { node: '>=18.17' },
    optionalDependencies,
    keywords: [
      'avant',
      'artificial-computing',
      'ai',
      'cpp',
      'cmake',
      'native',
      'hardware',
      'architecture',
    ],
    publishConfig: { access: 'public' },
  });

  copyFile(
    binary,
    path.join(platformDir, 'bin', platform.binaryName),
    platform.os === 'win32' ? undefined : 0o755,
  );
  copyFile(path.join(ROOT, 'LICENSE'), path.join(platformDir, 'LICENSE'));
  copyFile(path.join(ROOT, 'NOTICE'), path.join(platformDir, 'NOTICE'));
  fs.writeFileSync(
    path.join(platformDir, 'README.md'),
    `# ${platform.packageName}\n\n` +
      `Native AvanT executable for ${platform.description}. This package is installed ` +
      'automatically as an optional dependency of `avant-framework`. It does not contain ' +
      'the CLI implementation; it ships the native C++ binary produced by the AvanT release ' +
      'workflow.\n',
  );

  const packageJson = {
    name: platform.packageName,
    version,
    description: `Native AvanT CLI binary for ${platform.description}`,
    license: 'Apache-2.0',
    author: 'Neko AI',
    homepage: 'https://github.com/Luna-Productions/AvanT-framework#readme',
    repository: {
      type: 'git',
      url: 'git+https://github.com/Luna-Productions/AvanT-framework.git',
    },
    bugs: { url: 'https://github.com/Luna-Productions/AvanT-framework/issues' },
    os: [platform.os],
    cpu: [platform.cpu],
    files: ['bin', 'README.md', 'LICENSE', 'NOTICE'],
    publishConfig: { access: 'public' },
  };
  if (platform.libc) packageJson.libc = platform.libc;
  writeJson(path.join(platformDir, 'package.json'), packageJson);

  process.stdout.write(`main package: ${mainDir}\n`);
  process.stdout.write(`platform package: ${platformDir}\n`);
}

main();
