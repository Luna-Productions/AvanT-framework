// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

namespace AvanT;

public sealed class AvantException : Exception
{
    public AvantStatus Status { get; }
    public string NativeMessage { get; }

    public AvantException(AvantStatus status, string message, string? context = null)
        : base(FormatMessage(status, message, context))
    {
        Status = status;
        NativeMessage = message;
    }

    private static string FormatMessage(AvantStatus status, string message, string? context)
    {
        var prefix = context is null ? string.Empty : $"{context}: ";
        return $"{prefix}{status}: {message}";
    }
}
