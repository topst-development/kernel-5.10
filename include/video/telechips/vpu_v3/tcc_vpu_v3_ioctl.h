/* SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0 */
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#ifndef TCC_VPU_V3_IOCTL_H
#define TCC_VPU_V3_IOCTL_H

#include <linux/ioctl.h>

#define VPU_V3_IOWR(base, num)	((base) + (num))

#define VPU_V3_IO_COM	100	// Base command number for common VPU v3 IOCTLs
#define VPU_V3_IO_DEC	200	// Base command number for VPU v3 decoder IOCTLs
#define VPU_V3_IO_ENC	300	// Base command number for VPU v3 encoder IOCTLs

#define KERNEL_OFFSET  0x10000	// Offset value for kernel-space IOCTL commands

/**
 * @defgroup VPU_V3_Common_IOCTLS VPU v3 Common IOCTLs
 * @brief IOCTL command macros for common VPU v3 operations.
 * @{
 */
//vpu v3 common i/o
#define VPU_V3_COM_BASE				    VPU_V3_IOWR(VPU_V3_IO_COM, 0)   // Base common operation
#define VPU_V3_GET_DRV_VERSION_SYNC		VPU_V3_IOWR(VPU_V3_IO_COM, 1)   // Get VPU driver version
#define VPU_V3_GET_CAPABILITY_SYNC		VPU_V3_IOWR(VPU_V3_IO_COM, 2)   // Get VPU capability info
/** @} */

/**
 * @defgroup VPU_V3_Decoder_IOCTLS VPU v3 Decoder IOCTLs
 * @brief IOCTL command macros for VPU v3 decoder operations.
 * @{
 */
//vpu v3 decoder i/o
#define VDEC_V3_BASE					VPU_V3_IOWR(VPU_V3_IO_DEC, 0)   // Base decoder operation
#define VDEC_V3_INIT					VPU_V3_IOWR(VPU_V3_IO_DEC, 1)   // Initialize decoder
#define VDEC_V3_INIT_RESULT			    VPU_V3_IOWR(VPU_V3_IO_DEC, 2)   // Get decoder init result
#define VDEC_V3_SEQ_HEADER				VPU_V3_IOWR(VPU_V3_IO_DEC, 3)   // Process decoder sequence header
#define VDEC_V3_SEQ_HEADER_RESULT		VPU_V3_IOWR(VPU_V3_IO_DEC, 4)   // Get decoder seq header result
#define VDEC_V3_DECODE					VPU_V3_IOWR(VPU_V3_IO_DEC, 5)   // Decode a frame
#define VDEC_V3_DECODE_RESULT			VPU_V3_IOWR(VPU_V3_IO_DEC, 6)   // Get decode result
#define VDEC_V3_BUF_CLEAR				VPU_V3_IOWR(VPU_V3_IO_DEC, 7)   // Clear decoder buffer
#define VDEC_V3_BUF_CLEAR_RESULT		VPU_V3_IOWR(VPU_V3_IO_DEC, 8)   // Get buffer clear result
#define VDEC_V3_DRAIN					VPU_V3_IOWR(VPU_V3_IO_DEC, 9)   // Drain decoder buffer
#define VDEC_V3_DRAIN_RESULT			VPU_V3_IOWR(VPU_V3_IO_DEC, 10)  // Get drain result
#define VDEC_V3_FLUSH					VPU_V3_IOWR(VPU_V3_IO_DEC, 11)  // Flush decoder buffer
#define VDEC_V3_FLUSH_RESULT			VPU_V3_IOWR(VPU_V3_IO_DEC, 12)  // Get flush result
#define VDEC_V3_CLOSE					VPU_V3_IOWR(VPU_V3_IO_DEC, 13)  // Close decoder
#define VDEC_V3_CLOSE_RESULT			VPU_V3_IOWR(VPU_V3_IO_DEC, 14)  // Get close result
#define VDEC_V3_REG_FRAMEBUFFER		    VPU_V3_IOWR(VPU_V3_IO_DEC, 15)  // Register framebuffers
#define VDEC_V3_REG_FRAMEBUFFER_RESULT	VPU_V3_IOWR(VPU_V3_IO_DEC, 16)  // Get framebuffer reg result
#define VDEC_V3_GET_NEXT_RESULT_SYNC	VPU_V3_IOWR(VPU_V3_IO_DEC, 17)  // Get next decode result sync
#define VDEC_V3_ALLOC_MEMORY_SYNC		VPU_V3_IOWR(VPU_V3_IO_DEC, 18)  // Allocate memory sync for decoder
/** @} */

