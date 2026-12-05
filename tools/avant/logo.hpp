// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <string_view>

namespace avant::cli {

enum class LogoVariant { standard, compact };

struct Logo {
  std::string_view text;
  unsigned width = 0;
  unsigned height = 0;
};

// Monochrome ASCII renderings of the AvanT mark. The standard form keeps the
// full triangular A, its negative space and the arrow-tipped crossbar; the
// compact form keeps the same silhouette for narrow terminals.
[[nodiscard]] Logo logo(LogoVariant variant);
[[nodiscard]] Logo logo_for_columns(unsigned columns);

}  // namespace avant::cli
