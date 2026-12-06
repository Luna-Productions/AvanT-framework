// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

'use strict';

const fs = require('node:fs');
const path = require('node:path');
const { spawn } = require('node:child_process');
const { createRequire } = require('node:module');

const PLATFORM_PACKAGES = Object.freeze({
  'linux-x64': 'avant-framework-linux-x64',
  'linux-arm64': 'avant-framework-linux-arm64',
  'darwin-x64': 'avant-framework-darwin-x64',
  'darwin-arm64': 'avant-framework-darwin-arm64',
  'win32-x64': 'avant-framework-win32-x64',
});

const SUPPORTED = Object.keys(PLATFORM_PACKAGES).join(', ');

function platformKey() {
  return process.env.AVANT_PLATFORM || `${process.platform}-${process.arch}`;
}

function resolveBinary() {
  const override = process.env.AVANT_BINARY;
  if (override) {
    const resolved = path.resolve(override);
    if (!fs.existsSync(resolved) || !fs.statSync(resolved).isFile()) {
      throw new Error(`AVANT_BINARY does not point to a file: ${resolved}`);
    }
    return resolved;
  }

  const key = platformKey();
  const packageName = PLATFORM_PACKAGES[key];
  if (!packageName) {
    throw new Error(
      `no native npm package is available for ${key}. ` +
        `Supported npm targets: ${SUPPORTED}. ` +
        'Use the source installer from docs/install.md on other platforms.',
    );
  }

  if (process.platform === 'linux') {
    try {
      const report = process.report && process.report.getReport();
      if (report && !report.header.glibcVersionRuntime) {
        throw new Error(
          'musl libc is not supported by the Linux npm packages. ' +
            'Use the source installer from docs/install.md or a glibc environment.',
        );
      }
    } catch (error) {
      if (error instanceof Error && error.message.includes('musl libc')) throw error;
    }
  }

  const requireFromHere = createRequire(__filename);
  let packageVersion = 'the matching version';
  try {
    packageVersion = requireFromHere('../package.json').version;
  } catch {
    // The source template has no generated package.json; packaged installs do.
  }
  let packageJson;
  try {
    packageJson = requireFromHere.resolve(`${packageName}/package.json`);
  } catch {
    throw new Error(
      `the optional native package ${packageName} is not installed. ` +
        `It may not be published for this release, or npm may have skipped it. ` +
        `Reinstall avant-framework@${packageVersion}, use the installer in ` +
        'docs/install.md, or set AVANT_BINARY to a native AvanT executable.',
    );
  }

  const binaryName = key.startsWith('win32-') ? 'avant.exe' : 'avant';
  const binary = path.join(path.dirname(packageJson), 'bin', binaryName);
  if (!fs.existsSync(binary) || !fs.statSync(binary).isFile()) {
    throw new Error(`native package ${packageName} does not contain ${binaryName}`);
  }
  return binary;
}

function run() {
  let binary;
  try {
    binary = resolveBinary();
  } catch (error) {
    process.stderr.write(`avant: ${error.message}\n`);
    process.exitCode = 1;
    return;
  }

  const child = spawn(binary, process.argv.slice(2), {
    stdio: 'inherit',
    env: process.env,
    windowsHide: false,
  });

  child.on('error', (error) => {
    process.stderr.write(`avant: could not start ${binary}: ${error.message}\n`);
    process.exitCode = 1;
  });

  child.on('exit', (code, signal) => {
    if (signal) {
      process.kill(process.pid, signal);
      return;
    }
    process.exitCode = code === null ? 1 : code;
  });
}

module.exports = {
  PLATFORM_PACKAGES,
  SUPPORTED,
  platformKey,
  resolveBinary,
  run,
};