/**
 * @defgroup VPU_V3_Encoder_IOCTLS VPU v3 Encoder IOCTLs
 * @brief IOCTL command macros for VPU v3 encoder operations.
 * @{
 */
//vpu v3 encoder i/o
#define VENC_V3_BASE					VPU_V3_IOWR(VPU_V3_IO_ENC, 0)  // Base encoder operation
#define VENC_V3_INIT					VPU_V3_IOWR(VPU_V3_IO_ENC, 1)  // Initialize encoder
#define VENC_V3_INIT_RESULT			    VPU_V3_IOWR(VPU_V3_IO_ENC, 2)  // Get encoder init result
#define VENC_V3_PUT_HEADER				VPU_V3_IOWR(VPU_V3_IO_ENC, 3)  // Insert header in encoder
#define VENC_V3_PUT_HEADER_RESULT		VPU_V3_IOWR(VPU_V3_IO_ENC, 4)  // Get header insert result
#define VENC_V3_ENCODE					VPU_V3_IOWR(VPU_V3_IO_ENC, 5)  // Encode a frame
#define VENC_V3_ENCODE_RESULT			VPU_V3_IOWR(VPU_V3_IO_ENC, 6)  // Get encode result
#define VENC_V3_CLOSE					VPU_V3_IOWR(VPU_V3_IO_ENC, 7)  // Close encoder
#define VENC_V3_CLOSE_RESULT			VPU_V3_IOWR(VPU_V3_IO_ENC, 8)  // Get close result
#define VENC_V3_ALLOC_MEMORY_SYNC		VPU_V3_IOWR(VPU_V3_IO_ENC, 9)  // Allocate memory sync for encoder
/** @} */

/**
 * @defgroup VPU_V3_Kernel_IOCTLS VPU v3 Kernel-space IOCTLs
 * @brief IOCTL command macros for VPU v3 operations from kernel space.
 * @{
 */
//Definition of ioctl for calling from kernel space
#define VPU_V3_COM_BASE_KERNEL			        (VPU_V3_IOWR(VPU_V3_COM_BASE + KERNEL_OFFSET, 0))  // Base common op (kernel)
#define VPU_V3_GET_DRV_VERSION_SYNC_KERNEL	    (VPU_V3_COM_BASE_KERNEL + 1)  // Get driver version (kernel)
#define VPU_V3_GET_CAPABILITY_SYNC_KERNEL	    (VPU_V3_COM_BASE_KERNEL + 2)  // Get capability info (kernel)

