// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

using AvanT;

const string machineDocument = """
{
  "schema": "avant.ahr/v1",
  "id": "ahr:csharp-binding",
  "cpu": {
    "units": [
      {
        "id": "cpu:0",
        "kind": "matrix",
        "vcpus": 2,
        "threads": 1,
        "operations": ["matmul"],
        "dtypes": ["uint64"]
      }
    ]
  },
  "memory": {
    "spaces": [
      { "id": "ram:0", "domain": "host_ram", "bytes": 8388608 }
    ]
  }
}
""";

var libraryDirectory = Environment.GetEnvironmentVariable("AVANT_CAPI_LIB_DIR");
if (!string.IsNullOrWhiteSpace(libraryDirectory))
{
    AvantNative.ConfigureLibraryPath(libraryDirectory);
}

Check(AvantNative.RuntimeAbiVersion == AvantNative.AbiVersion, "C ABI version matches");
Check(AvantNative.VersionString == "0.4.0", "engine version is 0.4.0");
Check(AvantNative.VersionJson().Contains("avant.version/v1"), "version JSON schema");
Check(AvantNative.StatusName(AvantStatus.Unsupported) == "unsupported", "status name");

using var engine = AvantEngine.Create();
var capabilities = engine.GetCapabilities();
Check(capabilities.LogicalCores > 0, "measured logical cores");
Check(capabilities.HasCpu, "CPU capability flag");
Check(
    capabilities.HasPhysicalGpu == (capabilities.PhysicalGpuCount > 0),
    "physical GPU count and capability flag agree");
Check(engine.GetCapabilitiesJson().Contains("avant.capabilities/v1"), "capability JSON");
Check(engine.GetCapabilitiesJson().Contains("\"gpus\""), "capability GPU discovery");
Check(engine.GetDevicesJson().Contains("avant.device/v1"), "device JSON");

var validation = engine.ValidateAhr(machineDocument);
Check(validation.Contains("avant.ahr-validation/v1"), "validation schema");
Check(validation.Contains("\"valid\": true"), "machine validates");

var build = engine.BuildAhr(machineDocument);
Check(build.Accepted, "machine builds");
Check(build.ReportJson.Contains("avant.ahr-build/v1"), "build schema");

using (var machine = build.Machine!)
{
    Check(machine.ReportJson().Contains("avant.ahr-build/v1"), "machine report");
    Check(machine.CapacityJson().Contains("avant.ahr-capacity/v1"), "capacity report");

    var execution = machine.Execute("matmul", "uint64", 8, 1, 0);
    Check(execution.Contains("avant.execution/v1"), "execution schema");
    Check(execution.Contains("\"succeeded\": true"), "execution succeeded");
}

var overcommit = machineDocument.Replace("8388608", "1099511627776");
var rejected = engine.BuildAhr(overcommit);
Check(!rejected.Accepted, "overcommit is rejected");
Check(rejected.Machine is null, "rejected machine has no handle");
Check(rejected.ReportJson.Contains("\"accepted\": false"), "rejection report is preserved");

try
{
    engine.ValidateAhr("""{"schema":"avant.ahr/v2","id":"bad"}""");
    throw new Exception("malformed document did not fail");
}
catch (AvantException error)
{
    Check(error.Status == AvantStatus.InvalidArgument, "malformed document status");
}

engine.Dispose();
try
{
    engine.GetCapabilities();
    throw new Exception("disposed engine was usable");
}
catch (ObjectDisposedException)
{
}

Console.WriteLine("AvanT C# binding ok");

static void Check(bool condition, string message)
{
    if (!condition)
    {
        throw new Exception($"FAIL: {message}");
    }
}
