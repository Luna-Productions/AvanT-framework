// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

using System.Runtime.InteropServices;

namespace AvanT;

[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeError
{
    internal const int MessageCapacity = 512;

    public uint StructSize;
    public uint AbiVersion;
    public AvantStatus Status;
    public fixed byte Message[MessageCapacity];

    public static NativeError Create() => new()
    {
        StructSize = (uint)sizeof(NativeError),
        AbiVersion = AvantNative.AbiVersion,
        Status = AvantStatus.Ok,
    };

    public readonly string GetMessage()
    {
        fixed (byte* value = Message)
        {
            return Marshal.PtrToStringUTF8((IntPtr)value) ?? string.Empty;
        }
    }
}
