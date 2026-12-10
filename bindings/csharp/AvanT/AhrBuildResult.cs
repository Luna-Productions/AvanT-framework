// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

namespace AvanT;

public sealed class AhrBuildResult
{
    public AvantMachine? Machine { get; }
    public string ReportJson { get; }
    public bool Accepted => Machine is not null;

    internal AhrBuildResult(AvantMachine? machine, string reportJson)
    {
        Machine = machine;
        ReportJson = reportJson;
    }
}
