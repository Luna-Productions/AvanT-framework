// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

using System.Runtime.InteropServices;
using System.Threading;

namespace AvanT;

public static class AvantNative
{
    public const uint AbiVersion = 1;

    private static int _resolverInstalled;

    public static uint RuntimeAbiVersion => NativeMethods.avant_capi_abi_version();

    public static string VersionString =>
        Marshal.PtrToStringUTF8(NativeMethods.avant_capi_version_string()) ?? string.Empty;

    public static string StatusName(AvantStatus status) =>
        Marshal.PtrToStringUTF8(NativeMethods.avant_status_name(status)) ?? "unknown";

    public static string VersionJson()
    {
        var error = NativeError.Create();
        var status = NativeMethods.avant_version_json(out var output, ref error);
        ThrowIfError(status, ref error, "versionJson");
        return TakeString(output);
    }

    /// <summary>
    /// Resolves the native library from an explicit file or directory before
    /// the first P/Invoke call. Call this once at process startup.
    /// </summary>
    public static void ConfigureLibraryPath(string path)
    {
        ArgumentException.ThrowIfNullOrWhiteSpace(path);

        var resolved = Directory.Exists(path) ? Path.Combine(path, PlatformLibraryName()) : path;
        if (!File.Exists(resolved))
        {
            throw new FileNotFoundException(
                $"AvanT native library was not found at '{resolved}'", resolved);
        }

        if (Interlocked.CompareExchange(ref _resolverInstalled, 1, 0) != 0)
        {
            throw new InvalidOperationException(
                "The AvanT DllImport resolver has already been configured.");
        }

        try
        {
            NativeLibrary.SetDllImportResolver(
                typeof(AvantNative).Assembly,
                (libraryName, _, _) =>
                    libraryName == NativeMethods.LibraryName
                        ? NativeLibrary.Load(resolved)
                        : IntPtr.Zero);
        }
        catch
        {
            Interlocked.Exchange(ref _resolverInstalled, 0);
            throw;
        }
    }

    public static void EnsureCompatible()
    {
        var runtime = RuntimeAbiVersion;
        if (runtime != AbiVersion)
        {
            throw new AvantException(
                AvantStatus.VersionMismatch,
                $"AvanT C ABI {runtime} does not match the binding ABI {AbiVersion}");
        }
    }

    internal static string TakeString(IntPtr value)
    {
        if (value == IntPtr.Zero)
        {
            throw new AvantException(
                AvantStatus.Internal, "AvanT returned a NULL JSON string");
        }

        try
        {
            return Marshal.PtrToStringUTF8(value) ?? string.Empty;
        }
        finally
        {
            NativeMethods.avant_string_free(value);
        }
    }

    internal static void ThrowIfError(
        AvantStatus status, ref NativeError error, string context)
    {
        if (status == AvantStatus.Ok)
        {
            return;
        }

        var message = error.GetMessage();
        if (string.IsNullOrWhiteSpace(message))
        {
            message = StatusName(status);
        }
        throw new AvantException(status, message, context);
    }

    private static string PlatformLibraryName()
    {
        if (OperatingSystem.IsWindows())
        {
            return "avant.dll";
        }
        if (OperatingSystem.IsMacOS())
        {
            return "libavant.dylib";
        }
        return "libavant.so";
    }
}
