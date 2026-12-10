// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace AvanT;

public sealed class AvantMachine : IDisposable
{
    private sealed class MachineSafeHandle : SafeHandleZeroOrMinusOneIsInvalid
    {
        internal MachineSafeHandle(IntPtr handle) : base(ownsHandle: true)
        {
            SetHandle(handle);
        }

        protected override bool ReleaseHandle()
        {
            NativeMethods.avant_machine_destroy(handle);
            return true;
        }
    }

    private readonly MachineSafeHandle _handle;

    internal AvantMachine(IntPtr handle)
    {
        _handle = new MachineSafeHandle(handle);
    }

    public string ReportJson()
    {
        return Invoke(handle =>
        {
            var error = NativeError.Create();
            var status = NativeMethods.avant_machine_report_json(
                handle, out var output, ref error);
            AvantNative.ThrowIfError(status, ref error, "reportJson");
            return AvantNative.TakeString(output);
        });
    }

    public string CapacityJson()
    {
        return Invoke(handle =>
        {
            var error = NativeError.Create();
            var status = NativeMethods.avant_machine_capacity_json(
                handle, out var output, ref error);
            AvantNative.ThrowIfError(status, ref error, "capacityJson");
            return AvantNative.TakeString(output);
        });
    }

    public string Execute(
        string operation,
        string dtype,
        uint matrixSize,
        uint threads,
        ulong timeoutMs = 0)
    {
        ArgumentNullException.ThrowIfNull(operation);
        ArgumentNullException.ThrowIfNull(dtype);
        return Invoke(handle =>
        {
            var error = NativeError.Create();
            var status = NativeMethods.avant_machine_execute(
                handle, operation, dtype, matrixSize, threads, timeoutMs,
                out var output, ref error);
            AvantNative.ThrowIfError(status, ref error, "execute");
            return AvantNative.TakeString(output);
        });
    }

    public string ExecuteJson(string document)
    {
        ArgumentNullException.ThrowIfNull(document);
        var bytes = Encoding.UTF8.GetBytes(document);
        return Invoke(handle =>
        {
            var error = NativeError.Create();
            var status = NativeMethods.avant_machine_execute_json(
                handle, bytes, (nuint)bytes.Length, out var output, ref error);
            AvantNative.ThrowIfError(status, ref error, "executeJson");
            return AvantNative.TakeString(output);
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