#define VDEC_V3_BASE_KERNEL				        (VPU_V3_IOWR(VPU_V3_IO_DEC + KERNEL_OFFSET, 0))  // Base decoder op (kernel)
#define VDEC_V3_INIT_KERNEL				        (VDEC_V3_BASE_KERNEL + 1)  // Init decoder (kernel)
#define VDEC_V3_INIT_RESULT_KERNEL		        (VDEC_V3_BASE_KERNEL + 2)  // Get decoder init result (kernel)
#define VDEC_V3_SEQ_HEADER_KERNEL		        (VDEC_V3_BASE_KERNEL + 3)  // Process seq header (kernel)
#define VDEC_V3_SEQ_HEADER_RESULT_KERNEL	    (VDEC_V3_BASE_KERNEL + 4)  // Get seq header result (kernel)
#define VDEC_V3_DECODE_KERNEL			        (VDEC_V3_BASE_KERNEL + 5)  // Decode frame (kernel)
#define VDEC_V3_DECODE_RESULT_KERNEL		    (VDEC_V3_BASE_KERNEL + 6)  // Get decode result (kernel)
#define VDEC_V3_BUF_CLEAR_KERNEL		        (VDEC_V3_BASE_KERNEL + 7)  // Clear buffer (kernel)
#define VDEC_V3_BUF_CLEAR_RESULT_KERNEL	        (VDEC_V3_BASE_KERNEL + 8)  // Get buffer clear result (kernel)
#define VDEC_V3_DRAIN_KERNEL			        (VDEC_V3_BASE_KERNEL + 9)  // Drain buffer (kernel)
#define VDEC_V3_DRAIN_RESULT_KERNEL		        (VDEC_V3_BASE_KERNEL + 10)  // Get drain result (kernel)
#define VDEC_V3_FLUSH_KERNEL			        (VDEC_V3_BASE_KERNEL + 11)  // Flush buffer (kernel)
#define VDEC_V3_FLUSH_RESULT_KERNEL		        (VDEC_V3_BASE_KERNEL + 12)  // Get flush result (kernel)
#define VDEC_V3_CLOSE_KERNEL			        (VDEC_V3_BASE_KERNEL + 13)  // Close decoder (kernel)
#define VDEC_V3_CLOSE_RESULT_KERNEL		        (VDEC_V3_BASE_KERNEL + 14)  // Get close result (kernel)
#define VDEC_V3_REG_FRAMEBUFFER_KERNEL	        (VDEC_V3_BASE_KERNEL + 15)  // Register framebuffers (kernel)
#define VDEC_V3_REG_FRAMEBUFFER_RESULT_KERNEL	(VDEC_V3_BASE_KERNEL + 16)  // Get framebuffer reg result (kernel)
#define VDEC_V3_GET_NEXT_RESULT_SYNC_KERNEL	    (VDEC_V3_BASE_KERNEL + 17)  // Get next result sync (kernel)
#define VDEC_V3_ALLOC_MEMORY_SYNC_KERNEL	    (VDEC_V3_BASE_KERNEL + 18)  // Alloc memory sync (kernel)

#define VENC_V3_BASE_KERNEL				    (VPU_V3_IOWR(VPU_V3_IO_ENC + KERNEL_OFFSET, 0))  // Base encoder op (kernel)
#define VENC_V3_INIT_KERNEL				    (VENC_V3_BASE_KERNEL + 1)  // Init encoder (kernel)
#define VENC_V3_INIT_RESULT_KERNEL		    (VENC_V3_BASE_KERNEL + 2)  // Get encoder init result (kernel)
#define VENC_V3_PUT_HEADER_KERNEL		    (VENC_V3_BASE_KERNEL + 3)  // Insert header (kernel)
#define VENC_V3_PUT_HEADER_RESULT_KERNEL	(VENC_V3_BASE_KERNEL + 4)  // Get header insert result (kernel)
#define VENC_V3_ENCODE_KERNEL			    (VENC_V3_BASE_KERNEL + 5)  // Encode frame (kernel)
#define VENC_V3_ENCODE_RESULT_KERNEL		(VENC_V3_BASE_KERNEL + 6)  // Get encode result (kernel)
#define VENC_V3_CLOSE_KERNEL			    (VENC_V3_BASE_KERNEL + 7)  // Close encoder (kernel)
#define VENC_V3_CLOSE_RESULT_KERNEL		    (VENC_V3_BASE_KERNEL + 8)  // Get close result (kernel)
#define VENC_V3_ALLOC_MEMORY_SYNC_KERNEL	(VENC_V3_BASE_KERNEL + 9)  // Alloc memory sync (kernel)
/** @} */

#endif //TCC_VPU_V3_IOCTL_H

