// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

using System.Runtime.InteropServices;

namespace AvanT;

[StructLayout(LayoutKind.Sequential)]
public struct AvantCapabilities
{
    public uint StructSize;
    public uint AbiVersion;
    public uint LogicalCores;
    public uint AffinityCores;
    public double EffectiveCores;
    public ulong MemoryTotalBytes;
    public ulong MemoryAvailableBytes;
    public uint BackendCount;
    public uint Flags;
    public uint PhysicalGpuCount;

    public readonly bool HasCpu => (Flags & 1) != 0;
    public readonly bool HasSoftwareGpu => (Flags & 2) != 0;
    public readonly bool HasPhysicalGpu => (Flags & 4) != 0;

    internal static AvantCapabilities Create() => new()
    {
        StructSize = (uint)Marshal.SizeOf<AvantCapabilities>(),
        AbiVersion = AvantNative.AbiVersion,
    };
}
