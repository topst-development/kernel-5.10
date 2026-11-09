// SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#include "vpu_comm.h"
#include "vpu_memtrace.h"
#include "vpu_dbg.h"
#include "vpu_dbg_info.h"

#define ENABLE_MEM_TRACE

#define LIKELY(x)       		__builtin_expect((x), 1)
#define UNLIKELY(x)     		__builtin_expect((x), 0)

#define dlog_mem(msg...)		V_DBG(VPU_DBG_MEMORY, "[VPU_MEMTRACE][INFO]:" msg)
#define err_mem(msg...)			V_DBG(VPU_DBG_MEMORY, "[VPU_MEMTRACE][ERR]:" msg)
#define MEM_LOCK(m)				do { mutex_lock(m);	} while (0)
#define MEM_UNLOCK(m)			do { mutex_unlock(m); } while (0)

#define MEM_ALLOC(size)			kzalloc(size, GFP_KERNEL)
#define MEM_FREE(ptr)			kfree(ptr)

DEFINE_MUTEX(m_mutex);

#define MAX_FUNC_NAME_SIZE	256
//================================================================
// Linked List for Memory Checker
//================================================================
typedef struct MemoryBlock {
	struct MemoryBlock *prev;
	struct MemoryBlock *next;

	char function[MAX_FUNC_NAME_SIZE];
	int line;
	int size;
	long address;
} MemoryBlock_t;

#if defined(ENABLE_MEM_TRACE)
static MemoryBlock_t *MEM_HEAD = INITIAL_NULL;
static MemoryBlock_t *MEM_TAIL = INITIAL_NULL;
#endif //#if defined(ENABLE_MEM_TRACE)

static atomic_t block_count = ATOMIC_INIT(0);

#if defined(ENABLE_MEM_TRACE)
static void BlockPrint(void)
{
	MemoryBlock_t *tmp = MEM_HEAD;
	dlog_mem("-------------------------------");
	while (tmp) {
		dlog_mem("block:%p, ptr:0x%lx, size:%d, func:%s, line:%d",
			 tmp, (unsigned long)tmp->address, tmp->size, tmp->function, tmp->line);
		tmp = tmp->next;
	}
	dlog_mem("-------------------------------");
}

static void BlockAlloc(long address, int size, const char *function, int line)
{
	MemoryBlock_t *block = MEM_ALLOC(sizeof(MemoryBlock_t));

	if (block != NULL) {
		block->address = address;
		block->size = size;
		snprintf(block->function, MAX_FUNC_NAME_SIZE, "%s", function);

		block->line = line;
		block->prev = NULL;
		block->next = NULL;

		if (UNLIKELY(MEM_HEAD == NULL)) {
			MEM_HEAD = block;
			MEM_TAIL = MEM_HEAD;
		} else {
			block->prev = MEM_TAIL;
			MEM_TAIL->next = block;
			MEM_TAIL = block;
		}

		if (get_memtrace_show_block() == 1) {
			dlog_mem(">>>ALLOC ptr:0x%lx, size:%d, func:%s, line:%d", (unsigned long)block->address, block->size, block->function, block->line);
		}
	} else {
		err_mem("kzalloc failed, call from:%s:%d", function, line);
	}
}

static int BlockFree(long address)
{
	int free_count = 0;
	MemoryBlock_t *tmp = MEM_HEAD;

	while (tmp) {
		if (tmp->address == address) {
			if (tmp == MEM_TAIL) {
				MEM_TAIL = tmp->prev;
				//DBG("<<<< move TAIL to prev, %p", MEM_TAIL);
			}

			if (tmp == MEM_HEAD) {
				MEM_HEAD = tmp->next;
				//DBG(">>>> move HEAD to next, %p", MEM_HEAD);
			}

			if (tmp->prev)
				tmp->prev->next = tmp->next;

			if (tmp->next)
				tmp->next->prev = tmp->prev;

			if (get_memtrace_show_block() == 1) {
				dlog_mem(">>>DEL ptr:0x%lx, size:%d, func:%s, line:%d", (unsigned long)tmp->address, tmp->size, tmp->function, tmp->line);
			}

			MEM_FREE(tmp);
			tmp = NULL;
			free_count = 1; // one memory freed
			break;
		} else {
			tmp = tmp->next;
		}
	}

	if (get_memtrace_show_block() == 1) {
		BlockPrint();
	}

	return free_count;
}

#define MAX_DISPLAY_LOG	30

