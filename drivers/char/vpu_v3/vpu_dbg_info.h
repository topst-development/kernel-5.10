/* SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0 */
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#ifndef VPU_DBG_INFO__H
#define VPU_DBG_INFO__H

#include "vpu_comm.h"

void vpudebug_attr_init(void);
void vpudebug_attr_deinit(void);

// VPU memtrace getter/setter functions
int get_memtrace_enable(void);
void set_memtrace_enable(int value);
int get_memtrace_show_block(void);
void set_memtrace_show_block(int value);

#endif//VPU_DBG_INFO__H
