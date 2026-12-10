# AvanT C# binding

P/Invoke bindings for the AvanT C ABI. The library owns native handles through
`SafeHandle`, maps `avant_status` to `AvantException` and releases every native
string with `avant_string_free`.

## Build the native library first

```bash
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAVANT_BUILD_TESTS=ON
cmake --build build/dev
```

The managed assembly does not bundle the native library. Put `libavant.so`,
`libavant.dylib` or `avant.dll` on the platform loader path, or configure an
explicit path before the first call:

```csharp
AvantNative.ConfigureLibraryPath("/opt/avant/lib");
```

`ConfigureLibraryPath` accepts a file or a directory and must run once at
process startup, before any other AvanT call.

## Use

From a checkout, add a project reference:

```xml
<ItemGroup>
  <ProjectReference Include="bindings/csharp/AvanT/AvanT.csproj" />
</ItemGroup>
```

```csharp
using AvanT;

using var engine = AvantEngine.Create();
var capabilities = engine.GetCapabilities();
var validation = engine.ValidateAhr(document);
var build = engine.BuildAhr(document);

if (build.Machine is { } machine)
{
    using (machine)
    {
        var report = machine.Execute("matmul", "uint64", 8, 1, 0);
        Console.WriteLine(report);
    }
}
else
{
    Console.Error.WriteLine(build.ReportJson);
}
```

`BuildAhr` returns `AhrBuildResult`. A rejected machine is not an exception when
the C ABI produced a report: `Accepted` is false, `Machine` is null and
`ReportJson` contains `avant.ahr-build/v1`. Malformed documents and invalid
requests throw `AvantException` with the native `AvantStatus`.

## Build and test

```bash
dotnet build bindings/csharp/AvanT/AvanT.csproj -c Release
AVANT_CAPI_LIB_DIR="$PWD/build/dev" \
  dotnet run --project bindings/csharp/AvanT.Tests/AvanT.Tests.csproj -c Release
```

The test program covers ABI/version discovery, measured capabilities, AHNR
validation/build/execution, rejected machines, malformed documents and disposed
handles.

## Limits

The binding targets .NET 8 and ABI version 1. It is tested on Linux x86_64; the
P/Invoke declarations are portable, but this repository does not yet run the C#
suite on macOS or Windows. The library is source-distributed in this repository
and is not on NuGet. The binding does not add thread-safety guarantees beyond
the C ABI.
