/* SPDX-License-Identifier: Apache-2.0 */
/* Cross-compile-only Android arm64 probe for the versioned C ABI. */

#include <stdio.h>

#include <avant/capi/avant.h>

int main(void) {
  const uint32_t abi = avant_capi_abi_version();
  printf("abi=%u version=%s\n", abi, avant_capi_version_string());
  return abi == AVANT_CAPI_ABI_VERSION ? 0 : 1;
}
