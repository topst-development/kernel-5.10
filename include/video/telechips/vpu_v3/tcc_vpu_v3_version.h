/* SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0 */
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#ifndef TCC_VPU_V3_VERSION_H
#define TCC_VPU_V3_VERSION_H

/**
 * @defgroup VPU_V3_Version_Macros VPU v3 Version Macros
 * @brief Macros and rules for Telechips VPU v3 driver versioning.
 * @details
 * Version format: a.bb.ccc
 * - a : major
 * - b : minor
 * - c : revision
 * This group contains all macros related to the VPU v3 driver version.
 * @{
 */

#define VPU_V3_VERSION_MAJOR 3
#define VPU_V3_VERSION_MINOR 8
#define VPU_V3_VERSION_REV 4

#define str(s) #s
#define stringify(s) str(s)

/**
 * @def VPU_V3_VERSION_STRING
 * @brief String representation of the VPU v3 driver version.
 */
#define VPU_V3_VERSION_STRING \
			"v" \
			stringify(VPU_V3_VERSION_MAJOR) "." \
			stringify(VPU_V3_VERSION_MINOR) "." \
			stringify(VPU_V3_VERSION_REV)

/**
 * @def VPU_V3_DRIVER_VERSION
 * @brief Macro for the VPU v3 driver version string.
 */
#define VPU_V3_DRIVER_VERSION VPU_V3_VERSION_STRING

/** @} */

#endif // TCC_VPU_V3_VERSION_H
