// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace AvanT;

public sealed class AvantEngine : IDisposable
{
    private sealed class EngineSafeHandle : SafeHandleZeroOrMinusOneIsInvalid
    {
        internal EngineSafeHandle(IntPtr handle) : base(ownsHandle: true)
        {
            SetHandle(handle);
        }

        protected override bool ReleaseHandle()
        {
            NativeMethods.avant_engine_destroy(handle);
            return true;
        }
    }

    private readonly EngineSafeHandle _handle;

    private AvantEngine(IntPtr handle)
    {
        _handle = new EngineSafeHandle(handle);
    }

    public static AvantEngine Create()
    {
        AvantNative.EnsureCompatible();
        var error = NativeError.Create();
        var status = NativeMethods.avant_engine_create(out var handle, ref error);
        AvantNative.ThrowIfError(status, ref error, "engineCreate");
        if (handle == IntPtr.Zero)
        {
            throw new AvantException(
                AvantStatus.Internal, "AvanT returned a NULL engine handle");
        }
        return new AvantEngine(handle);
    }

    public AvantCapabilities GetCapabilities()
    {
        return Invoke(handle =>
        {
            var capabilities = AvantCapabilities.Create();
            var error = NativeError.Create();
            var status = NativeMethods.avant_engine_capabilities(
                handle, ref capabilities, ref error);
            AvantNative.ThrowIfError(status, ref error, "capabilities");
            return capabilities;
        });
    }

    public string GetCapabilitiesJson()
    {
        return Invoke(handle =>
        {
            var error = NativeError.Create();
            var status = NativeMethods.avant_engine_capabilities_json(
                handle, out var output, ref error);
            AvantNative.ThrowIfError(status, ref error, "capabilitiesJson");
            return AvantNative.TakeString(output);
        });
    }

    public string GetDevicesJson()
    {
        return Invoke(handle =>
        {
            var error = NativeError.Create();
            var status = NativeMethods.avant_engine_devices_json(
                handle, out var output, ref error);
            AvantNative.ThrowIfError(status, ref error, "devicesJson");
            return AvantNative.TakeString(output);
        });
    }

    public string ValidateAhr(string document)
    {
        ArgumentNullException.ThrowIfNull(document);
        var bytes = Encoding.UTF8.GetBytes(document);
        return Invoke(handle =>
        {
            var error = NativeError.Create();
            var status = NativeMethods.avant_engine_validate_ahr_json(
                handle, bytes, (nuint)bytes.Length, out var output, ref error);
            AvantNative.ThrowIfError(status, ref error, "validateAhr");
            return AvantNative.TakeString(output);
        });
    }

    public AhrBuildResult BuildAhr(string document)
    {
        ArgumentNullException.ThrowIfNull(document);
        var bytes = Encoding.UTF8.GetBytes(document);
        return Invoke(handle =>
        {
            var error = NativeError.Create();
            var status = NativeMethods.avant_engine_build_ahr_json(
                handle, bytes, (nuint)bytes.Length, out var machine, out var output,
                ref error);

            string? report = output == IntPtr.Zero ? null : AvantNative.TakeString(output);
            if (status == AvantStatus.Ok)
            {
                if (machine == IntPtr.Zero)
                {
                    throw new AvantException(
                        AvantStatus.Internal,
                        "AvanT accepted a machine but returned a NULL handle");
                }
                return new AhrBuildResult(new AvantMachine(machine), report ?? string.Empty);
            }

            if (machine != IntPtr.Zero)
            {
                NativeMethods.avant_machine_destroy(machine);
            }

            // A rejected machine still produces a report. Report-less failures
            // (for example malformed documents) are errors.
            if ((status == AvantStatus.InvalidArgument ||
                 status == AvantStatus.Unsupported) && report is not null)
            {
                return new AhrBuildResult(null, report);
            }

            var message = error.GetMessage();
            if (string.IsNullOrWhiteSpace(message))
            {
                message = AvantNative.StatusName(status);
            }
            throw new AvantException(status, message, "buildAhr");
        });
    }

    public void Dispose()
    {
        _handle.Dispose();
    }

    private T Invoke<T>(Func<IntPtr, T> action)
    {
        var addRef = false;
        _handle.DangerousAddRef(ref addRef);
        try
        {
            return action(_handle.DangerousGetHandle());
        }
        finally
        {
            if (addRef)
            {
                _handle.DangerousRelease();
            }
        }
    }
}
