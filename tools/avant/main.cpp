// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#include <algorithm>
#include <charconv>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#include "avant/construction/construction.hpp"
#include "avant/core/json.hpp"
#include "logo.hpp"
#include "avant/device/device.hpp"
#include "avant/evolution/evolution.hpp"
#include "avant/fabric/fabric.hpp"
#include "avant/hardware/capabilities.hpp"
#include "avant/runtime/execution.hpp"
#include "avant/scheduler/planner.hpp"
#include "avant/scheduler/request.hpp"
#include "avant/version.hpp"

namespace {

constexpr int kExitOk = 0;
constexpr int kExitInfeasible = 2;
constexpr int kExitUsage = 64;
constexpr int kExitInternal = 70;
constexpr int kExitExecutionFailed = 3;

constexpr std::string_view kErrorSchema = "avant.error/v1";
constexpr std::string_view kVersionSchema = "avant.version/v1";

struct GlobalOptions {
  bool json = false;
  bool help = false;
  bool version = false;
  bool no_color = false;
  bool logo = false;
};

bool stdout_is_terminal() {
#ifdef _WIN32
  return _isatty(_fileno(stdout)) != 0;
#else
  return isatty(STDOUT_FILENO) != 0;
#endif
}

struct Style {
  std::string paint(std::string_view, std::string_view text) const {
    return std::string(text);
  }

  std::string bold(std::string_view text) const { return paint("1", text); }
  std::string dim(std::string_view text) const { return paint("2", text); }
  std::string title(std::string_view text) const {
    return paint("1;36", text);
  }

  static bool is_status(std::string_view value) {
    return value == "available" || value == "unavailable" ||
           value == "feasible" || value == "infeasible" ||
           value == "succeeded" || value == "failed" ||
           value == "implemented" || value == "proposed";
  }

  std::string status(std::string_view value) const {
    return std::string(value);
  }
};

Style make_style(const GlobalOptions& global) {
  (void)global;
  // The CLI is intentionally monochrome; the style object keeps formatting
  // call sites stable without emitting terminal control sequences.
  return Style{};
}

unsigned terminal_width() {
  if (const char* columns = std::getenv("COLUMNS"); columns != nullptr) {
    std::uint64_t value = 0;
    const std::string_view text(columns);
    const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                        value);
    if (result.ec == std::errc{} && result.ptr == text.data() + text.size() &&
        value > 0 && value <= UINT_MAX) {
      return static_cast<unsigned>(value);
    }
  }
#ifdef _WIN32
  CONSOLE_SCREEN_BUFFER_INFO info{};
  if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
    const auto width = static_cast<unsigned>(info.srWindow.Right -
                                             info.srWindow.Left + 1);
    if (width > 0) {
      return width;
    }
  }
#else
  winsize size{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0) {
    return size.ws_col;
  }
#endif
  return 80;
}

void print_logo() {
  const auto logo = avant::cli::logo_for_columns(terminal_width());
  std::cout << logo.text << "\n";
}

struct Invocation {
  GlobalOptions global;
  std::string command;
  std::vector<std::string_view> args;
};

void print_root_help() {
  std::cout
      << "AvanT Compute Framework " << avant::kVersion << "\n\n"
      << "Usage:\n"
      << "  avant [--json] <command> [options]\n"
      << "  avant help [command]\n"
      << "  avant version [--json]\n"
      << "  avant --logo\n"
      << "  avant completion <bash|zsh|fish>\n\n"
      << "Commands:\n"
      << "  doctor       Report measured host CPU and host memory capabilities.\n"
      << "  fabric       Report or create logical AI pools backed by measured capacity.\n"
      << "  hardware     Inspect, construct and execute artificial devices.\n"
      << "  evolve       Generate, construct, benchmark and compare architectures.\n"
      << "  plan         Evaluate a resource request against the measured host.\n"
      << "  run          Execute a real CPU workload and report measured results.\n"
      << "  completion   Print shell completion for bash, zsh or fish.\n"
      << "  help         Show help for a command.\n"
      << "  version      Print the AvanT version.\n\n"
      << "Global options:\n"
      << "  --json             Emit machine-readable JSON.\n"
      << "  --format <text|json>\n"
      << "                     Select output format. Default: text.\n"
      << "  --no-color         Accepted for compatibility; output is monochrome.\n"
      << "  --logo             Print the AvanT ASCII logo and exit.\n"
      << "  -h, --help         Show help.\n"
      << "  -V, --version      Show version.\n\n"
      << "Examples:\n"
      << "  avant doctor\n"
      << "  avant fabric --json\n"
      << "  avant fabric create --spec hardware.json --json\n"
      << "  avant hardware --json\n"
      << "  avant hardware profiles --json\n"
      << "  avant hardware build --profile inference --json\n"
      << "  avant hardware operations --json\n"
      << "  avant hardware components\n"
      << "  avant hardware construct --spec architecture.json --json\n"
      << "  avant hardware execute --spec architecture.json --matrix-size 32 --json\n"
      << "  avant hardware execute --spec architecture.json \\\n"
      << "         --workload workload.json --memory-space tensor:0 --json\n"
      << "  avant evolve --workload attention --operation attention --dtype f64 --json\n"
      << "  avant plan --cpu-cores 4 --ram-gb 16\n"
      << "  avant plan --cpu-cores 2 --ram-mb 512 --workload cpu-matmul\n"
      << "  avant plan --cpu-cores 2 --ram-mb 512 --gpu-count 1 --vram-mb 1024\n"
      << "  avant plan --request tests/fixtures/request-v1.json --json\n"
      << "  avant run --matrix-size 256 --threads 2 --json\n"
      << "  avant version --json\n\n"
      << "The run command supports the deterministic cpu-matmul workload.\n"
      << "GPU execution is not implemented; AvanT never claims unmeasured GPU\n"
      << "capacity and never maps an accelerator request to CPU.\n\n"
      << "Exit codes: 0 success, 2 infeasible or resource-limited, 3 execution\n"
      << "failed, 64 usage, 70 internal.\n";
}

bool print_command_help(std::string_view command) {
  if (command == "doctor") {
    std::cout << "Usage: avant doctor [--json]\n\n"
              << "Report measured host CPU, host memory and backend availability.\n"
              << "No GPU capacity is reported unless a backend measures it.\n";
    return true;
  }
  if (command == "fabric") {
    std::cout << "Usage: avant fabric [--json]\n"
              << "       avant fabric --spec FILE|- [--json]\n"
              << "       avant fabric create --spec FILE|- [--json]\n\n"
              << "Report the artificial compute fabric: logical compute pools,\n"
              << "host/device memory domains, framework adapters and boundaries.\n"
              << "Unavailable accelerator and device-memory pools are reported with\n"
              << "zero capacity rather than omitted.\n\n"
              << "--spec applies an avant.hardware/v1 definition. CPU and host-memory\n"
              << "entries partition measured parent capacity. Accelerator and\n"
              << "non-host memory entries are explicitly simulated and remain\n"
              << "unavailable; they never satisfy physical requests.\n";
    return true;
  }
  if (command == "hardware") {
    std::cout
        << "Usage: avant hardware [--json]\n"
        << "       avant hardware --spec FILE|- [--json]\n"
        << "       avant hardware profiles [--json]\n"
        << "       avant hardware operations [--json]\n"
        << "       avant hardware components [--json]\n"
        << "       avant hardware construct --spec FILE|- [--json]\n"
        << "       avant hardware execute --spec FILE|- [--json]\n"
        << "              [--matrix-size N] [--threads N] [--timeout-ms N]\n"
        << "              [--operation ID] [--dtype NAME] [--queue ID]\n"
        << "              [--workload FILE] [--memory-space ID]\n"
        << "       avant hardware transfer --spec FILE|- --from ID --to ID\n"
        << "              [--bytes N] [--json]\n"
        << "       avant hardware build --profile ID [--json]\n"
        << "       avant hardware build --profile-file FILE|- [--json]\n"
        << "              [--cpu-cores N] [--ram-gb N | --ram-mb N]\n"
        << "              [--gpu-count N] [--vram-gb N | --vram-mb N]\n"
        << "              [--operation ID] [--dtype NAME]\n\n"
        << "A custom profile document uses avant.profile/v1 and contains one\n"
        << "\"profile\" object with id, category and requirements.\n\n"
        << "Inspect artificial devices backed by measured physical capacity, or\n"
        << "validate a declarative hardware profile. --spec applies an\n"
        << "avant.hardware/v1 definition and shows its logical/simulated devices.\n"
        << "The GPU device is present\n"
        << "with zero capacity and executable=false until a real backend exists.\n"
        << "A build is a configuration, not a reservation or an execution.\n\n"
        << "construct compiles an avant.architecture/v1 document into a\n"
        << "validated composition of processing units, memory spaces,\n"
        << "interconnects and queues. execute also runs one real workload.\n"
        << "transfer performs a measured, verified host-memory transfer over a\n"
        << "compiled interconnect; it never assumes an instantaneous link.\n"
        << "A CPU-backed software GPU is reported as software execution, not\n"
        << "physical GPU acceleration.\n\n"
        << "Profiles: general, inference, training, fine-tuning. Training and\n"
        << "fine-tuning are rejected until a real accelerator backend exists.\n";
    return true;
  }
  if (command == "evolve") {
    std::cout
        << "Usage: avant evolve [--workload ID] [--operation ID] [--dtype NAME]\n"
        << "                     [--matrix-size N] [--threads N] [--timeout-ms N]\n"
        << "                     [--max-candidates N] [--thread-options LIST]\n"
        << "                     [--unit-options LIST] [--queue-depths LIST]\n"
        << "                     [--no-parallel] [--no-software-gpu]\n"
        << "                     [--no-wide] [--no-hierarchical] [--json]\n\n"
        << "Generate a bounded architecture space, construct each candidate with\n"
        << "the artificial hardware construction engine, execute real local\n"
        << "workloads, and select the fastest measured candidate. This command is\n"
        << "experimental: it is a deterministic rule-based mutation search, not\n"
        << "an autotuner, and it never reports software GPU execution as\n"
        << "physical GPU acceleration.\n\n"
        << "Search options accept comma-separated positive integers, for example\n"
        << "--thread-options 1,2,4 --unit-options 1,2 --queue-depths 1,4,8.\n"
        << "The recommendation is not applied; construction and deployment need\n"
        << "explicit user approval.\n\n"
        << "Workload labels: general, inference, training, fine-tuning,\n"
        << "attention, memory-intensive. Every operation in the compute catalog\n"
        << "executes with its advertised dtypes on CPU. matmul with uint64 keeps\n"
        << "the deterministic legacy cpu-matmul path; other combinations use the\n"
        << "cpu-kernel tensor path. Training and fine-tuning candidates remain\n"
        << "CPU-backed and are not accelerator evidence.\n";
    return true;
  }
  if (command == "plan") {
    std::cout
        << "Usage: avant plan --cpu-cores N (--ram-gb N | --ram-mb N)\n"
        << "                    [--workload ID] [--operation ID] [--framework ID]\n"
        << "                    [--gpu-count N] [(--vram-gb N | --vram-mb N)] [--json]\n"
        << "       avant plan --request FILE|- [--json]\n"
        << "       avant plan --request=FILE [--json]\n\n"
        << "Evaluate a workload and resource request against a measured host\n"
        << "snapshot. A plan is advisory: it creates no reservation. Supported\n"
        << "workloads are cpu-matmul and cpu-tensor; the supported framework is\n"
        << "native-cli. Use 'hardware operations' to list executable operations.\n"
        << "GPU requests are infeasible until a real accelerator backend exists.\n\n"
        << "Exit code 0 means feasible, 2 means infeasible.\n";
    return true;
  }
  if (command == "run") {
    std::cout << "Usage: avant run [--workload cpu-matmul] [--matrix-size N]\n"
              << "                  [--threads N] [--ram-mb N]\n"
              << "                  [--timeout-ms N] [--json]\n\n"
              << "Execute a real CPU workload and emit a measured report. The only\n"
              << "implemented workload is deterministic cpu-matmul. A timeout\n"
              << "cooperatively stops workers and still emits a report.\n";
    return true;
  }
  if (command == "completion") {
    std::cout << "Usage: avant completion <bash|zsh|fish>\n\n"
              << "Print a shell completion script to stdout.\n";
    return true;
  }
  if (command == "version") {
    std::cout << "Usage: avant version [--json]\n\n"
              << "Print the AvanT framework version.\n";
    return true;
  }
  if (command == "help") {
    print_root_help();
    return true;
  }
  return false;
}

void print_version(const GlobalOptions& global) {
  if (global.json) {
    std::cout << "{\"schema\":\"" << kVersionSchema << "\",\"version\":\""
              << avant::kVersion << "\"}\n";
  } else {
    std::cout << "AvanT " << avant::kVersion << "\n";
  }
}

std::string json_escape(std::string_view text) {
  return avant::json::escape(text);
}