static void BlockCheck(int *alloc_size, int *alloc_count, bool bDisplayLog)
{
	int count = 0;
	int size = 0;
	MemoryBlock_t *tmp = MEM_HEAD;

	if (bDisplayLog) {
		dlog_mem("--------------------------------------------------------------------------------------------------");
	}

	while (tmp) {
		if ((count < (MAX_DISPLAY_LOG)) && (bDisplayLog == true)) {
			dlog_mem(">>>ALLOC ptr:0x%lx, size:%d, func:%s, line:%d", (unsigned long)tmp->address, tmp->size, tmp->function, tmp->line);
		}

		count++;
		size += tmp->size;
		tmp = (MemoryBlock_t *)tmp->next;
	}

	if (alloc_size) {
		*alloc_size = size;
	}

	if (alloc_count) {
		*alloc_count = count;
	}

	if (bDisplayLog) {
		if (count >= MAX_DISPLAY_LOG) {
			dlog_mem(">>> leack count is greater than %d", MAX_DISPLAY_LOG);
		}

		dlog_mem("--------------------------------------------------------------------------------------------------");
	}
}

void VPU_memtrace_cleanup(void)
{
	MemoryBlock_t *tmp = MEM_HEAD;
	MemoryBlock_t *next;
	int leaked_count = 0;
	int leaked_size = 0;

	MEM_LOCK(&m_mutex);

	while (tmp) {
		next = tmp->next;
		leaked_count++;
		leaked_size += tmp->size;

		if (leaked_count <= 30) {
			err_mem(">>>check ptr:0x%lx, size:%d, func:%s, line:%d",
				tmp->address, tmp->size, tmp->function, tmp->line);
		}

		MEM_FREE(tmp);
		tmp = next;
	}

	if (leaked_count > 0) {
		err_mem("total memory remaining: %d blocks, %d bytes", leaked_count, leaked_size);
		if (leaked_count > 30) {
			err_mem("(Only first 30 leaks shown)");
		}
	}

	MEM_HEAD = NULL;
	MEM_TAIL = NULL;
	MEM_UNLOCK(&m_mutex);
}
#else
void VPU_memtrace_cleanup(void)
{
	dlog_mem("not enabled memory trace");
}
#endif //ENABLE_MEM_TRACE


void *KALLOC(size_t size, const char *func_str, int func_line)
{
	void *this_ptr = NULL;
	this_ptr = MEM_ALLOC(size);

#ifdef ENABLE_MEM_TRACE
	if (get_memtrace_enable() == 1) {
		MEM_LOCK(&m_mutex);
		if (this_ptr) {
			BlockAlloc((long)this_ptr, size, func_str, func_line);
		}
		MEM_UNLOCK(&m_mutex);
	}
#endif

	if (this_ptr != NULL) {
		atomic_inc(&block_count);
	}

	return this_ptr;
}

void KFREE(void *ptr, const char *func_str, int line)
{
	int should_free = 1;

	if (ptr) {
#ifdef ENABLE_MEM_TRACE
		if (get_memtrace_enable() == 1) {
			int free_cnt = 0;

			MEM_LOCK(&m_mutex);
			free_cnt = BlockFree((long)ptr);
			MEM_UNLOCK(&m_mutex);

			if (free_cnt == 0) {
				err_mem(">>>> pointer not in trace list, ptr:%p at %s:%d",
					ptr, func_str, line);
				dump_stack();
				should_free = 0;
			}
		}
#endif
		if (should_free) {
			MEM_FREE(ptr);
			if (atomic_read(&block_count) > 0) {
				atomic_dec(&block_count);
			}
		}
	}
}

int VPU_mem_usage(void)
{
	dlog_mem("VPU alloc count:%d", atomic_read(&block_count));

#ifdef ENABLE_MEM_TRACE
	if (get_memtrace_enable() == 1) {
		int alloc_count = 0;
		int alloc_size = 0;

		MEM_LOCK(&m_mutex);
		BlockCheck(&alloc_size, &alloc_count, true);
		MEM_UNLOCK(&m_mutex);

		dlog_mem("-------------------------------------------------------------------------------------");
		dlog_mem("memory usage : nb_alloc:%d, %d byte", alloc_count, alloc_size);
		dlog_mem("-------------------------------------------------------------------------------------");
		return alloc_count;
	}

	return atomic_read(&block_count);
#else
	return atomic_read(&block_count);
#endif
}

int VPU_get_alloc_count(void)
{
#ifdef ENABLE_MEM_TRACE
	if (get_memtrace_enable() == 1) {
		int alloc_count = 0;
		int alloc_size = 0;

		MEM_LOCK(&m_mutex);
		BlockCheck(&alloc_size, &alloc_count, false);
		MEM_UNLOCK(&m_mutex);
		return alloc_count;
	}

	return atomic_read(&block_count);
#else
	return atomic_read(&block_count);
#endif
}

EXPORT_SYMBOL(KALLOC);
EXPORT_SYMBOL(KFREE);
EXPORT_SYMBOL(VPU_mem_usage);
EXPORT_SYMBOL(VPU_get_alloc_count);
EXPORT_SYMBOL(VPU_memtrace_cleanup);
