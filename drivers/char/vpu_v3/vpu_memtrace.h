/* SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0 */
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#ifndef VPU_MEMTRACE_H
#define VPU_MEMTRACE_H

void *KALLOC(size_t size, const char *func_str, int func_line);
void KFREE(void *ptr, const char *func_str, int line);

//use this funciton
#define VPU_alloc(size)			KALLOC(size,  __func__, __LINE__)
#define VPU_free(ptr)			KFREE(ptr, __func__, __LINE__)

#define VPU_alloc_no_trace(size)			kzalloc(size, GFP_KERNEL)

//show alloc status, return alloc count
int VPU_mem_usage(void);

//get alloc count
int VPU_get_alloc_count(void);

//cleanup memory trace blocks and report leaks
void VPU_memtrace_cleanup(void);

#endif //VPU_MEMTRACE_H