int fail(std::string_view command, std::string_view code,
         const std::string& message, const GlobalOptions& global,
         int exit_code) {
  if (global.json) {
    std::cerr << "{\"schema\":\"" << kErrorSchema << "\",\"command\":\""
              << json_escape(command) << "\",\"code\":\"" << json_escape(code)
              << "\",\"message\":\"" << json_escape(message) << "\"}\n";
  } else {
    const Style style = make_style(global);
    std::cerr << style.paint("1;31", "error:") << " " << message << "\n";
    if (code == "usage") {
      const std::string target =
          command.empty() ? "" : " " + std::string(command);
      std::cerr << style.dim("hint: run 'avant help" + target +
                             "' for usage.")
                << "\n";
    }
  }
  return exit_code;
}

bool parse_format(std::string_view value, bool& json) {
  if (value == "json") {
    json = true;
    return true;
  }
  if (value == "text") {
    json = false;
    return true;
  }
  return false;
}

bool parse_invocation(int argc, char** argv, Invocation& invocation,
                      std::string& error) {
  for (int index = 1; index < argc; ++index) {
    const std::string_view arg(argv[index]);
    if (arg == "--json") {
      invocation.global.json = true;
      continue;
    }
    if (arg == "--no-color") {
      invocation.global.no_color = true;
      continue;
    }
    if (arg == "--logo") {
      invocation.global.logo = true;
      continue;
    }
    if (arg == "--format") {
      if (index + 1 >= argc) {
        error = "--format requires text or json";
        return false;
      }
      if (!parse_format(argv[++index], invocation.global.json)) {
        error = "unsupported format; expected text or json";
        return false;
      }
      continue;
    }
    if (arg.starts_with("--format=")) {
      if (!parse_format(arg.substr(9), invocation.global.json)) {
        error = "unsupported format; expected text or json";
        return false;
      }
      continue;
    }
    if (arg == "--help" || arg == "-h") {
      invocation.global.help = true;
      continue;
    }
    if (arg == "--version" || arg == "-V") {
      invocation.global.version = true;
      continue;
    }
    if (invocation.command.empty()) {
      invocation.command = std::string(arg);
    } else {
      invocation.args.push_back(arg);
    }
  }
  return true;
}

bool parse_uint(std::string_view text, std::uint64_t& value) {
  if (text.empty()) {
    return false;
  }
  const char* begin = text.data();
  const char* end = text.data() + text.size();
  const auto result = std::from_chars(begin, end, value);
  return result.ec == std::errc{} && result.ptr == end;
}

bool parse_uint_list(std::string_view text, std::vector<unsigned>& values,
                     unsigned maximum) {
  values.clear();
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t comma = text.find(',', start);
    const std::string_view item =
        text.substr(start, comma == std::string_view::npos
                               ? text.size() - start
                               : comma - start);
    if (item.empty()) {
      return false;
    }
    std::uint64_t parsed = 0;
    if (!parse_uint(item, parsed) || parsed == 0 || parsed > maximum) {
      return false;
    }
    values.push_back(static_cast<unsigned>(parsed));
    if (comma == std::string_view::npos) {
      break;
    }
    start = comma + 1;
  }
  return !values.empty();
}

bool read_text_input(std::string_view path, std::string& contents,
                     std::string& error) {
  if (path == "-") {
    std::ostringstream input;
    input << std::cin.rdbuf();
    contents = input.str();
    return true;
  }
  std::ifstream file{std::string(path)};
  if (!file) {
    error = "cannot read file: " + std::string(path);
    return false;
  }
  std::ostringstream input;
  input << file.rdbuf();
  contents = input.str();
  return true;
}

std::string format_units(double units) {
  std::ostringstream out;
  if (units == static_cast<double>(static_cast<std::int64_t>(units))) {
    out << static_cast<std::int64_t>(units);
  } else {
    out << std::fixed << std::setprecision(2) << units;
  }
  return out.str();
}

std::string human_bytes(std::uint64_t bytes) {
  constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
  constexpr double kMiB = 1024.0 * 1024.0;
  std::ostringstream out;
  out << std::fixed << std::setprecision(1);
  if (bytes < 1024) {
    out << bytes << " B";
  } else if (bytes >= static_cast<std::uint64_t>(kGiB)) {
    out << static_cast<double>(bytes) / kGiB << " GiB";
  } else if (bytes >= static_cast<std::uint64_t>(kMiB)) {
    out << static_cast<double>(bytes) / kMiB << " MiB";
  } else {
    out << static_cast<double>(bytes) / 1024.0 << " KiB";
  }
  return out.str();
}

void print_table(const std::vector<std::string>& headers,
                 const std::vector<std::vector<std::string>>& rows,
                 const Style& style) {
  std::vector<std::size_t> widths(headers.size(), 0);
  for (std::size_t column = 0; column < headers.size(); ++column) {
    widths[column] = headers[column].size();
  }
  for (const auto& row : rows) {
    for (std::size_t column = 0; column < row.size() && column < widths.size();
         ++column) {
      widths[column] = std::max(widths[column], row[column].size());
    }
  }
  const auto print_row = [&widths, &style](
                             const std::vector<std::string>& row,
                             bool header) {
    for (std::size_t column = 0; column < widths.size(); ++column) {
      const std::string value = column < row.size() ? row[column] : "";
      const std::string rendered =
          header ? style.bold(value)
                 : (Style::is_status(value) ? style.status(value) : value);
      std::cout << rendered;
      const std::size_t padding = widths[column] - value.size();
      if (column + 1 < widths.size()) {
        std::cout << std::string(padding, ' ') << "  ";
      }
    }
    std::cout << "\n";
  };
  print_row(headers, true);
  for (const auto& row : rows) {
    print_row(row, false);
  }
}

void print_kv(const std::vector<std::pair<std::string, std::string>>& pairs,
              const Style& style) {
  std::size_t width = 0;
  for (const auto& [key, value] : pairs) {
    (void)value;
    width = std::max(width, key.size());
  }
  for (const auto& [key, value] : pairs) {
    std::cout << style.dim(key + std::string(width - key.size(), ' ')) << "  "
              << value << "\n";
  }
}

void print_doctor(const avant::CapabilityReport& report, const Style& style) {
  std::cout << style.title("AvanT " + std::string(avant::kVersion) +
                           " capability report")
            << "\n";
  print_kv({{"Host", report.os + "/" + report.architecture},
            {"CPU", std::to_string(report.cpu.logical_cores) + " logical cores"},
            {"Host RAM", human_bytes(report.cpu.host_memory.total_bytes) +
                             " total, " +
                             human_bytes(report.cpu.host_memory.available_bytes) +
                             " available"}},
           style);
  std::cout << "\n" << style.bold("Backends") << "\n";
  std::vector<std::vector<std::string>> rows;
  for (const auto& backend : report.backends) {
    rows.push_back({backend.id, backend.available ? "available" : "unavailable",
                    backend.detail});
  }
  print_table({"BACKEND", "STATUS", "DETAIL"}, rows, style);
  std::cout << "\n" << style.bold("Limitations") << "\n";
  for (const auto& limitation : report.limitations) {
    std::cout << "  " << style.dim("-") << " " << limitation << "\n";
  }
}

void print_fabric(const avant::FabricReport& report, const Style& style) {
  std::cout << style.title("AvanT " + std::string(avant::kVersion) +
                           " artificial compute fabric")
            << "\n";
  std::vector<std::pair<std::string, std::string>> identity = {
      {"Host", report.os + "/" + report.architecture}};
  if (!report.definition_schema.empty()) {
    identity.emplace_back("Definition", report.definition_schema);
  }
  print_kv(identity, style);
  std::cout << "\n" << style.bold("Compute pools") << "\n";
  std::vector<std::vector<std::string>> compute_rows;
  for (const auto& pool : report.compute_pools) {
    compute_rows.push_back(
        {pool.id, pool.kind, pool.unit,
         pool.source.empty() ? "-" : pool.source,
         pool.parent_id.empty() ? "-" : pool.parent_id,
         pool.available ? "available" : "unavailable",
         std::to_string(pool.available_units) + " / " +
             std::to_string(pool.total_units),
         pool.declared_units == 0 ? "-" : std::to_string(pool.declared_units),
         pool.backend.empty() ? "-" : pool.backend});
  }
  print_table({"POOL", "KIND", "UNIT", "SOURCE", "PARENT", "STATUS",
               "AVAILABLE", "DECLARED", "BACKEND"},
              compute_rows, style);
  std::cout << "\n" << style.bold("Memory pools") << "\n";
  std::vector<std::vector<std::string>> memory_rows;
  for (const auto& pool : report.memory_pools) {
    memory_rows.push_back(
        {pool.id, pool.domain, pool.source.empty() ? "-" : pool.source,
         pool.parent_id.empty() ? "-" : pool.parent_id,
         pool.available ? "available" : "unavailable",
         human_bytes(pool.available_bytes) + " / " +
             human_bytes(pool.total_bytes),
         pool.declared_bytes == 0 ? "-" : human_bytes(pool.declared_bytes),
         pool.virtualized ? "yes" : "no"});
  }
  print_table({"POOL", "DOMAIN", "SOURCE", "PARENT", "STATUS", "AVAILABLE",
               "DECLARED", "VIRTUAL"},
              memory_rows, style);
  std::cout << "\n" << style.bold("Framework adapters") << "\n";
  std::vector<std::vector<std::string>> adapter_rows;
  for (const auto& adapter : report.framework_adapters) {
    adapter_rows.push_back({adapter.id, adapter.status, adapter.detail});
  }
  print_table({"ADAPTER", "STATUS", "DETAIL"}, adapter_rows, style);
  std::cout << "\n" << style.bold("Boundaries") << "\n";
  print_kv({{"Distributed", report.distributed_execution ? "on" : "off"},
            {"Reservations", report.reservations ? "on" : "off"},
            {"Cancellation", report.cancellation ? "on" : "off"}},
           style);
  for (const auto& limitation : report.limitations) {
    std::cout << "  " << style.dim("-") << " " << limitation << "\n";
  }
}

void print_hardware(const avant::DeviceReport& report, const Style& style) {
  std::cout << style.title("AvanT " + std::string(avant::kVersion) +
                           " artificial hardware")
            << "\n";
  print_kv({{"Host", report.os + "/" + report.architecture},
            {"Devices", std::to_string(report.devices.size())},
            {"Operations", std::to_string(report.operations.size())}},
           style);
  std::cout << "\n" << style.bold("Devices") << "\n";
  std::vector<std::vector<std::string>> device_rows;
  for (const auto& device : report.devices) {
    device_rows.push_back(
        {device.id, device.type, device.provenance,
         avant::device_state_name(device.state),
         device.executable ? "yes" : "no",
         device.backend.empty() ? "-" : device.backend,
         format_units(device.logical_units) + " " + device.unit,
         device.available_memory_bytes == 0
             ? "-"
             : human_bytes(device.available_memory_bytes),
         std::to_string(device.operations.size())});
  }
  print_table({"DEVICE", "TYPE", "PROVENANCE", "STATE", "EXEC", "BACKEND",
               "LOGICAL", "MEMORY", "OPS"},
              device_rows, style);
  std::cout << "\n" << style.bold("Memory domains") << "\n";
  std::vector<std::vector<std::string>> memory_rows;
  for (const auto& memory : report.memory_domains) {
    memory_rows.push_back(
        {memory.domain, memory.available ? "available" : "unavailable",
         memory.local ? "local" : "remote",
         memory.total_bytes == 0 ? "-" : human_bytes(memory.total_bytes),
         memory.allocator.empty() ? "-" : memory.allocator,
         memory.device_id.empty() ? "-" : memory.device_id});
  }
  print_table({"DOMAIN", "STATUS", "LOCALITY", "TOTAL", "ALLOCATOR", "DEVICE"},
              memory_rows, style);
  std::cout << "\n" << style.bold("Backends") << "\n";
  std::vector<std::vector<std::string>> backend_rows;
  for (const auto& backend : report.backends) {
    std::string operations;
    for (const auto& operation : backend.operations) {
      if (!operations.empty()) {
        operations += ",";
      }
      operations += operation;
    }
    backend_rows.push_back({backend.id, backend.status,
                            operations.empty() ? "-" : operations,
                            backend.detail});
  }
  print_table({"BACKEND", "STATUS", "OPS", "DETAIL"}, backend_rows, style);
  std::cout << "\n" << style.bold("Operations") << "\n";
  std::vector<std::vector<std::string>> operation_rows;
  for (const auto& operation : report.operations) {
    std::string dtypes;
    for (const auto& dtype : operation.dtypes) {
      if (!dtypes.empty()) {
        dtypes += ",";
      }
      dtypes += dtype;
    }
    operation_rows.push_back(
        {operation.id, operation.category, operation.status,
         dtypes.empty() ? "-" : dtypes,
         operation.backend.empty() ? "-" : operation.backend});
  }
  print_table({"OPERATION", "CATEGORY", "STATUS", "DTYPES", "BACKEND"},
              operation_rows, style);
  std::cout << "\n" << style.bold("Limitations") << "\n";
  for (const auto& limitation : report.limitations) {
    std::cout << "  " << style.dim("-") << " " << limitation << "\n";
  }
}

