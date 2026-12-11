/*******************************************************************************
 * Copyright 2026 MINRES Technologies GmbH
 * SPDX-License-Identifier: Apache-2.0
 ******************************************************************************/

#ifndef SCC_UTIL_ATTRIBUTES_H
#define SCC_UTIL_ATTRIBUTES_H

// Keep public headers usable by the C++14 preset.
#if __cplusplus >= 201703L
#define SCC_NODISCARD [[nodiscard]]
#else
#define SCC_NODISCARD
#endif

#endif // SCC_UTIL_ATTRIBUTES_H
