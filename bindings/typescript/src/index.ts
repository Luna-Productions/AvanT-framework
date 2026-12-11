// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

import { existsSync, statSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import koffi from 'koffi';

export const ABI_VERSION = 1;

export enum AvantStatus {
  Ok = 0,
  InvalidArgument = 1,
  Unsupported = 2,
  NotFound = 3,
  ResourceExhausted = 4,
  Unavailable = 5,
  Internal = 6,
  VersionMismatch = 7,
}

const STATUS_NAMES: Record<number, string> = {
  [AvantStatus.Ok]: 'ok',
  [AvantStatus.InvalidArgument]: 'invalid_argument',
  [AvantStatus.Unsupported]: 'unsupported',
  [AvantStatus.NotFound]: 'not_found',
  [AvantStatus.ResourceExhausted]: 'resource_exhausted',
  [AvantStatus.Unavailable]: 'unavailable',
  [AvantStatus.Internal]: 'internal',
  [AvantStatus.VersionMismatch]: 'version_mismatch',
};

export function statusName(status: number): string {
  return STATUS_NAMES[status] ?? 'unknown';
}

export class AvantError extends Error {
  readonly status: AvantStatus;
  readonly statusName: string;

  constructor(status: AvantStatus, message: string, context?: string) {
    const name = statusName(status);
    super(`${context ? `${context}: ` : ''}${name}: ${message}`);
    this.name = 'AvantError';
    this.status = status;
    this.statusName = name;
  }
}

export interface AvantCapabilities {
  logicalCores: number;
  affinityCores: number;
  effectiveCores: number;
  memoryTotalBytes: bigint;
  memoryAvailableBytes: bigint;
  backendCount: number;
  physicalGpuCount: number;
  flags: number;
  hasCpu: boolean;
  hasSoftwareGpu: boolean;
  hasPhysicalGpu: boolean;
}

export class AhrBuildResult {
  readonly machine: AvantMachine | null;
  readonly reportJson: string;

  constructor(machine: AvantMachine | null, reportJson: string) {
    this.machine = machine;
    this.reportJson = reportJson;
  }

  get accepted(): boolean {
    return this.machine !== null;
  }
}

koffi.alias('avant_status', 'int');

const NativeError = koffi.struct('avant_error', {
  struct_size: 'uint32_t',
  abi_version: 'uint32_t',
  status: 'avant_status',
  message: koffi.array('char', 512),
});

const NativeCapabilities = koffi.struct('avant_capabilities', {
  struct_size: 'uint32_t',
  abi_version: 'uint32_t',
  logical_cores: 'uint32_t',
  affinity_cores: 'uint32_t',
  effective_cores: 'double',
  memory_total_bytes: 'uint64_t',
  memory_available_bytes: 'uint64_t',
  backend_count: 'uint32_t',
  flags: 'uint32_t',
  physical_gpu_count: 'uint32_t',
});

const EngineHandle = koffi.opaque('avant_engine');
const MachineHandle = koffi.opaque('avant_machine');

interface NativeErrorValue {
  struct_size: number;
  abi_version: number;
  status: number;
  message: string;
}

interface NativeCapabilitiesValue {
  struct_size: number;
  abi_version: number;
  logical_cores: number;
  affinity_cores: number;
  effective_cores: number;
  memory_total_bytes: number | bigint;
  memory_available_bytes: number | bigint;
  backend_count: number;
  flags: number;
  physical_gpu_count: number;
}

interface NativeLibrary {
  abiVersion(): number;
  versionString(): string;
  versionJson(out: [unknown], error: NativeErrorValue): number;
  engineCreate(out: [unknown], error: NativeErrorValue): number;
  engineDestroy(engine: unknown): void;
  engineCapabilities(
    engine: unknown,
    out: NativeCapabilitiesValue,
    error: NativeErrorValue,
  ): number;
  engineCapabilitiesJson(engine: unknown, out: [unknown], error: NativeErrorValue): number;
  engineDevicesJson(engine: unknown, out: [unknown], error: NativeErrorValue): number;
  engineValidate(
    engine: unknown,
    document: string,
    length: number,
    out: [unknown],
    error: NativeErrorValue,
  ): number;
  engineBuild(
    engine: unknown,
    document: string,
    length: number,
    machine: [unknown],
    out: [unknown],
    error: NativeErrorValue,
  ): number;
  machineReport(machine: unknown, out: [unknown], error: NativeErrorValue): number;
  machineCapacity(machine: unknown, out: [unknown], error: NativeErrorValue): number;
  machineExecute(
    machine: unknown,
    operation: string,
    dtype: string,
    matrixSize: number,
    threads: number,
    timeoutMs: number | bigint,
    out: [unknown],
    error: NativeErrorValue,
  ): number;
  machineExecuteJson(
    machine: unknown,
    document: string,
    length: number,
    out: [unknown],
    error: NativeErrorValue,
  ): number;
  machineDestroy(machine: unknown): void;
  stringFree(value: unknown): void;
}

function platformLibraryName(): string {
  if (process.platform === 'win32') return 'avant.dll';
  if (process.platform === 'darwin') return 'libavant.dylib';
  return 'libavant.so';
}

function repositoryRoot(): string {
  return resolve(dirname(fileURLToPath(import.meta.url)), '../../../..');
}

function candidateDirectories(): string[] {
  const directories: string[] = [];
  const push = (value: string | undefined): void => {
    if (value && !directories.includes(value)) directories.push(value);
  };

  push(process.env.AVANT_CAPI_LIB_DIR);
  push(process.env.AVANT_LIBRARY_PATH);
  push(process.cwd());
  push(join(repositoryRoot(), 'build/dev'));
  push(join(repositoryRoot(), 'build/release'));
  push(join(repositoryRoot(), 'build/werror'));

  for (const variable of ['LD_LIBRARY_PATH', 'DYLD_LIBRARY_PATH', 'PATH']) {
    for (const directory of (process.env[variable] ?? '').split(':')) {
      push(directory);
    }
  }
  return directories;
}

function resolveLibrary(): string {
  const explicit = process.env.AVANT_LIBRARY_PATH;
  if (explicit && existsSync(explicit) && statSync(explicit).isFile()) {
    return explicit;
  }

  const name = platformLibraryName();
  for (const directory of candidateDirectories()) {
    if (!directory) continue;
    const candidate = join(directory, name);
    if (existsSync(candidate)) return candidate;
  }

  throw new AvantError(
    AvantStatus.Unavailable,
    `could not find ${name}; set AVANT_CAPI_LIB_DIR or AVANT_LIBRARY_PATH`,
  );
}

let nativeLibrary: NativeLibrary | null = null;

function native(): NativeLibrary {
  if (nativeLibrary !== null) return nativeLibrary;

  const library = koffi.load(resolveLibrary());
  nativeLibrary = {
    abiVersion: library.func('uint32_t avant_capi_abi_version()'),
    versionString: library.func('const char *avant_capi_version_string()'),
    versionJson: library.func(
      'avant_status avant_version_json(_Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    engineCreate: library.func(
      'avant_status avant_engine_create(_Out_ avant_engine **out_engine, _Inout_ avant_error *error)',
    ),
    engineDestroy: library.func('void avant_engine_destroy(avant_engine *engine)'),
    engineCapabilities: library.func(
      'avant_status avant_engine_capabilities(avant_engine *engine, _Inout_ avant_capabilities *out_capabilities, _Inout_ avant_error *error)',
    ),
    engineCapabilitiesJson: library.func(
      'avant_status avant_engine_capabilities_json(avant_engine *engine, _Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    engineDevicesJson: library.func(
      'avant_status avant_engine_devices_json(avant_engine *engine, _Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    engineValidate: library.func(
      'avant_status avant_engine_validate_ahr_json(avant_engine *engine, const char *document, size_t length, _Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    engineBuild: library.func(
      'avant_status avant_engine_build_ahr_json(avant_engine *engine, const char *document, size_t length, _Out_ avant_machine **out_machine, _Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    machineReport: library.func(
      'avant_status avant_machine_report_json(avant_machine *machine, _Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    machineCapacity: library.func(
      'avant_status avant_machine_capacity_json(avant_machine *machine, _Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    machineExecute: library.func(
      'avant_status avant_machine_execute(avant_machine *machine, const char *operation, const char *dtype, uint32_t matrix_size, uint32_t threads, uint64_t timeout_ms, _Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    machineExecuteJson: library.func(
      'avant_status avant_machine_execute_json(avant_machine *machine, const char *document, size_t length, _Out_ void **out_json, _Inout_ avant_error *error)',
    ),
    machineDestroy: library.func('void avant_machine_destroy(avant_machine *machine)'),
    stringFree: library.func('void avant_string_free(void *string)'),
  };
  return nativeLibrary;
}

function makeError(): NativeErrorValue {
  return {
    struct_size: koffi.sizeof(NativeError),
    abi_version: ABI_VERSION,
    status: AvantStatus.Ok,
    message: '',
  };
}

function check(status: number, error: NativeErrorValue, context: string): void {
  if (status === AvantStatus.Ok) return;
  const message = error.message.trim() || statusName(status);
  throw new AvantError(status, message, context);
}

function takeString(pointer: unknown): string {
  if (pointer === null || pointer === undefined || pointer === 0n) {
    throw new AvantError(AvantStatus.Internal, 'AvanT returned a NULL JSON string');
  }
  try {
    return koffi.decode(pointer as bigint, 'char', -1) as string;
  } finally {
    native().stringFree(pointer);
  }
}

function takeBigInt(value: number | bigint): bigint {
  return typeof value === 'bigint' ? value : BigInt(value);
}

function ensureAbi(): void {
  const runtime = native().abiVersion();
  if (runtime !== ABI_VERSION) {
    throw new AvantError(
      AvantStatus.VersionMismatch,
      `AvanT C ABI ${runtime} does not match the binding ABI ${ABI_VERSION}`,
    );
  }
}

export function abiVersion(): number {
  return native().abiVersion();
}

export function versionString(): string {
  return native().versionString();
}

export function versionJson(): string {
  const error = makeError();
  const output: [unknown] = [null];
  const status = native().versionJson(output, error);
  check(status, error, 'versionJson');
  return takeString(output[0]);
}

export class AvantEngine {
  private handle: bigint | null;

  private constructor(handle: bigint) {
    this.handle = handle;
  }

  static create(): AvantEngine {
    ensureAbi();
    const error = makeError();
    const output: [unknown] = [null];
    const status = native().engineCreate(output, error);
    check(status, error, 'engineCreate');
    if (output[0] === null || output[0] === 0n) {
      throw new AvantError(AvantStatus.Internal, 'AvanT returned a NULL engine handle');
    }
    return new AvantEngine(output[0] as bigint);
  }

  private openHandle(): bigint {
    if (this.handle === null) {
      throw new AvantError(AvantStatus.InvalidArgument, 'engine is disposed');
    }
    return this.handle;
  }

  capabilities(): AvantCapabilities {
    const error = makeError();
    const output: NativeCapabilitiesValue = {
      struct_size: koffi.sizeof(NativeCapabilities),
      abi_version: ABI_VERSION,
      logical_cores: 0,
      affinity_cores: 0,
      effective_cores: 0,
      memory_total_bytes: 0,
      memory_available_bytes: 0,
      backend_count: 0,
      flags: 0,
      physical_gpu_count: 0,
    };
    const status = native().engineCapabilities(this.openHandle(), output, error);
    check(status, error, 'capabilities');
    return {
      logicalCores: output.logical_cores,
      affinityCores: output.affinity_cores,
      effectiveCores: output.effective_cores,
      memoryTotalBytes: takeBigInt(output.memory_total_bytes),
      memoryAvailableBytes: takeBigInt(output.memory_available_bytes),
      backendCount: output.backend_count,
      physicalGpuCount: output.physical_gpu_count,
      flags: output.flags,
      hasCpu: (output.flags & 1) !== 0,
      hasSoftwareGpu: (output.flags & 2) !== 0,
      hasPhysicalGpu: (output.flags & 4) !== 0,
    };
  }

  capabilitiesJson(): string {
    const error = makeError();
    const output: [unknown] = [null];
    const status = native().engineCapabilitiesJson(this.openHandle(), output, error);
    check(status, error, 'capabilitiesJson');
    return takeString(output[0]);
  }

  devicesJson(): string {
    const error = makeError();
    const output: [unknown] = [null];
    const status = native().engineDevicesJson(this.openHandle(), output, error);
    check(status, error, 'devicesJson');
    return takeString(output[0]);
  }

  validateAhr(document: string): string {
    const error = makeError();
    const output: [unknown] = [null];
    const status = native().engineValidate(
      this.openHandle(),
      document,
      Buffer.byteLength(document, 'utf8'),
      output,
      error,
    );
    check(status, error, 'validateAhr');
    return takeString(output[0]);
  }

  buildAhr(document: string): AhrBuildResult {
    const error = makeError();
    const machine: [unknown] = [null];
    const output: [unknown] = [null];
    const status = native().engineBuild(
      this.openHandle(),
      document,
      Buffer.byteLength(document, 'utf8'),
      machine,
      output,
      error,
    );

    let report: string | null = null;
    if (output[0] !== null && output[0] !== 0n) {
      report = takeString(output[0]);
    }

    if (status === AvantStatus.Ok) {
      if (machine[0] === null || machine[0] === 0n) {
        throw new AvantError(AvantStatus.Internal, 'AvanT accepted a machine but returned a NULL handle');
      }
      return new AhrBuildResult(new AvantMachine(machine[0] as bigint), report ?? '');
    }

    if (machine[0] !== null && machine[0] !== 0n) {
      native().machineDestroy(machine[0]);
    }

    if (
      (status === AvantStatus.InvalidArgument || status === AvantStatus.Unsupported) &&
      report !== null
    ) {
      return new AhrBuildResult(null, report);
    }

    const message = error.message.trim() || statusName(status);
    throw new AvantError(status, message, 'buildAhr');
  }

  dispose(): void {
    if (this.handle !== null) {
      native().engineDestroy(this.handle);
      this.handle = null;
    }
  }
}

export class AvantMachine {
  private handle: bigint | null;

  constructor(handle: bigint) {
    this.handle = handle;
  }

  private openHandle(): bigint {
    if (this.handle === null) {
      throw new AvantError(AvantStatus.InvalidArgument, 'machine is disposed');
    }
    return this.handle;
  }

  reportJson(): string {
    const error = makeError();
    const output: [unknown] = [null];
    const status = native().machineReport(this.openHandle(), output, error);
    check(status, error, 'reportJson');
    return takeString(output[0]);
  }

  capacityJson(): string {
    const error = makeError();
    const output: [unknown] = [null];
    const status = native().machineCapacity(this.openHandle(), output, error);
    check(status, error, 'capacityJson');
    return takeString(output[0]);
  }

  execute(
    operation: string,
    dtype: string,
    matrixSize: number,
    threads: number,
    timeoutMs: number | bigint = 0,
  ): string {
    const error = makeError();
    const output: [unknown] = [null];
    const status = native().machineExecute(
      this.openHandle(),
      operation,
      dtype,
      matrixSize,
      threads,
      timeoutMs,
      output,
      error,
    );
    check(status, error, 'execute');
    return takeString(output[0]);
  }

  executeJson(document: string): string {
    const error = makeError();
    const output: [unknown] = [null];
    const status = native().machineExecuteJson(
      this.openHandle(),
      document,
      Buffer.byteLength(document, 'utf8'),
      output,
      error,
    );
    check(status, error, 'executeJson');
    return takeString(output[0]);
  }

  dispose(): void {
    if (this.handle !== null) {
      native().machineDestroy(this.handle);
      this.handle = null;
    }
  }
}