void print_profiles(const avant::HardwareProfileReport& report,
                    const Style& style) {
  std::cout << style.title("AvanT hardware profiles") << "\n";
  std::vector<std::vector<std::string>> rows;
  for (const auto& profile : report.profiles) {
    const auto& requirements = profile.requirements;
    std::string operations;
    for (const auto& operation : requirements.operations) {
      if (!operations.empty()) {
        operations += ",";
      }
      operations += operation;
    }
    rows.push_back({profile.id, profile.category,
                    std::to_string(requirements.cpu_cores),
                    requirements.ram_bytes == 0
                        ? "-"
                        : human_bytes(requirements.ram_bytes),
                    std::to_string(requirements.gpu_count),
                    requirements.vram_bytes == 0
                        ? "-"
                        : human_bytes(requirements.vram_bytes),
                    operations,
                    requirements.accelerator_required ? "required"
                                                      : "not required"});
  }
  print_table({"PROFILE", "CATEGORY", "CPU", "RAM", "GPU", "VRAM", "OPS",
               "ACCELERATOR"},
              rows, style);
  std::cout << "\n" << style.bold("Limitations") << "\n";
  for (const auto& limitation : report.limitations) {
    std::cout << "  " << style.dim("-") << " " << limitation << "\n";
  }
}

void print_build(const avant::HardwareBuildResult& result, const Style& style) {
  std::cout << style.title("Artificial hardware build") << "\n";
  std::vector<std::pair<std::string, std::string>> fields = {
      {"Result", style.status(result.feasible ? "feasible" : "infeasible")},
      {"Profile", result.profile_id},
      {"Category", result.profile_category},
      {"Selected", result.selected_device.empty() ? "-" : result.selected_device},
      {"Backend",
       result.selected_backend.empty() ? "-" : result.selected_backend},
  };
  print_kv(fields, style);
  std::cout << "\n" << style.bold("Reasons") << "\n";
  for (const auto& reason : result.reasons) {
    std::cout << "  " << style.dim("-") << " " << reason << "\n";
  }
  if (!result.warnings.empty()) {
    std::cout << "\n" << style.bold("Warnings") << "\n";
    for (const auto& warning : result.warnings) {
      std::cout << "  " << style.dim("-") << " " << warning << "\n";
    }
  }
}

void print_compiled(const avant::CompiledDevice& device, const Style& style) {
  std::cout << style.title("Artificial hardware construction") << "\n";
  print_kv({{"Device", device.id},
            {"Kind", device.kind},
            {"Provenance", device.provenance},
            {"Workload", device.workload},
            {"Backend", device.backend},
            {"Execution", device.execution_class},
            {"Result", style.status(device.executable ? "executable"
                                                      : "rejected")},
            {"State", avant::device_state_name(device.state)},
            {"Workers", std::to_string(device.worker_threads)},
            {"Scheduling", device.scheduling_policy},
            {"Isolation", device.isolation}},
           style);
  std::cout << "\n" << style.bold("Processing units") << "\n";
  std::vector<std::vector<std::string>> unit_rows;
  for (const auto& unit : device.processing_units) {
    std::string operations;
    for (const auto& operation : unit.operations) {
      if (!operations.empty()) {
        operations += ",";
      }
      operations += operation;
    }
    std::string dtypes;
    for (const auto& dtype : unit.dtypes) {
      if (!dtypes.empty()) {
        dtypes += ",";
      }
      dtypes += dtype;
    }
    unit_rows.push_back(
        {unit.id, avant::processing_unit_kind_name(unit.kind),
         std::to_string(unit.count), std::to_string(unit.threads), operations,
         dtypes, unit.backend.empty() ? "-" : unit.backend,
         unit.executable ? "yes" : "no"});
  }
  print_table({"UNIT", "KIND", "COUNT", "THREADS", "OPS", "DTYPES", "BACKEND",
               "EXEC"},
              unit_rows, style);
  std::cout << "\n" << style.bold("Memory spaces") << "\n";
  std::vector<std::vector<std::string>> memory_rows;
  for (const auto& memory : device.memory_spaces) {
    memory_rows.push_back(
        {memory.id, memory.domain, human_bytes(memory.bytes),
         memory.local ? "local" : "remote",
         memory.available ? "available" : "unavailable",
         memory.allocator.empty() ? "-" : memory.allocator});
  }
  print_table({"SPACE", "DOMAIN", "LIMIT", "LOCALITY", "STATUS", "ALLOCATOR"},
              memory_rows, style);
  std::cout << "\n" << style.bold("Interconnects") << "\n";
  std::vector<std::vector<std::string>> link_rows;
  for (const auto& link : device.interconnects) {
    link_rows.push_back({link.id, link.from, link.to,
                         link.mechanism + "/" + link.synchronization,
                         link.local ? "local" : "remote",
                         link.supported ? "yes" : "no", link.detail});
  }
  print_table({"LINK", "FROM", "TO", "MECHANISM", "LOCALITY", "SUPPORTED",
               "DETAIL"},
              link_rows, style);
  std::cout << "\n" << style.bold("Execution queues") << "\n";
  std::vector<std::vector<std::string>> queue_rows;
  for (const auto& queue : device.queues) {
    queue_rows.push_back({queue.id, std::to_string(queue.depth), queue.policy,
                          queue.available ? "available" : "unavailable",
                          queue.detail});
  }
  print_table({"QUEUE", "DEPTH", "POLICY", "STATUS", "DETAIL"}, queue_rows,
              style);
  std::cout << "\n" << style.bold("Reasons") << "\n";
  for (const auto& reason : device.reasons) {
    std::cout << "  " << style.dim("-") << " " << reason << "\n";
  }
  if (!device.warnings.empty()) {
    std::cout << "\n" << style.bold("Warnings") << "\n";
    for (const auto& warning : device.warnings) {
      std::cout << "  " << style.dim("-") << " " << warning << "\n";
    }
  }
  if (!device.limitations.empty()) {
    std::cout << "\n" << style.bold("Limitations") << "\n";
    for (const auto& limitation : device.limitations) {
      std::cout << "  " << style.dim("-") << " " << limitation << "\n";
    }
  }
}

void print_execution(const avant::ExecutionReport& report,
                     const Style& style) {
  std::ostringstream utilization;
  utilization << std::fixed << std::setprecision(1)
              << report.thread_utilization_percent << "%";
  std::cout << style.title("Execution report") << "\n";
  std::vector<std::pair<std::string, std::string>> fields = {
      {"Result", style.status(report.succeeded ? "succeeded" : "failed")},
      {"Workload", std::string(report.workload)},
      {"Device", report.device_id.empty() ? "-" : report.device_id},
      {"Kind", report.device_kind.empty() ? "-" : report.device_kind},
      {"Backend", report.backend.empty() ? "-" : report.backend},
      {"Execution", report.execution_class.empty() ? "-" : report.execution_class},
      {"Matrix", std::to_string(report.matrix_size) + " x " +
                     std::to_string(report.matrix_size)},
      {"Threads", std::to_string(report.requested_threads) + " of " +
                      std::to_string(report.logical_cores) + " logical cores"},
      {"Working set", human_bytes(report.working_set_bytes) + " (estimated)"},
      {"Checksum", std::to_string(report.checksum)},
      {"Wall", std::to_string(report.wall_time_us) + " us"},
      {"CPU", std::to_string(report.cpu_time_us) + " us"},
      {"Utilization", utilization.str()},
  };
  if (!report.processing_unit.empty()) {
    fields.emplace_back("Unit", report.processing_unit);
  }
  if (!report.queue_id.empty()) {
    fields.emplace_back("Queue", report.queue_id);
  }
  if (!report.memory_space.empty()) {
    fields.emplace_back("Memory", report.memory_space);
  }
  if (report.software_emulation) {
    fields.emplace_back("Acceleration", "software CPU emulation");
  }
  if (report.peak_rss_bytes != 0) {
    fields.emplace_back("Peak RSS", human_bytes(report.peak_rss_bytes));
  }
  print_kv(fields, style);
  std::cout << "\n" << style.bold("Reasons") << "\n";
  for (const auto& reason : report.reasons) {
    std::cout << "  " << style.dim("-") << " " << reason << "\n";
  }
  if (!report.warnings.empty()) {
    std::cout << "\n" << style.bold("Warnings") << "\n";
    for (const auto& warning : report.warnings) {
      std::cout << "  " << style.dim("-") << " " << warning << "\n";
    }
  }
}

void print_workload_execution(const avant::compute::GraphExecutionReport& report,
                              const Style& style) {
  std::cout << style.title("Workload execution") << "\n";
  std::vector<std::pair<std::string, std::string>> fields = {
      {"Result", style.status(report.succeeded ? "succeeded" : "failed")},
      {"Workload", report.workload.empty() ? "-" : report.workload},
      {"Device", report.device_id.empty() ? "-" : report.device_id},
      {"Kind", report.device_kind.empty() ? "-" : report.device_kind},
      {"Backend", report.backend.empty() ? "-" : report.backend},
      {"Execution", report.execution_class.empty() ? "-" : report.execution_class},
      {"Queue", report.queue_id.empty() ? "-" : report.queue_id},
      {"Memory", report.memory_space.empty() ? "-" : report.memory_space},
      {"Threads", std::to_string(report.threads)},
      {"Nodes", std::to_string(report.node_count)},
      {"Wall", std::to_string(report.wall_time_us) + " us"},
      {"CPU", std::to_string(report.cpu_time_us) + " us"},
      {"Memory peak", human_bytes(report.memory_peak_bytes)},
  };
  if (report.software_emulation) {
    fields.emplace_back("Acceleration", "software CPU emulation");
  }
  print_kv(fields, style);
  std::cout << "\n" << style.bold("Graph nodes") << "\n";
  std::vector<std::vector<std::string>> node_rows;
  for (const auto& node : report.nodes) {
    std::string shape;
    for (const auto dimension : node.shape) {
      if (!shape.empty()) {
        shape += "x";
      }
      shape += std::to_string(dimension);
    }
    node_rows.push_back({node.id, node.operation, node.unit, node.backend,
                         node.dtype, shape.empty() ? "-" : shape,
                         std::to_string(node.wall_time_us) + " us",
                         std::to_string(node.checksum),
                         node.succeeded ? "yes" : "no"});
  }
  print_table({"NODE", "OPERATION", "UNIT", "BACKEND", "DTYPE", "SHAPE",
               "WALL", "CHECKSUM", "OK"},
              node_rows, style);
  std::cout << "\n" << style.bold("Outputs") << "\n";
  std::vector<std::vector<std::string>> output_rows;
  for (const auto& output : report.outputs) {
    std::string shape;
    for (const auto dimension : output.shape) {
      if (!shape.empty()) {
        shape += "x";
      }
      shape += std::to_string(dimension);
    }
    output_rows.push_back({output.id, output.dtype,
                           shape.empty() ? "-" : shape,
                           human_bytes(output.bytes),
                           std::to_string(output.checksum)});
  }
  print_table({"OUTPUT", "DTYPE", "SHAPE", "BYTES", "CHECKSUM"}, output_rows,
              style);
  for (const auto& output : report.outputs) {
    if (output.values.empty()) {
      continue;
    }
    std::cout << "  " << style.bold(output.id) << " values: [";
    for (std::size_t index = 0; index < output.values.size(); ++index) {
      if (index != 0) {
        std::cout << ", ";
      }
      std::cout << output.values[index];
    }
    std::cout << "]";
    if (output.values_truncated) {
      std::cout << " ...";
    }
    std::cout << "\n";
  }
  std::cout << "\n" << style.bold("Reasons") << "\n";
  for (const auto& reason : report.reasons) {
    std::cout << "  " << style.dim("-") << " " << reason << "\n";
  }
  if (!report.warnings.empty()) {
    std::cout << "\n" << style.bold("Warnings") << "\n";
    for (const auto& warning : report.warnings) {
      std::cout << "  " << style.dim("-") << " " << warning << "\n";
    }
  }
}

void print_plan(const avant::ResourceRequest& request,
                const avant::PlanDecision& decision, const Style& style) {
  std::ostringstream request_text;
  request_text << request.cpu_cores << " CPU cores, "
               << human_bytes(request.ram_bytes) << " RAM";
  if (request.gpu_count > 0 || request.vram_bytes > 0) {
    request_text << ", " << request.gpu_count << " GPU(s), "
                 << human_bytes(request.vram_bytes) << " VRAM";
  }
  std::cout << style.title("Plan decision") << "\n";
  std::vector<std::pair<std::string, std::string>> fields = {
      {"Result", style.status(decision.feasible ? "feasible" : "infeasible")},
      {"Workload", request.workload},
      {"Operation", request.operation},
      {"Framework", request.framework},
      {"Request", request_text.str()},
  };
  if (!decision.selected_device.empty()) {
    fields.emplace_back("Selected", decision.selected_device);
  }
  if (!decision.selected_backend.empty()) {
    fields.emplace_back("Backend", decision.selected_backend);
  }
  print_kv(fields, style);
  std::cout << "\n" << style.bold("Reasons") << "\n";
  for (const auto& reason : decision.reasons) {
    std::cout << "  " << style.dim("-") << " " << reason << "\n";
  }
  if (!decision.warnings.empty()) {
    std::cout << "\n" << style.bold("Warnings") << "\n";
    for (const auto& warning : decision.warnings) {
      std::cout << "  " << style.dim("-") << " " << warning << "\n";
    }
  }
}

