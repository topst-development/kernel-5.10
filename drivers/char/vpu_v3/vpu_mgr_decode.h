/* SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0 */
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#ifndef VPU_MGR_DECODE_H
#define VPU_MGR_DECODE_H

#include "vpu_mgr.h"
#include "vpu_internal_type.h"

int vmgr_decode_proc(vpu_mgr_t *mgr_ctx, vpu_cmd_t *cmd);

#if defined(ENABLE_RINGBUFFER_MODE)

int vmgr_ringbuffer_getinfo(vpu_mgr_t *mgr_ctx, vpu_cmd_t *cmd, vpu_drv_info_t *drv_info, vdec_v3_ringbuff_get_info_t *get_info);

int vmgr_ringbuffer_setinfo(vpu_mgr_t *mgr_ctx, vpu_cmd_t *cmd, vpu_drv_info_t *drv_info, vdec_v3_ringbuff_set_info_t *set_info);

int vmgr_ringbuffer_update_write_info(vpu_mgr_t *mgr_ctx, vpu_cmd_t *cmd, vpu_drv_info_t *drv_info, int write_size, int is_flush);

int vmgr_ringbuffer_seqheader_update_next(vpu_mgr_t *mgr_ctx, vpu_cmd_t *cmd, vpu_drv_info_t *drv_info);

int vmgr_ringbuffer_decode_update_next(vpu_mgr_t *mgr_ctx, vpu_cmd_t *cmd, vpu_drv_info_t *drv_info);

void vmgr_ringbuffer_forward_frame_skip(vpu_mgr_t *mgr_ctx, vpu_cmd_t *cmd, vpu_drv_info_t *drv_info);

#endif

int vmgr_dec_decode_update_next_bitstream(vpu_mgr_t *mgr_ctx, vpu_cmd_t *cmd, vpu_drv_info_t *drv_info);


#endif //VPU_MGR_DECODE_H
