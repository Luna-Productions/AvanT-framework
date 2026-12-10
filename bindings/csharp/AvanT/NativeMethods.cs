// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

using System.Runtime.InteropServices;

namespace AvanT;

internal static class NativeMethods
{
    internal const string LibraryName = "avant";

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern uint avant_capi_abi_version();

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern IntPtr avant_capi_version_string();

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern IntPtr avant_status_name(AvantStatus status);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_version_json(
        out IntPtr outJson, ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_engine_create(
        out IntPtr outEngine, ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void avant_engine_destroy(IntPtr engine);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_engine_capabilities(
        IntPtr engine, ref AvantCapabilities outCapabilities, ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_engine_capabilities_json(
        IntPtr engine, out IntPtr outJson, ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_engine_devices_json(
        IntPtr engine, out IntPtr outJson, ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_engine_validate_ahr_json(
        IntPtr engine, byte[] document, nuint length, out IntPtr outJson,
        ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_engine_build_ahr_json(
        IntPtr engine, byte[] document, nuint length, out IntPtr outMachine,
        out IntPtr outJson, ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_machine_report_json(
        IntPtr machine, out IntPtr outJson, ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_machine_capacity_json(
        IntPtr machine, out IntPtr outJson, ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_machine_execute(
        IntPtr machine,
        [MarshalAs(UnmanagedType.LPUTF8Str)] string operation,
        [MarshalAs(UnmanagedType.LPUTF8Str)] string dtype,
        uint matrixSize,
        uint threads,
        ulong timeoutMs,
        out IntPtr outJson,
        ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern AvantStatus avant_machine_execute_json(
        IntPtr machine, byte[] document, nuint length, out IntPtr outJson,
        ref NativeError error);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void avant_machine_destroy(IntPtr machine);

    [DllImport(LibraryName, CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
    internal static extern void avant_string_free(IntPtr value);
}