void print_completion(std::string_view shell) {
  if (shell == "bash") {
    std::cout << R"(# bash completion for avant
_avant() {
  local cur prev
  COMPREPLY=()
  cur="${COMP_WORDS[COMP_CWORD]}"
  prev="${COMP_WORDS[COMP_CWORD-1]}"
  if [[ ${COMP_CWORD} -eq 1 ]]; then
    COMPREPLY=( $(compgen -W "doctor fabric hardware evolve plan run completion help version" -- "${cur}") )
    return 0
  fi
  case "${prev}" in
    --format) COMPREPLY=( $(compgen -W "text json" -- "${cur}") ); return 0 ;;
    --logo) COMPREPLY=(); return 0 ;;
    --workload) COMPREPLY=( $(compgen -W "cpu-matmul cpu-tensor" -- "${cur}") ); return 0 ;;
    --operation) COMPREPLY=( $(compgen -W "matmul add subtract multiply divide relu sigmoid tanh gelu softmax reduce_sum reduce_mean reduce_max layer_norm transpose reshape scale vector_add vector_scale attention" -- "${cur}") ); return 0 ;;
    --profile) COMPREPLY=( $(compgen -W "general inference training fine-tuning" -- "${cur}") ); return 0 ;;
    --profile-file) COMPREPLY=( $(compgen -f -- "${cur}") ); return 0 ;;
    --dtype) COMPREPLY=( $(compgen -W "f32 f64 i64 u64 float32 float64 int64 uint64" -- "${cur}") ); return 0 ;;
    --framework) COMPREPLY=( $(compgen -W "native-cli" -- "${cur}") ); return 0 ;;
    --spec) COMPREPLY=( $(compgen -f -- "${cur}") ); return 0 ;;
  esac
  COMPREPLY=( $(compgen -W "--json --format --no-color --logo --help --version --request --timeout-ms --matrix-size --threads --ram-mb --cpu-cores --ram-gb --gpu-count --vram-gb --vram-mb --workload --operation --profile --profile-file --dtype --framework --queue --memory-space --from --to --bytes --max-candidates --thread-options --unit-options --queue-depths --no-parallel --no-software-gpu --no-wide --no-hierarchical" -- "${cur}") )
}
complete -F _avant avant
)";
    return;
  }
  if (shell == "zsh") {
    std::cout << R"(#compdef avant
_avant() {
  _arguments -C \
    '1:command:(doctor fabric hardware evolve plan run completion help version)' \
    '*::arg:->args'
  case $state in
    args)
      case $words[2] in
        completion) _values 'shell' bash zsh fish ;;
        plan) _arguments '--workload=[workload]' '--operation=[operation]' '--framework=[framework]' '--cpu-cores=[CPU cores]' '--ram-gb=[RAM GiB]' '--ram-mb=[RAM MiB]' '--gpu-count=[GPU count]' '--vram-gb=[VRAM GiB]' '--vram-mb=[VRAM MiB]' '--request=[request JSON]' '--json[emit JSON]' '--no-color[accepted; output is monochrome]' ;;
        fabric) _arguments 'create[create artificial hardware]' '--spec=[hardware definition]' '--json[emit JSON]' '--no-color[accepted; output is monochrome]' ;;
        evolve) _arguments '--workload=[workload class]' '--operation=[operation]' '--dtype=[dtype]' '--matrix-size=[matrix size]' '--threads=[target threads]' '--timeout-ms=[timeout]' '--max-candidates=[candidate limit]' '--thread-options=[comma-separated threads]' '--unit-options=[comma-separated units]' '--queue-depths=[comma-separated depths]' '--no-parallel[exclude parallel candidates]' '--no-software-gpu[exclude software GPU candidates]' '--no-wide[exclude wide composition]' '--no-hierarchical[exclude hierarchy probe]' '--json[emit JSON]' '--no-color[accepted; output is monochrome]' ;;
        hardware) _arguments 'profiles[list hardware profiles]' 'operations[list CPU tensor operations]' 'components[list processing-unit kinds]' 'construct[compile an architecture]' 'compile[compile an architecture]' 'execute[construct and execute]' 'transfer[measure a memory transfer]' 'build[validate a hardware profile]' '--spec=[hardware definition]' '--profile=[profile]' '--profile-file=[profile JSON]' '--cpu-cores=[CPU cores]' '--ram-gb=[RAM GiB]' '--ram-mb=[RAM MiB]' '--gpu-count=[GPU count]' '--vram-gb=[VRAM GiB]' '--vram-mb=[VRAM MiB]' '--operation=[operation]' '--dtype=[dtype]' '--queue=[queue id]' '--workload=[workload document]' '--memory-space=[memory space id]' '--from=[source space]' '--to=[destination space]' '--bytes=[transfer bytes]' '--json[emit JSON]' '--no-color[accepted; output is monochrome]' ;;
        run) _arguments '--workload=[workload]' '--matrix-size=[matrix size]' '--threads=[threads]' '--ram-mb=[RAM MiB]' '--timeout-ms=[timeout]' '--json[emit JSON]' '--no-color[accepted; output is monochrome]' ;;
        *) _arguments '--json[emit JSON]' '--format=[text or json]' '--no-color[accepted; output is monochrome]' '--logo[print ASCII logo]' ;;
      esac
      ;;
  esac
}
_avant "$@"
)";
    return;
  }
  if (shell == "fish") {
    std::cout << R"(# fish completion for avant
complete -c avant -f
complete -c avant -n '__fish_use_subcommand' -a 'doctor fabric hardware evolve plan run completion help version'
complete -c avant -l json -d 'Emit JSON'
complete -c avant -l format -r -a 'text json' -d 'Output format'
complete -c avant -l no-color -d 'Accepted; output is monochrome'
complete -c avant -l logo -d 'Print ASCII logo'
complete -c avant -l help -s h -d 'Show help'
complete -c avant -l version -s V -d 'Show version'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l workload -r -a 'general inference training fine-tuning attention memory-intensive' -d 'Workload class'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l operation -r -d 'AI operation'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l dtype -r -d 'Data type'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l matrix-size -r -d 'Matrix size'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l threads -r -d 'Target threads'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l timeout-ms -r -d 'Timeout milliseconds'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l max-candidates -r -d 'Candidate limit'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l thread-options -r -d 'Comma-separated thread options'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l unit-options -r -d 'Comma-separated unit counts'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l queue-depths -r -d 'Comma-separated queue depths'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l no-parallel -d 'Exclude parallel candidates'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l no-software-gpu -d 'Exclude software GPU candidates'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l no-wide -d 'Exclude wide composition'
complete -c avant -n '__fish_seen_subcommand_from evolve' -l no-hierarchical -d 'Exclude hierarchy probe'
complete -c avant -n '__fish_seen_subcommand_from plan' -l workload -r -a 'cpu-matmul cpu-tensor' -d 'Workload'
complete -c avant -n '__fish_seen_subcommand_from plan' -l framework -r -a 'native-cli' -d 'Framework'
complete -c avant -n '__fish_seen_subcommand_from plan' -l cpu-cores -r -d 'CPU cores'
complete -c avant -n '__fish_seen_subcommand_from plan' -l ram-gb -r -d 'RAM GiB'
complete -c avant -n '__fish_seen_subcommand_from plan' -l ram-mb -r -d 'RAM MiB'
complete -c avant -n '__fish_seen_subcommand_from plan' -l gpu-count -r -d 'GPU count'
complete -c avant -n '__fish_seen_subcommand_from plan' -l vram-gb -r -d 'VRAM GiB'
complete -c avant -n '__fish_seen_subcommand_from plan' -l vram-mb -r -d 'VRAM MiB'
complete -c avant -n '__fish_seen_subcommand_from plan' -l request -r -d 'Request JSON'
complete -c avant -n '__fish_seen_subcommand_from fabric' -l spec -r -d 'Hardware definition'
complete -c avant -n '__fish_seen_subcommand_from hardware' -a 'profiles operations components construct compile execute transfer build' -d 'Hardware subcommand'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l spec -r -d 'Hardware definition'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l profile -r -a 'general inference training fine-tuning' -d 'Hardware profile'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l profile-file -r -d 'Profile JSON'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l operation -r -d 'AI operation'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l dtype -r -d 'Data type'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l queue -r -d 'Queue id'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l workload -r -d 'Workload JSON'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l memory-space -r -d 'Memory space id'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l from -r -d 'Source memory space'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l to -r -d 'Destination memory space'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l bytes -r -d 'Transfer size in bytes'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l matrix-size -r -d 'Matrix size'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l threads -r -d 'Threads'
complete -c avant -n '__fish_seen_subcommand_from hardware' -l timeout-ms -r -d 'Timeout milliseconds'
complete -c avant -n '__fish_seen_subcommand_from run' -l workload -r -a 'cpu-matmul' -d 'Workload'
complete -c avant -n '__fish_seen_subcommand_from run' -l timeout-ms -r -d 'Timeout milliseconds'
)";
    return;
  }
}

int command_doctor(const Invocation& invocation) {
  auto report = avant::discover_capabilities();
  if (!report.ok()) {
    return fail("doctor", "internal",
                "doctor failed: " + report.status().to_string(),
                invocation.global, kExitInternal);
  }
  if (invocation.global.json) {
    std::cout << avant::to_json(report.value()) << "\n";
  } else {
    print_doctor(report.value(), make_style(invocation.global));
  }
  return kExitOk;
}

int command_fabric(const Invocation& invocation) {
  const auto emit = [&invocation](
                        const avant::Result<avant::FabricReport>& report) {
    if (!report.ok()) {
      const auto code = report.status().code();
      if (code == avant::StatusCode::invalid_argument) {
        return fail("fabric", "usage",
                    "invalid hardware definition: " +
                        report.status().to_string(),
                    invocation.global, kExitUsage);
      }
      if (code == avant::StatusCode::resource_exhausted) {
        return fail("fabric", "infeasible",
                    "hardware definition exceeds measured capacity: " +
                        report.status().to_string(),
                    invocation.global, kExitInfeasible);
      }
      return fail("fabric", "internal",
                  "fabric failed: " + report.status().to_string(),
                  invocation.global, kExitInternal);
    }
    if (invocation.global.json) {
      std::cout << avant::to_json(report.value()) << "\n";
    } else {
      print_fabric(report.value(), make_style(invocation.global));
    }
    return kExitOk;
  };

  bool create = false;
  bool have_spec = false;
  std::string spec_path;
  for (std::size_t index = 0; index < invocation.args.size(); ++index) {
    const auto arg = invocation.args[index];
    if (arg == "create") {
      if (index != 0) {
        return fail("fabric", "usage",
                    "'create' must be the first fabric argument",
                    invocation.global, kExitUsage);
      }
      create = true;
      continue;
    }
    if (arg == "--spec" || arg.starts_with("--spec=")) {
      if (have_spec) {
        return fail("fabric", "usage",
                    "--spec may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (arg == "--spec") {
        if (index + 1 >= invocation.args.size()) {
          return fail("fabric", "usage", "missing value for --spec",
                      invocation.global, kExitUsage);
        }
        spec_path = std::string(invocation.args[++index]);
      } else {
        spec_path = std::string(arg.substr(7));
      }
      if (spec_path.empty()) {
        return fail("fabric", "usage", "--spec requires a file path",
                    invocation.global, kExitUsage);
      }
      have_spec = true;
      continue;
    }
    return fail("fabric", "usage",
                "unexpected fabric argument: " + std::string(arg),
                invocation.global, kExitUsage);
  }
  if (create && !have_spec) {
    return fail("fabric", "usage", "fabric create requires --spec FILE|-",
                invocation.global, kExitUsage);
  }

  if (!have_spec) {
    return emit(avant::discover_fabric());
  }
  std::string contents;
  std::string read_error;
  if (!read_text_input(spec_path, contents, read_error)) {
    return fail("fabric", "usage",
                "cannot read hardware definition: " + read_error,
                invocation.global, kExitUsage);
  }
  auto definition = avant::parse_hardware_definition(contents);
  if (!definition.ok()) {
    return fail("fabric", "usage",
                "invalid hardware definition: " +
                    definition.status().to_string(),
                invocation.global, kExitUsage);
  }
  return emit(avant::create_fabric(definition.value()));
}

void print_evolution(const avant::EvolutionReport& report, const Style& style) {
  std::cout << style.title("AvanT architectural evolution") << "\n";
  print_kv({{"Maturity", report.maturity},
            {"Workload", report.request.workload},
            {"Operation", report.request.operation},
            {"Dtype", report.request.dtype},
            {"Matrix", std::to_string(report.request.matrix_size) + " x " +
                           std::to_string(report.request.matrix_size)},
            {"Effective cores", format_units(report.analysis.effective_cores)},
            {"Effective memory", human_bytes(report.analysis.effective_memory_bytes)},
            {"Working set", human_bytes(report.analysis.working_set_bytes)},
            {"Reference", report.reference_candidate.empty()
                              ? "-"
                              : report.reference_candidate},
            {"Recommended", report.recommended_candidate.empty()
                                ? "none"
                                : report.recommended_candidate},
            {"Recommendation speedup",
             report.recommendation_speedup > 0.0
                 ? format_units(report.recommendation_speedup) + "x"
                 : "-"},
            {"Selected", report.selection.candidate.empty()
                             ? "none"
                             : report.selection.candidate},
            {"Applied", report.applied ? "yes" : "no (approval required)"}},
           style);
  std::cout << "\n" << style.bold("Workload analysis") << "\n";
  for (const auto& observation : report.analysis.observations) {
    std::cout << "  " << style.dim("-") << " " << observation << "\n";
  }

  std::cout << "\n" << style.bold("Candidate architectures") << "\n";
  const auto speedup_text = [](double speedup) {
    if (speedup <= 0.0) {
      return std::string("-");
    }
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << speedup << "x";
    return out.str();
  };
  std::vector<std::vector<std::string>> rows;
  for (const auto& candidate : report.candidates) {
    rows.push_back({candidate.id, candidate.strategy, candidate.mutation,
                    candidate.kind, candidate.executable ? "yes" : "no",
                    candidate.succeeded ? "yes" : "no",
                    candidate.wall_time_us == 0
                        ? "-"
                        : std::to_string(candidate.wall_time_us),
                    speedup_text(candidate.speedup_vs_reference)});
  }
  print_table({"ID", "STRATEGY", "MUTATION", "KIND", "EXEC", "RUN", "WALL_US",
               "SPEEDUP"},
              rows, style);
  if (!report.recommendation_reason.empty()) {
    std::cout << "\n" << report.recommendation_reason << "\n";
  }

  if (!report.bottlenecks.empty()) {
    std::cout << "\n" << style.bold("Bottlenecks") << "\n";
    for (const auto& bottleneck : report.bottlenecks) {
      std::cout << "  " << style.dim("-") << " " << style.bold(bottleneck.category)
                << ": " << bottleneck.detail << "\n";
      if (!bottleneck.evidence.empty()) {
        std::cout << "      " << style.dim(bottleneck.evidence) << "\n";
      }
    }
  }
  if (!report.recommendations.empty()) {
    std::cout << "\n" << style.bold("Recommendations") << "\n";
    for (const auto& recommendation : report.recommendations) {
      std::cout << "  " << style.dim("-") << " " << recommendation << "\n";
    }
  }
  if (!report.limitations.empty()) {
    std::cout << "\n" << style.bold("Limitations") << "\n";
    for (const auto& limitation : report.limitations) {
      std::cout << "  " << style.dim("-") << " " << limitation << "\n";
    }
  }
}

int command_evolve(const Invocation& invocation) {
  avant::EvolutionRequest request;
  bool have_workload = false;
  bool have_operation = false;
  bool have_dtype = false;
  bool have_matrix = false;
  bool have_threads = false;
  bool have_timeout = false;
  bool have_max_candidates = false;
  bool have_thread_options = false;
  bool have_unit_options = false;
  bool have_queue_depths = false;

  for (std::size_t index = 0; index < invocation.args.size(); ++index) {
    const auto arg = invocation.args[index];
    if (!arg.starts_with("--")) {
      return fail("evolve", "usage",
                  "unexpected evolve argument: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (arg == "--no-parallel") {
      request.search.include_parallel = false;
      continue;
    }
    if (arg == "--no-software-gpu") {
      request.search.include_software_gpu = false;
      continue;
    }
    if (arg == "--no-wide") {
      request.search.include_wide_composition = false;
      continue;
    }
    if (arg == "--no-hierarchical") {
      request.search.include_hierarchical_memory = false;
      continue;
    }
    if (arg != "--workload" && arg != "--operation" && arg != "--dtype" &&
        arg != "--matrix-size" && arg != "--threads" &&
        arg != "--timeout-ms" && arg != "--max-candidates" &&
        arg != "--thread-options" && arg != "--unit-options" &&
        arg != "--queue-depths") {
      return fail("evolve", "usage", "unknown evolve option: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (index + 1 >= invocation.args.size()) {
      return fail("evolve", "usage", "missing value for " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    const auto value_text = invocation.args[++index];
    if (value_text.empty()) {
      return fail("evolve", "usage",
                  std::string(arg) + " requires a non-empty value",
                  invocation.global, kExitUsage);
    }
    if (arg == "--workload") {
      if (have_workload) {
        return fail("evolve", "usage",
                    "--workload may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (value_text != "general" && value_text != "inference" &&
          value_text != "training" && value_text != "fine-tuning" &&
          value_text != "attention" && value_text != "memory-intensive") {
        return fail("evolve", "usage",
                    "unknown workload class: " + std::string(value_text),
                    invocation.global, kExitUsage);
      }
      request.workload = std::string(value_text);
      have_workload = true;
      continue;
    }
    if (arg == "--operation") {
      if (have_operation) {
        return fail("evolve", "usage",
                    "--operation may only be specified once", invocation.global,
                    kExitUsage);
      }
      request.operation = std::string(value_text);
      have_operation = true;
      continue;
    }
    if (arg == "--dtype") {
      if (have_dtype) {
        return fail("evolve", "usage",
                    "--dtype may only be specified once", invocation.global,
                    kExitUsage);
      }
      request.dtype = std::string(value_text);
      have_dtype = true;
      continue;
    }
    if (arg == "--thread-options" || arg == "--unit-options" ||
        arg == "--queue-depths") {
      bool* seen = arg == "--thread-options"
                       ? &have_thread_options
                       : (arg == "--unit-options" ? &have_unit_options
                                                  : &have_queue_depths);
      if (*seen) {
        return fail("evolve", "usage",
                    std::string(arg) + " may only be specified once",
                    invocation.global, kExitUsage);
      }
      std::vector<unsigned>& values = arg == "--thread-options"
                                          ? request.search.thread_options
                                          : (arg == "--unit-options"
                                                 ? request.search.unit_options
                                                 : request.search.queue_depth_options);
      const unsigned maximum = arg == "--unit-options" ? 16U : 1024U;
      if (!parse_uint_list(value_text, values, maximum)) {
        return fail("evolve", "usage",
                    std::string(arg) +
                        " requires a comma-separated list of positive integers",
                    invocation.global, kExitUsage);
      }
      *seen = true;
      continue;
    }

    std::uint64_t value = 0;
    if (!parse_uint(value_text, value)) {
      return fail("evolve", "usage",
                  "invalid value for " + std::string(arg) + ": " +
                      std::string(value_text),
                  invocation.global, kExitUsage);
    }
    if (arg == "--max-candidates") {
      if (have_max_candidates) {
        return fail("evolve", "usage",
                    "--max-candidates may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value == 0 || value > 32) {
        return fail("evolve", "usage",
                    "--max-candidates must be between 1 and 32",
                    invocation.global, kExitUsage);
      }
      request.search.max_candidates = static_cast<unsigned>(value);
      have_max_candidates = true;
      continue;
    }
    if (arg == "--matrix-size") {
      if (have_matrix) {
        return fail("evolve", "usage",
                    "--matrix-size may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value < 2 || value > avant::compute::kMaxBenchmarkMatrixSize) {
        return fail("evolve", "usage",
                    "--matrix-size must be between 2 and " +
                        std::to_string(
                            avant::compute::kMaxBenchmarkMatrixSize),
                    invocation.global, kExitUsage);
      }
      request.matrix_size = static_cast<unsigned>(value);
      have_matrix = true;
    } else if (arg == "--threads") {
      if (have_threads) {
        return fail("evolve", "usage",
                    "--threads may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (value == 0 || value > UINT_MAX) {
        return fail("evolve", "usage",
                    "--threads must be between 1 and " +
                        std::to_string(UINT_MAX),
                    invocation.global, kExitUsage);
      }
      request.target_threads = static_cast<unsigned>(value);
      have_threads = true;
    } else {
      if (have_timeout) {
        return fail("evolve", "usage",
                    "--timeout-ms may only be specified once",
                    invocation.global, kExitUsage);
      }
      request.timeout_ms = value;
      have_timeout = true;
    }
  }

  auto report = avant::evolve_architecture(request);
  if (!report.ok()) {
    return fail("evolve", "internal",
                "architecture evolution failed: " +
                    report.status().to_string(),
                invocation.global, kExitInternal);
  }
  if (invocation.global.json) {
    std::cout << avant::to_json(report.value()) << "\n";
  } else {
    print_evolution(report.value(), make_style(invocation.global));
  }
  if (!report.value().recommended_candidate.empty()) {
    return kExitOk;
  }
  bool attempted_execution = false;
  for (const auto& candidate : report.value().candidates) {
    attempted_execution = attempted_execution || candidate.executed;
  }
  return attempted_execution ? kExitExecutionFailed : kExitInfeasible;
}

int command_hardware_construction(const Invocation& invocation,
                                  bool execute) {
  std::string spec_path;
  bool have_spec = false;
  avant::DeviceExecutionRequest execution;
  std::string workload_path;
  bool have_workload = false;
  std::string memory_space;
  bool have_memory_space = false;
  bool have_matrix_size = false;
  bool have_threads = false;
  bool have_timeout = false;
  bool have_operation = false;
  bool have_dtype = false;
  bool have_queue = false;

  for (std::size_t index = 1; index < invocation.args.size(); ++index) {
    const auto arg = invocation.args[index];
    if (arg == "--spec" || arg.starts_with("--spec=")) {
      if (have_spec) {
        return fail("hardware", "usage",
                    "--spec may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (arg == "--spec") {
        if (index + 1 >= invocation.args.size()) {
          return fail("hardware", "usage", "missing value for --spec",
                      invocation.global, kExitUsage);
        }
        spec_path = std::string(invocation.args[++index]);
      } else {
        spec_path = std::string(arg.substr(7));
      }
      if (spec_path.empty()) {
        return fail("hardware", "usage", "--spec requires a file path",
                    invocation.global, kExitUsage);
      }
      have_spec = true;
      continue;
    }
    if (!execute) {
      return fail("hardware", "usage",
                  "unexpected construction argument: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (arg != "--matrix-size" && arg != "--threads" &&
        arg != "--timeout-ms" && arg != "--operation" && arg != "--dtype" &&
        arg != "--queue" && arg != "--workload" &&
        arg != "--memory-space") {
      return fail("hardware", "usage",
                  "unknown execute option: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (index + 1 >= invocation.args.size()) {
      return fail("hardware", "usage", "missing value for " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    const auto value_text = invocation.args[++index];
    if (value_text.empty()) {
      return fail("hardware", "usage",
                  std::string(arg) + " requires a non-empty value",
                  invocation.global, kExitUsage);
    }
    if (arg == "--workload") {
      if (have_workload) {
        return fail("hardware", "usage",
                    "--workload may only be specified once", invocation.global,
                    kExitUsage);
      }
      workload_path = std::string(value_text);
      have_workload = true;
      continue;
    }
    if (arg == "--memory-space") {
      if (have_memory_space) {
        return fail("hardware", "usage",
                    "--memory-space may only be specified once",
                    invocation.global, kExitUsage);
      }
      memory_space = std::string(value_text);
      have_memory_space = true;
      continue;
    }
    if (arg == "--operation") {
      if (have_operation) {
        return fail("hardware", "usage",
                    "--operation may only be specified once", invocation.global,
                    kExitUsage);
      }
      execution.operation = std::string(value_text);
      have_operation = true;
      continue;
    }
    if (arg == "--dtype") {
      if (have_dtype) {
        return fail("hardware", "usage",
                    "--dtype may only be specified once", invocation.global,
                    kExitUsage);
      }
      execution.dtype = std::string(value_text);
      have_dtype = true;
      continue;
    }
    if (arg == "--queue") {
      if (have_queue) {
        return fail("hardware", "usage",
                    "--queue may only be specified once", invocation.global,
                    kExitUsage);
      }
      execution.queue_id = std::string(value_text);
      have_queue = true;
      continue;
    }
    std::uint64_t value = 0;
    if (!parse_uint(value_text, value)) {
      return fail("hardware", "usage",
                  "invalid value for " + std::string(arg) + ": " +
                      std::string(value_text),
                  invocation.global, kExitUsage);
    }
    if (arg == "--matrix-size") {
      if (have_matrix_size) {
        return fail("hardware", "usage",
                    "--matrix-size may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value < 2 || value > avant::compute::kMaxBenchmarkMatrixSize) {
        return fail("hardware", "usage",
                    "--matrix-size must be between 2 and " +
                        std::to_string(
                            avant::compute::kMaxBenchmarkMatrixSize),
                    invocation.global, kExitUsage);
      }
      execution.matrix_size = static_cast<unsigned>(value);
      have_matrix_size = true;
    } else if (arg == "--threads") {
      if (have_threads) {
        return fail("hardware", "usage",
                    "--threads may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (value == 0 || value > UINT_MAX) {
        return fail("hardware", "usage",
                    "--threads must be between 1 and " +
                        std::to_string(UINT_MAX),
                    invocation.global, kExitUsage);
      }
      execution.threads = static_cast<unsigned>(value);
      have_threads = true;
    } else {
      if (have_timeout) {
        return fail("hardware", "usage",
                    "--timeout-ms may only be specified once",
                    invocation.global, kExitUsage);
      }
      execution.timeout_ms = value;
      have_timeout = true;
    }
  }

  if (!have_spec) {
    return fail("hardware", "usage",
                execute ? "hardware execute requires --spec FILE|-"
                        : "hardware construct requires --spec FILE|-",
                invocation.global, kExitUsage);
  }
  std::string contents;
  std::string read_error;
  if (!read_text_input(spec_path, contents, read_error)) {
    return fail("hardware", "usage",
                "cannot read architecture document: " + read_error,
                invocation.global, kExitUsage);
  }
  auto parsed = avant::parse_architecture(contents);
  if (!parsed.ok()) {
    return fail("hardware", "usage",
                "invalid architecture document: " +
                    parsed.status().to_string(),
                invocation.global, kExitUsage);
  }
  auto compiled = avant::compile_architecture(parsed.value());
  if (!compiled.ok()) {
    if (compiled.status().code() == avant::StatusCode::invalid_argument) {
      return fail("hardware", "usage",
                  "architecture compilation failed: " +
                      compiled.status().to_string(),
                  invocation.global, kExitUsage);
    }
    return fail("hardware", "internal",
                "architecture compilation failed: " +
                    compiled.status().to_string(),
                invocation.global, kExitInternal);
  }
  if (!execute) {
    if (invocation.global.json) {
      std::cout << avant::to_json(compiled.value()) << "\n";
    } else {
      print_compiled(compiled.value(), make_style(invocation.global));
    }
    return compiled.value().executable ? kExitOk : kExitInfeasible;
  }
  if (!compiled.value().executable) {
    if (invocation.global.json) {
      std::cout << avant::to_json(compiled.value()) << "\n";
    } else {
      print_compiled(compiled.value(), make_style(invocation.global));
    }
    return kExitInfeasible;
  }

  avant::DeviceRegistry registry;
  const std::string device_id = compiled.value().id;
  const auto registered = registry.register_device(std::move(compiled.value()));
  if (!registered.ok()) {
    return fail("hardware", "internal",
                "device registration failed: " + registered.to_string(),
                invocation.global, kExitInternal);
  }
  if (have_workload) {
    std::string workload_contents;
    std::string workload_error;
    if (!read_text_input(workload_path, workload_contents, workload_error)) {
      return fail("hardware", "usage",
                  "cannot read workload document: " + workload_error,
                  invocation.global, kExitUsage);
    }
    avant::DeviceWorkloadRequest workload;
    workload.document = std::move(workload_contents);
    workload.threads = execution.threads;
    workload.timeout_ms = execution.timeout_ms;
    workload.queue_id = execution.queue_id;
    workload.memory_space = memory_space;
    auto workload_report =
        avant::execute_workload(registry, device_id, workload);
    if (!workload_report.ok()) {
      const auto code = workload_report.status().code();
      const auto message = "workload execution rejected: " +
                           workload_report.status().to_string();
      if (code == avant::StatusCode::invalid_argument ||
          code == avant::StatusCode::not_found) {
        return fail("hardware", "usage", message, invocation.global,
                    kExitUsage);
      }
      if (code == avant::StatusCode::resource_exhausted ||
          code == avant::StatusCode::unsupported) {
        return fail("hardware", "infeasible", message, invocation.global,
                    kExitInfeasible);
      }
      return fail("hardware", "execution_failed", message, invocation.global,
                  kExitExecutionFailed);
    }
    if (invocation.global.json) {
      std::cout << avant::compute::to_json(workload_report.value()) << "\n";
    } else {
      print_workload_execution(workload_report.value(),
                               make_style(invocation.global));
    }
    return workload_report.value().succeeded ? kExitOk
                                             : kExitExecutionFailed;
  }
  auto result = avant::execute_device(registry, device_id, execution);
  if (!result.ok()) {
    const auto code = result.status().code();
    const auto message = "device execution rejected: " +
                         result.status().to_string();
    if (code == avant::StatusCode::invalid_argument ||
        code == avant::StatusCode::not_found) {
      return fail("hardware", "usage", message, invocation.global, kExitUsage);
    }
    if (code == avant::StatusCode::resource_exhausted ||
        code == avant::StatusCode::unsupported) {
      return fail("hardware", "infeasible", message, invocation.global,
                  kExitInfeasible);
    }
    if (code == avant::StatusCode::unavailable) {
      return fail("hardware", "execution_failed", message, invocation.global,
                  kExitExecutionFailed);
    }
    return fail("hardware", "internal", message, invocation.global,
                kExitInternal);
  }
  if (invocation.global.json) {
    std::cout << avant::to_json(result.value()) << "\n";
  } else {
    print_execution(result.value(), make_style(invocation.global));
  }
  return result.value().succeeded ? kExitOk : kExitExecutionFailed;
}

int command_hardware_transfer(const Invocation& invocation) {
  constexpr std::uint64_t kMaxTransferBytes = 64ULL * 1024ULL * 1024ULL;
  std::string spec_path;
  std::string from;
  std::string to;
  std::uint64_t bytes = 4096;
  bool have_spec = false;
  bool have_from = false;
  bool have_to = false;
  bool have_bytes = false;

  for (std::size_t index = 1; index < invocation.args.size(); ++index) {
    const auto arg = invocation.args[index];
    if (arg == "--spec" || arg.starts_with("--spec=")) {
      if (have_spec) {
        return fail("hardware", "usage",
                    "--spec may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (arg == "--spec") {
        if (index + 1 >= invocation.args.size()) {
          return fail("hardware", "usage", "missing value for --spec",
                      invocation.global, kExitUsage);
        }
        spec_path = std::string(invocation.args[++index]);
      } else {
        spec_path = std::string(arg.substr(7));
      }
      if (spec_path.empty()) {
        return fail("hardware", "usage", "--spec requires a file path",
                    invocation.global, kExitUsage);
      }
      have_spec = true;
      continue;
    }
    std::string_view option = arg;
    std::string_view value_text;
    const auto equals = arg.find('=');
    if (equals != std::string_view::npos) {
      option = arg.substr(0, equals);
      value_text = arg.substr(equals + 1);
    }
    if (option != "--from" && option != "--to" && option != "--bytes") {
      return fail("hardware", "usage",
                  "unknown transfer option: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (value_text.empty() && equals == std::string_view::npos) {
      if (index + 1 >= invocation.args.size()) {
        return fail("hardware", "usage",
                    "missing value for " + std::string(option),
                    invocation.global, kExitUsage);
      }
      value_text = invocation.args[++index];
    }
    if (value_text.empty()) {
      return fail("hardware", "usage",
                  std::string(option) + " requires a non-empty value",
                  invocation.global, kExitUsage);
    }
    if (option == "--from") {
      if (have_from) {
        return fail("hardware", "usage",
                    "--from may only be specified once", invocation.global,
                    kExitUsage);
      }
      from = std::string(value_text);
      have_from = true;
      continue;
    }
    if (option == "--to") {
      if (have_to) {
        return fail("hardware", "usage",
                    "--to may only be specified once", invocation.global,
                    kExitUsage);
      }
      to = std::string(value_text);
      have_to = true;
      continue;
    }
    if (have_bytes) {
      return fail("hardware", "usage",
                  "--bytes may only be specified once", invocation.global,
                  kExitUsage);
    }
    if (!parse_uint(value_text, bytes) || bytes == 0 ||
        bytes > kMaxTransferBytes) {
      return fail("hardware", "usage",
                  "--bytes must be between 1 and " +
                      std::to_string(kMaxTransferBytes),
                  invocation.global, kExitUsage);
    }
    have_bytes = true;
  }

  if (!have_spec || !have_from || !have_to) {
    return fail("hardware", "usage",
                "hardware transfer requires --spec FILE, --from SPACE and "
                "--to SPACE",
                invocation.global, kExitUsage);
  }

  std::string contents;
  std::string read_error;
  if (!read_text_input(spec_path, contents, read_error)) {
    return fail("hardware", "usage",
                "cannot read architecture document: " + read_error,
                invocation.global, kExitUsage);
  }
  auto parsed = avant::parse_architecture(contents);
  if (!parsed.ok()) {
    return fail("hardware", "usage",
                "invalid architecture document: " +
                    parsed.status().to_string(),
                invocation.global, kExitUsage);
  }
  auto compiled = avant::compile_architecture(parsed.value());
  if (!compiled.ok()) {
    return fail("hardware", "internal",
                "architecture compilation failed: " +
                    compiled.status().to_string(),
                invocation.global, kExitInternal);
  }
  if (!compiled.value().executable) {
    if (invocation.global.json) {
      std::cout << avant::to_json(compiled.value()) << "\n";
    } else {
      print_compiled(compiled.value(), make_style(invocation.global));
    }
    return kExitInfeasible;
  }

  auto memory = avant::ConstructedMemory::create(compiled.value());
  if (!memory.ok()) {
    return fail("hardware", "infeasible",
                "constructed memory failed: " +
                    memory.status().to_string(),
                invocation.global, kExitInfeasible);
  }
  auto source = memory.value().allocate(from, bytes);
  if (!source.ok()) {
    const bool unknown_space =
        source.status().code() == avant::StatusCode::not_found;
    return fail("hardware", unknown_space ? "usage" : "infeasible",
                "source allocation failed: " + source.status().to_string(),
                invocation.global,
                unknown_space ? kExitUsage : kExitInfeasible);
  }
  auto destination = memory.value().allocate(to, bytes);
  if (!destination.ok()) {
    const bool unknown_space =
        destination.status().code() == avant::StatusCode::not_found;
    return fail("hardware", unknown_space ? "usage" : "infeasible",
                "destination allocation failed: " +
                    destination.status().to_string(),
                invocation.global,
                unknown_space ? kExitUsage : kExitInfeasible);
  }

  auto* source_bytes = source.value().as<unsigned char>();
  auto* destination_bytes = destination.value().as<unsigned char>();
  for (std::uint64_t index = 0; index < bytes; ++index) {
    source_bytes[index] =
        static_cast<unsigned char>((index * 31ULL + 7ULL) % 251ULL);
  }
  auto transfer = memory.value().transfer(from, to, source_bytes,
                                           destination_bytes, bytes);
  if (!transfer.ok()) {
    const auto code = transfer.status().code();
    const auto message = "transfer rejected: " + transfer.status().to_string();
    if (code == avant::StatusCode::invalid_argument ||
        code == avant::StatusCode::not_found) {
      return fail("hardware", "usage", message, invocation.global, kExitUsage);
    }
    if (code == avant::StatusCode::resource_exhausted ||
        code == avant::StatusCode::unsupported) {
      return fail("hardware", "infeasible", message, invocation.global,
                  kExitInfeasible);
    }
    return fail("hardware", "execution_failed", message, invocation.global,
                kExitExecutionFailed);
  }
  if (!transfer.value().verified) {
    return fail("hardware", "internal",
                "transfer verification failed: destination bytes differ",
                invocation.global, kExitInternal);
  }

  if (invocation.global.json) {
    std::cout << avant::to_json(transfer.value()) << "\n";
  } else {
    const auto style = make_style(invocation.global);
    std::cout << style.title("Measured memory transfer") << "\n";
    print_kv({{"From", transfer.value().from},
              {"To", transfer.value().to},
              {"Link", transfer.value().link_id.empty()
                           ? "-"
                           : transfer.value().link_id},
              {"Mechanism", transfer.value().mechanism},
              {"Synchronization", transfer.value().synchronization},
              {"Bytes", human_bytes(transfer.value().bytes)},
              {"Duration ns", std::to_string(transfer.value().duration_ns)},
              {"Duration us",
               transfer.value().duration_us == 0
                   ? "<1"
                   : std::to_string(transfer.value().duration_us)},
              {"Measured bandwidth",
               human_bytes(transfer.value().bandwidth_bytes_per_second) + "/s"},
              {"Declared bandwidth",
               transfer.value().declared_bandwidth_bytes_per_second == 0
                   ? "unmeasured"
                   : human_bytes(
                         transfer.value().declared_bandwidth_bytes_per_second) +
                         "/s"},
              {"Declared latency ns",
               transfer.value().declared_latency_ns == 0
                   ? "unmeasured"
                   : std::to_string(transfer.value().declared_latency_ns)},
              {"Verified", transfer.value().verified ? "yes" : "no"}},
             style);
  }
  return kExitOk;
}

int command_hardware(const Invocation& invocation) {
  const auto emit_devices = [&invocation](
                                const avant::Result<avant::DeviceReport>&
                                    report) {
    if (!report.ok()) {
      return fail("hardware", "internal",
                  "hardware discovery failed: " +
                      report.status().to_string(),
                  invocation.global, kExitInternal);
    }
    if (invocation.global.json) {
      std::cout << avant::to_json(report.value()) << "\n";
    } else {
      print_hardware(report.value(), make_style(invocation.global));
    }
    return kExitOk;
  };

  if (invocation.args.empty()) {
    return emit_devices(avant::discover_devices());
  }

  if (invocation.args.front() == "--spec" ||
      invocation.args.front().starts_with("--spec=")) {
    if (invocation.args.size() > 2) {
      return fail("hardware", "usage",
                  "hardware --spec accepts exactly one definition",
                  invocation.global, kExitUsage);
    }
    std::string spec_path;
    if (invocation.args.front() == "--spec") {
      if (invocation.args.size() != 2) {
        return fail("hardware", "usage", "missing value for --spec",
                    invocation.global, kExitUsage);
      }
      spec_path = std::string(invocation.args[1]);
    } else {
      spec_path = std::string(invocation.args.front().substr(7));
    }
    if (spec_path.empty()) {
      return fail("hardware", "usage", "--spec requires a file path",
                  invocation.global, kExitUsage);
    }
    std::string contents;
    std::string read_error;
    if (!read_text_input(spec_path, contents, read_error)) {
      return fail("hardware", "usage",
                  "cannot read hardware definition: " + read_error,
                  invocation.global, kExitUsage);
    }
    auto definition = avant::parse_hardware_definition(contents);
    if (!definition.ok()) {
      return fail("hardware", "usage",
                  "invalid hardware definition: " +
                      definition.status().to_string(),
                  invocation.global, kExitUsage);
    }
    auto fabric = avant::create_fabric(definition.value());
    if (!fabric.ok()) {
      if (fabric.status().code() == avant::StatusCode::resource_exhausted) {
        return fail("hardware", "infeasible",
                    "hardware definition exceeds measured capacity: " +
                        fabric.status().to_string(),
                    invocation.global, kExitInfeasible);
      }
      return fail("hardware", "internal",
                  "fabric creation failed: " + fabric.status().to_string(),
                  invocation.global, kExitInternal);
    }
    return emit_devices(avant::discover_devices(fabric.value()));
  }

  const std::string_view subcommand = invocation.args.front();
  if (subcommand == "construct" || subcommand == "compile") {
    return command_hardware_construction(invocation, false);
  }
  if (subcommand == "execute") {
    return command_hardware_construction(invocation, true);
  }
  if (subcommand == "transfer") {
    return command_hardware_transfer(invocation);
  }
  if (subcommand == "profiles") {
    if (invocation.args.size() != 1) {
      return fail("hardware", "usage",
                  "hardware profiles does not accept extra arguments",
                  invocation.global, kExitUsage);
    }
    avant::HardwareProfileReport report;
    report.schema = std::string(avant::kProfileSchema);
    report.profiles = avant::hardware_profiles();
    report.limitations = {
        "Profiles describe desired configurations, not physical capacity.",
        "Training and fine-tuning require an accelerator backend and are "
        "currently rejected.",
        "Inference is configured on the CPU reference backend only; no GPU "
        "acceleration is claimed.",
    };
    if (invocation.global.json) {
      std::cout << avant::to_json(report) << "\n";
    } else {
      print_profiles(report, make_style(invocation.global));
    }
    return kExitOk;
  }

  if (subcommand == "operations") {
    if (invocation.args.size() != 1) {
      return fail("hardware", "usage",
                  "hardware operations does not accept extra arguments",
                  invocation.global, kExitUsage);
    }
    if (invocation.global.json) {
      std::cout << avant::compute::operation_catalog_json();
    } else {
      const auto style = make_style(invocation.global);
      std::cout << style.title("CPU tensor operations") << "\n";
      std::vector<std::vector<std::string>> rows;
      for (const auto& operation : avant::compute::operation_catalog()) {
        std::string dtypes;
        for (const auto& dtype : operation.dtypes) {
          if (!dtypes.empty()) {
            dtypes += ",";
          }
          dtypes += dtype;
        }
        rows.push_back({operation.id, operation.category, operation.backend,
                        dtypes, operation.semantics});
      }
      print_table({"ID", "CATEGORY", "BACKEND", "DTYPES", "SEMANTICS"}, rows,
                  style);
    }
    return kExitOk;
  }
  if (subcommand == "components") {
    if (invocation.args.size() != 1) {
      return fail("hardware", "usage",
                  "hardware components does not accept extra arguments",
                  invocation.global, kExitUsage);
    }
    if (invocation.global.json) {
      std::cout << avant::compute::component_catalog_json();
    } else {
      const auto style = make_style(invocation.global);
      std::cout << style.title("Processing-unit components") << "\n";
      std::vector<std::vector<std::string>> rows;
      for (const auto& component : avant::compute::component_catalog()) {
        std::string operations;
        for (const auto& operation : component.operations) {
          if (!operations.empty()) {
            operations += ",";
          }
          operations += operation;
        }
        rows.push_back({component.id, component.execution, operations,
                        component.detail});
      }
      print_table({"KIND", "EXECUTION", "OPERATIONS", "DETAIL"}, rows, style);
    }
    return kExitOk;
  }

  if (subcommand != "build") {
    return fail("hardware", "usage",
                "unknown hardware subcommand: " + std::string(subcommand),
                invocation.global, kExitUsage);
  }

  avant::HardwareBuildRequest request;
  bool have_profile = false;
  bool have_profile_file = false;
  std::string profile_file;
  bool have_cores = false;
  bool have_ram = false;
  bool have_gpu = false;
  bool have_vram = false;
  for (std::size_t index = 1; index < invocation.args.size(); ++index) {
    const auto arg = invocation.args[index];
    if (!arg.starts_with("--")) {
      return fail("hardware", "usage",
                  "unexpected hardware argument: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (arg != "--profile" && arg != "--profile-file" &&
        arg != "--cpu-cores" && arg != "--ram-gb" &&
        arg != "--ram-mb" && arg != "--gpu-count" && arg != "--vram-gb" &&
        arg != "--vram-mb" && arg != "--operation" && arg != "--dtype") {
      return fail("hardware", "usage", "unknown option: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (index + 1 >= invocation.args.size()) {
      return fail("hardware", "usage", "missing value for " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    const auto value_text = invocation.args[++index];
    if (arg == "--profile") {
      if (have_profile) {
        return fail("hardware", "usage",
                    "--profile may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (value_text.empty()) {
        return fail("hardware", "usage",
                    "--profile requires a non-empty value", invocation.global,
                    kExitUsage);
      }
      request.profile_id = std::string(value_text);
      have_profile = true;
      continue;
    }
    if (arg == "--profile-file") {
      if (have_profile_file) {
        return fail("hardware", "usage",
                    "--profile-file may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value_text.empty()) {
        return fail("hardware", "usage",
                    "--profile-file requires a file path", invocation.global,
                    kExitUsage);
      }
      profile_file = std::string(value_text);
      have_profile_file = true;
      continue;
    }
    if (arg == "--operation") {
      if (value_text.empty()) {
        return fail("hardware", "usage",
                    "--operation requires a non-empty value", invocation.global,
                    kExitUsage);
      }
      request.operations.emplace_back(value_text);
      continue;
    }
    if (arg == "--dtype") {
      if (value_text.empty()) {
        return fail("hardware", "usage",
                    "--dtype requires a non-empty value", invocation.global,
                    kExitUsage);
      }
      request.dtypes.emplace_back(value_text);
      continue;
    }
    std::uint64_t value = 0;
    if (!parse_uint(value_text, value)) {
      return fail("hardware", "usage",
                  "invalid value for " + std::string(arg) + ": " +
                      std::string(value_text),
                  invocation.global, kExitUsage);
    }
    if (arg == "--cpu-cores") {
      if (have_cores) {
        return fail("hardware", "usage",
                    "--cpu-cores may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (value == 0 || value > UINT_MAX) {
        return fail("hardware", "usage",
                    "--cpu-cores must be between 1 and " +
                        std::to_string(UINT_MAX),
                    invocation.global, kExitUsage);
      }
      request.cpu_cores = static_cast<unsigned>(value);
      have_cores = true;
    } else if (arg == "--ram-gb" || arg == "--ram-mb") {
      if (have_ram) {
        return fail("hardware", "usage",
                    "only one of --ram-gb or --ram-mb may be specified",
                    invocation.global, kExitUsage);
      }
      const std::uint64_t unit =
          arg == "--ram-gb" ? 1024ULL * 1024ULL * 1024ULL : 1024ULL * 1024ULL;
      if (value == 0) {
        return fail("hardware", "usage",
                    std::string(arg) + " must be greater than zero",
                    invocation.global, kExitUsage);
      }
      if (value > UINT64_MAX / unit) {
        return fail("hardware", "usage", std::string(arg) + " is too large",
                    invocation.global, kExitUsage);
      }
      request.ram_bytes = value * unit;
      have_ram = true;
    } else if (arg == "--gpu-count") {
      if (have_gpu) {
        return fail("hardware", "usage",
                    "--gpu-count may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (value > UINT_MAX) {
        return fail("hardware", "usage", "--gpu-count is too large",
                    invocation.global, kExitUsage);
      }
      request.gpu_count = static_cast<unsigned>(value);
      have_gpu = true;
    } else if (arg == "--vram-gb" || arg == "--vram-mb") {
      if (have_vram) {
        return fail("hardware", "usage",
                    "only one of --vram-gb or --vram-mb may be specified",
                    invocation.global, kExitUsage);
      }
      const std::uint64_t unit =
          arg == "--vram-gb" ? 1024ULL * 1024ULL * 1024ULL : 1024ULL * 1024ULL;
      if (value > UINT64_MAX / unit) {
        return fail("hardware", "usage", std::string(arg) + " is too large",
                    invocation.global, kExitUsage);
      }
      request.vram_bytes = value * unit;
      have_vram = true;
    }
  }

  if (have_profile && have_profile_file) {
    return fail("hardware", "usage",
                "--profile and --profile-file cannot be combined",
                invocation.global, kExitUsage);
  }
  if (have_profile_file) {
    std::string contents;
    std::string read_error;
    if (!read_text_input(profile_file, contents, read_error)) {
      return fail("hardware", "usage",
                  "cannot read profile document: " + read_error,
                  invocation.global, kExitUsage);
    }
    auto profile = avant::parse_hardware_profile(contents);
    if (!profile.ok()) {
      return fail("hardware", "usage",
                  "invalid profile document: " +
                      profile.status().to_string(),
                  invocation.global, kExitUsage);
    }
    request.profile = std::move(profile.value());
  }

  auto built = avant::build_hardware(request);
  if (!built.ok()) {
    if (built.status().code() == avant::StatusCode::invalid_argument) {
      return fail("hardware", "usage",
                  "invalid hardware build: " + built.status().to_string(),
                  invocation.global, kExitUsage);
    }
    return fail("hardware", "internal",
                "hardware build failed: " + built.status().to_string(),
                invocation.global, kExitInternal);
  }
  if (invocation.global.json) {
    std::cout << avant::to_json(built.value()) << "\n";
  } else {
    print_build(built.value(), make_style(invocation.global));
  }
  return built.value().feasible ? kExitOk : kExitInfeasible;
}

int command_run(const Invocation& invocation) {
  avant::CpuExecutionRequest request;
  bool have_workload = false;
  bool have_matrix_size = false;
  bool have_threads = false;
  bool have_ram = false;
  bool have_timeout = false;
  for (std::size_t index = 0; index < invocation.args.size(); ++index) {
    const auto arg = invocation.args[index];
    if (!arg.starts_with("--")) {
      return fail("run", "usage", "unexpected argument: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (arg != "--workload" && arg != "--matrix-size" && arg != "--threads" &&
        arg != "--ram-mb" && arg != "--timeout-ms") {
      return fail("run", "usage", "unknown option: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (index + 1 >= invocation.args.size()) {
      return fail("run", "usage", "missing value for " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    const auto value_text = invocation.args[++index];
    if (arg == "--workload") {
      if (have_workload) {
        return fail("run", "usage", "--workload may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value_text.empty()) {
        return fail("run", "usage", "--workload requires a non-empty value",
                    invocation.global, kExitUsage);
      }
      request.workload = std::string(value_text);
      have_workload = true;
      continue;
    }
    std::uint64_t value = 0;
    if (!parse_uint(value_text, value)) {
      return fail("run", "usage",
                  "invalid value for " + std::string(arg) + ": " +
                      std::string(value_text),
                  invocation.global, kExitUsage);
    }
    if (arg == "--matrix-size") {
      if (have_matrix_size) {
        return fail("run", "usage",
                    "--matrix-size may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value < 2 || value > avant::kMaxCpuMatrixSize) {
        return fail("run", "usage",
                    "--matrix-size must be between 2 and " +
                        std::to_string(avant::kMaxCpuMatrixSize),
                    invocation.global, kExitUsage);
      }
      request.matrix_size = static_cast<unsigned>(value);
      have_matrix_size = true;
    } else if (arg == "--threads") {
      if (have_threads) {
        return fail("run", "usage", "--threads may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value == 0 || value > UINT_MAX) {
        return fail("run", "usage",
                    "--threads must be between 1 and " +
                        std::to_string(UINT_MAX),
                    invocation.global, kExitUsage);
      }
      request.threads = static_cast<unsigned>(value);
      have_threads = true;
    } else if (arg == "--ram-mb") {
      if (have_ram) {
        return fail("run", "usage", "--ram-mb may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value == 0) {
        return fail("run", "usage", "--ram-mb must be greater than zero",
                    invocation.global, kExitUsage);
      }
      if (value > UINT64_MAX / (1024ULL * 1024ULL)) {
        return fail("run", "usage", "--ram-mb is too large", invocation.global,
                    kExitUsage);
      }
      request.ram_bytes = value * 1024ULL * 1024ULL;
      have_ram = true;
    } else if (arg == "--timeout-ms") {
      if (have_timeout) {
        return fail("run", "usage",
                    "--timeout-ms may only be specified once",
                    invocation.global, kExitUsage);
      }
      request.timeout_ms = value;
      have_timeout = true;
    }
  }

  auto runtime = avant::Runtime::create();
  if (!runtime.ok()) {
    return fail("run", "internal",
                "runtime initialization failed: " +
                    runtime.status().to_string(),
                invocation.global, kExitInternal);
  }

  auto result = runtime.value().execute(request);
  if (!result.ok()) {
    const auto code = result.status().code();
    const auto message = "execution rejected: " + result.status().to_string();
    if (code == avant::StatusCode::invalid_argument) {
      return fail("run", "usage", message, invocation.global, kExitUsage);
    }
    if (code == avant::StatusCode::resource_exhausted ||
        code == avant::StatusCode::unsupported) {
      return fail("run", "infeasible", message, invocation.global,
                  kExitInfeasible);
    }
    if (code == avant::StatusCode::unavailable) {
      return fail("run", "execution_failed", message, invocation.global,
                  kExitExecutionFailed);
    }
    return fail("run", "internal", message, invocation.global, kExitInternal);
  }

  if (invocation.global.json) {
    std::cout << avant::to_json(result.value()) << "\n";
  } else {
    print_execution(result.value(), make_style(invocation.global));
  }
  return result.value().succeeded ? kExitOk : kExitExecutionFailed;
}

int command_plan(const Invocation& invocation) {
  avant::ResourceRequest request;
  bool have_cores = false;
  bool have_ram = false;
  bool have_request = false;
  bool have_explicit_options = false;
  bool have_workload = false;
  bool have_operation = false;
  bool have_framework = false;
  bool have_gpu_count = false;
  bool have_vram = false;

  for (std::size_t index = 0; index < invocation.args.size(); ++index) {
    const auto arg = invocation.args[index];
    if (arg == "--request" || arg.starts_with("--request=")) {
      if (have_request) {
        return fail("plan", "usage", "--request may only be specified once",
                    invocation.global, kExitUsage);
      }
      std::string path;
      if (arg == "--request") {
        if (index + 1 >= invocation.args.size()) {
          return fail("plan", "usage", "missing value for --request",
                      invocation.global, kExitUsage);
        }
        path = std::string(invocation.args[++index]);
      } else {
        path = std::string(arg.substr(10));
      }
      if (path.empty()) {
        return fail("plan", "usage", "--request requires a file path",
                    invocation.global, kExitUsage);
      }
      std::ostringstream contents;
      if (path == "-") {
        contents << std::cin.rdbuf();
      } else {
        std::ifstream file(path);
        if (!file) {
          return fail("plan", "usage", "cannot read request file: " + path,
                      invocation.global, kExitUsage);
        }
        contents << file.rdbuf();
      }
      auto parsed = avant::parse_request(contents.str());
      if (!parsed.ok()) {
        return fail("plan", "usage",
                    "invalid request document: " + parsed.status().to_string(),
                    invocation.global, kExitUsage);
      }
      request = parsed.value();
      have_request = true;
      continue;
    }

    if (arg == "--workload" || arg == "--operation" || arg == "--framework") {
      if (index + 1 >= invocation.args.size()) {
        return fail("plan", "usage", "missing value for " + std::string(arg),
                    invocation.global, kExitUsage);
      }
      const auto value_text = invocation.args[++index];
      if (value_text.empty()) {
        return fail("plan", "usage",
                    std::string(arg) + " requires a non-empty value",
                    invocation.global, kExitUsage);
      }
      if (arg == "--workload") {
        if (have_workload) {
          return fail("plan", "usage", "--workload may only be specified once",
                      invocation.global, kExitUsage);
        }
        request.workload = std::string(value_text);
        have_workload = true;
      } else if (arg == "--operation") {
        if (have_operation) {
          return fail("plan", "usage", "--operation may only be specified once",
                      invocation.global, kExitUsage);
        }
        request.operation = std::string(value_text);
        have_operation = true;
      } else {
        if (have_framework) {
          return fail("plan", "usage", "--framework may only be specified once",
                      invocation.global, kExitUsage);
        }
        request.framework = std::string(value_text);
        have_framework = true;
      }
      have_explicit_options = true;
      continue;
    }

    if (!arg.starts_with("--")) {
      return fail("plan", "usage",
                  "unexpected argument: " + std::string(arg), invocation.global,
                  kExitUsage);
    }
    if (arg != "--cpu-cores" && arg != "--ram-gb" && arg != "--ram-mb" &&
        arg != "--gpu-count" && arg != "--vram-gb" && arg != "--vram-mb") {
      return fail("plan", "usage", "unknown option: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    if (index + 1 >= invocation.args.size()) {
      return fail("plan", "usage", "missing value for " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    const auto value_text = invocation.args[++index];
    std::uint64_t value = 0;
    if (!parse_uint(value_text, value)) {
      return fail("plan", "usage",
                  "invalid value for " + std::string(arg) + ": " +
                      std::string(value_text),
                  invocation.global, kExitUsage);
    }

    if (arg == "--cpu-cores") {
      if (have_cores) {
        return fail("plan", "usage", "--cpu-cores may only be specified once",
                    invocation.global, kExitUsage);
      }
      if (value == 0 || value > UINT_MAX) {
        return fail("plan", "usage",
                    "--cpu-cores must be between 1 and " +
                        std::to_string(UINT_MAX),
                    invocation.global, kExitUsage);
      }
      request.cpu_cores = static_cast<unsigned>(value);
      have_cores = true;
    } else if (arg == "--ram-gb") {
      if (have_ram) {
        return fail("plan", "usage",
                    "only one of --ram-gb or --ram-mb may be specified",
                    invocation.global, kExitUsage);
      }
      if (value == 0) {
        return fail("plan", "usage", "--ram-gb must be greater than zero",
                    invocation.global, kExitUsage);
      }
      if (value > UINT64_MAX / (1024ULL * 1024ULL * 1024ULL)) {
        return fail("plan", "usage", "--ram-gb is too large", invocation.global,
                    kExitUsage);
      }
      request.ram_bytes = value * 1024ULL * 1024ULL * 1024ULL;
      have_ram = true;
    } else if (arg == "--ram-mb") {
      if (have_ram) {
        return fail("plan", "usage",
                    "only one of --ram-gb or --ram-mb may be specified",
                    invocation.global, kExitUsage);
      }
      if (value == 0) {
        return fail("plan", "usage", "--ram-mb must be greater than zero",
                    invocation.global, kExitUsage);
      }
      if (value > UINT64_MAX / (1024ULL * 1024ULL)) {
        return fail("plan", "usage", "--ram-mb is too large", invocation.global,
                    kExitUsage);
      }
      request.ram_bytes = value * 1024ULL * 1024ULL;
      have_ram = true;
    } else if (arg == "--gpu-count") {
      if (have_gpu_count) {
        return fail("plan", "usage",
                    "--gpu-count may only be specified once", invocation.global,
                    kExitUsage);
      }
      if (value > UINT_MAX) {
        return fail("plan", "usage", "--gpu-count is too large",
                    invocation.global, kExitUsage);
      }
      request.gpu_count = static_cast<unsigned>(value);
      have_gpu_count = true;
    } else if (arg == "--vram-gb" || arg == "--vram-mb") {
      if (have_vram) {
        return fail("plan", "usage",
                    "only one of --vram-gb or --vram-mb may be specified",
                    invocation.global, kExitUsage);
      }
      const std::uint64_t unit =
          arg == "--vram-gb" ? 1024ULL * 1024ULL * 1024ULL : 1024ULL * 1024ULL;
      if (value > UINT64_MAX / unit) {
        return fail("plan", "usage", std::string(arg) + " is too large",
                    invocation.global, kExitUsage);
      }
      request.vram_bytes = value * unit;
      have_vram = true;
    } else {
      return fail("plan", "usage", "unknown option: " + std::string(arg),
                  invocation.global, kExitUsage);
    }
    have_explicit_options = true;
  }

  if (have_request && have_explicit_options) {
    return fail("plan", "usage",
                "--request cannot be combined with explicit plan options",
                invocation.global, kExitUsage);
  }
  if (!have_request && (!have_cores || !have_ram)) {
    return fail("plan", "usage",
                "plan requires --cpu-cores and one of --ram-gb or --ram-mb, "
                "or --request",
                invocation.global, kExitUsage);
  }

  auto cpu = avant::discover_cpu();
  if (!cpu.ok()) {
    return fail("plan", "internal",
                "plan failed: " + cpu.status().to_string(), invocation.global,
                kExitInternal);
  }

  auto decision = avant::plan(request, cpu.value());
  if (!decision.ok()) {
    return fail("plan", "internal",
                "plan failed: " + decision.status().to_string(),
                invocation.global, kExitInternal);
  }

  if (invocation.global.json) {
    std::cout << avant::to_json(request, decision.value()) << "\n";
  } else {
    print_plan(request, decision.value(), make_style(invocation.global));
  }
  return decision.value().feasible ? kExitOk : kExitInfeasible;
}

}  // namespace

int main(int argc, char** argv) {
  Invocation invocation;
  std::string parse_error;
  if (!parse_invocation(argc, argv, invocation, parse_error)) {
    return fail("", "usage", parse_error, invocation.global, kExitUsage);
  }

  if (invocation.global.logo) {
    if (invocation.global.json) {
      return fail("", "usage", "--logo cannot be combined with --json",
                  invocation.global, kExitUsage);
    }
    if (!invocation.command.empty()) {
      return fail("", "usage", "--logo cannot be combined with a command",
                  invocation.global, kExitUsage);
    }
    print_logo();
    return kExitOk;
  }

  if (invocation.global.version) {
    print_version(invocation.global);
    return kExitOk;
  }

  if (invocation.command.empty()) {
    if (invocation.global.json) {
      return fail("", "usage",
                  "no command specified; --json requires a command",
                  invocation.global, kExitUsage);
    }
    if (stdout_is_terminal()) {
      print_logo();
    }
    print_root_help();
    return kExitOk;
  }

  if (invocation.global.help) {
    if (invocation.global.json) {
      return fail(invocation.command, "usage",
                  "help is text-only and does not support --json",
                  invocation.global, kExitUsage);
    }
    if (!print_command_help(invocation.command)) {
      return fail(invocation.command, "usage",
                  "unknown command: " + invocation.command, invocation.global,
                  kExitUsage);
    }
    return kExitOk;
  }

  if (invocation.command == "version") {
    if (!invocation.args.empty()) {
      return fail("version", "usage",
                  "version does not accept positional arguments",
                  invocation.global, kExitUsage);
    }
    print_version(invocation.global);
    return kExitOk;
  }

  if (invocation.command == "help") {
    if (invocation.global.json) {
      return fail("help", "usage",
                  "help is text-only and does not support --json",
                  invocation.global, kExitUsage);
    }
    if (invocation.args.size() > 1) {
      return fail("help", "usage", "help accepts at most one command",
                  invocation.global, kExitUsage);
    }
    if (invocation.args.empty()) {
      print_root_help();
      return kExitOk;
    }
    if (!print_command_help(invocation.args.front())) {
      return fail("help", "usage",
                  "unknown command: " + std::string(invocation.args.front()),
                  invocation.global, kExitUsage);
    }
    return kExitOk;
  }

  if (invocation.command == "completion") {
    if (invocation.global.json) {
      return fail("completion", "usage",
                  "completion is text-only and does not support --json",
                  invocation.global, kExitUsage);
    }
    if (invocation.args.size() != 1) {
      return fail("completion", "usage",
                  "completion requires one shell: bash, zsh or fish",
                  invocation.global, kExitUsage);
    }
    if (invocation.args.front() != "bash" &&
        invocation.args.front() != "zsh" &&
        invocation.args.front() != "fish") {
      return fail("completion", "usage",
                  "unsupported shell: " + std::string(invocation.args.front()),
                  invocation.global, kExitUsage);
    }
    print_completion(invocation.args.front());
    return kExitOk;
  }

  if (invocation.command == "doctor") {
    if (!invocation.args.empty()) {
      return fail("doctor", "usage",
                  "doctor does not accept positional arguments",
                  invocation.global, kExitUsage);
    }
    return command_doctor(invocation);
  }
  if (invocation.command == "fabric") {
    return command_fabric(invocation);
  }
  if (invocation.command == "hardware") {
    return command_hardware(invocation);
  }
  if (invocation.command == "evolve") {
    return command_evolve(invocation);
  }

  if (invocation.command == "run") {
    return command_run(invocation);
  }
  if (invocation.command == "plan") {
    return command_plan(invocation);
  }

  return fail(invocation.command, "usage",
              "unknown command: " + invocation.command, invocation.global,
              kExitUsage);
}
