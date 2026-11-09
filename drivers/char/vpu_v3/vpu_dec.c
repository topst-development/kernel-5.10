// SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#include "vpu_comm.h"

#if DEFINED_CONFIG_VDEC

#include "vpu_rm.h"
#include "vpu_mem.h"
#include "vpu_memtrace.h"
#include "vpu_dec.h"
#include "vpu_mgr_context.h"
#include "vpu_mgr_common.h"

#define dlog_vdec(msg...)		V_DBG(VPU_DBG_INFO, "[VPU_DEC][INFO]:" msg)
#define detail_vdec(msg...)		V_DBG(VPU_DBG_DETAIL, "[VPU_DEC][DETAIL]:" msg)
#define seq_vdec(msg...)		V_DBG(VPU_DBG_SEQUENCE, "[VPU_DEC][SEQ]: " msg)
#define err_vdec(msg...)		V_DBG(VPU_DBG_ERROR, "[VPU_DEC][ERR]:" msg)

#define DBG(fmt, args...)	do { pr_err_vdec("[DEC][%s:%d]" fmt "\n", __func__, __LINE__, ## args); } while (0)

static bool decoder_map[VPU_DRV_ID_MAX] = {false, };

//for debugging

static const char *vpu_dec_ioctl_invalid = "VPU_INVALID_COMMAND";
static const char *vpu_dec_com_ioctl_name[] = {
	"VPU_V3_COM_BASE",
	"VPU_V3_GET_DRV_VERSION_SYNC",
	"VPU_V3_GET_CAPABILITY_SYNC",
};

static const char *vpu_dec_ioctl_name[] = {
	"VDEC_V3_BASE", //invalid
	"VDEC_V3_INIT",
	"VDEC_V3_INIT_RESULT",
	"VDEC_V3_SEQ_HEADER",
	"VDEC_V3_SEQ_HEADER_RESULT",
	"VDEC_V3_DECODE",
	"VDEC_V3_DECODE_RESULT",
	"VDEC_V3_BUF_CLEAR",
	"VDEC_V3_BUF_CLEAR_RESULT",
	"VDEC_V3_DRAIN",
	"VDEC_V3_DRAIN_RESULT",
	"VDEC_V3_FLUSH",
	"VDEC_V3_FLUSH_RESULT",
	"VDEC_V3_CLOSE",
	"VDEC_V3_CLOSE_RESULT",
	"VDEC_V3_REG_FRAMEBUFFER",
	"VDEC_V3_REG_FRAMEBUFFER_RESULT",
	"VDEC_V3_GET_NEXT_RESULT_SYNC",
	"VDEC_V3_ALLOC_MEMORY_SYNC",
};

//vpu_internal_type.h
//enum vpu_cmd_type to ioctl
static const int vdec_opcode_to_ioctl_map[] = {
	VDEC_V3_INIT, //VPU_CMD_DEC_INIT
	VDEC_V3_SEQ_HEADER, //VPU_CMD_DEC_SEQ_HEADER
	-1, //VPU_CMD_DEC_GET_INFO
	VDEC_V3_REG_FRAMEBUFFER, //VPU_CMD_DEC_REG_FRAME_BUFFER
	-1, //VPU_CMD_DEC_GET_OUTPUT_INFO
	VDEC_V3_DECODE, //VPU_CMD_DEC_DECODE
	VDEC_V3_BUF_CLEAR, //VPU_CMD_DEC_BUF_FLAG_CLEAR
	VDEC_V3_FLUSH, //VPU_CMD_DEC_FLUSH
	VDEC_V3_DRAIN, //VPU_CMD_DEC_DRAIN
	-1, //VPU_CMD_DEC_RING_GET_INFO
	-1, //VPU_CMD_DEC_RING_SET_INFO
	VDEC_V3_CLOSE, //VPU_CMD_DEC_CLOSE
};

static const char *vdec_ioctl_name(const int cmd)
{
	const char *ret_name = NULL;

	if ((cmd > VPU_V3_COM_BASE) && (cmd <= VPU_V3_GET_CAPABILITY_SYNC)) {
		ret_name = vpu_dec_com_ioctl_name[cmd - VPU_V3_COM_BASE];
	} else if ((cmd > VDEC_V3_BASE) && (cmd <= VDEC_V3_ALLOC_MEMORY_SYNC)) {
		ret_name = vpu_dec_ioctl_name[cmd - VDEC_V3_BASE];
	} else {
		ret_name = vpu_dec_ioctl_invalid;
	}

	return ret_name;
}

static bool vdec_is_from_kernel(vpu_dec_drv_t *vdata)
{
	bool from_kernel = false;

	if (vdata->info.is_kernel_call == true) {
		from_kernel = true;
	}

	return from_kernel;
}

static int vdec_add_list(vpu_dec_drv_t *vdata, enum vpu_cmd_type cmd, void *args)
{
	int ret = 0;
	vpu_cmd_t *node = NULL;

	node = vmgr_list_manager_alloc(vdata->mgr_ctx);
	if (node != NULL) {
		node->op_type = vdata->info.op_type;
		node->drv_id = vdata->info.drv_id;
		node->pmap_type = (vputype)vdata->info.pmap_type;
		node->cmd_type = cmd;
		node->cmd_id = vdata->command_id;

		node->handle = vdata->info.handle;
		node->args = args;
		node->result = VPU_RETCODE_SUCCESS;
		node->poll_data = &vdata->drv_poll_data;
		node->drv_info = &vdata->info;

		vdata->command_id++;
		if (vdata->command_id > MAX_COMMAND_ID) {
			vdata->command_id = 0;
		}

		ret = vmgr_list_manager_add(vdata->mgr_ctx, node);
	} else {
		err_vdec("dec-id:%u, cmd node allocation failed!", vdata->info.drv_id);
		ret = (int)-ENOMEM;
	}

	return ret;
}

static void *vdec_cmd_alloc_copy(vpu_dec_drv_t *vdata, void *arg, size_t copySize)
{
	int ret = 0;
	void *pArgs = NULL;

	if ((copySize > 0) && (arg != NULL)) {
		pArgs = VPU_alloc(copySize);
		if (pArgs != NULL) {
			if (vdec_is_from_kernel(vdata) == true) {
				vetc_memcpy(pArgs, arg, copySize, 0);
			} else {
				if (copy_from_user(pArgs, arg, copySize) != 0U) {
					ret = (int)-EFAULT;
				}
			}
		} else {
			ret = (int)-ENOMEM;
		}

		if (ret != 0) {
			if (pArgs != NULL) {
				VPU_free(pArgs);
				pArgs = NULL;
			}
		}
	}

	return pArgs;
}

static int vdec_cmd_put(vpu_dec_drv_t *vdata, enum vpu_cmd_type cmd, void *arg, size_t copySize)
{
	int ret = 0;
	void *pArgs = NULL;

	pArgs = vdec_cmd_alloc_copy(vdata, arg, copySize);
	if (pArgs != NULL) {
		ret = vdec_add_list(vdata, cmd, pArgs);
	} else {
		ret = -1;
	}

	return ret;
}

static vpu_cmd_t *vdec_cmd_get_result(vpu_dec_drv_t *vdata, size_t copySize, enum vpu_cmd_type match_cmd_type)
{
	vpu_cmd_t *cmd_result = NULL;

	cmd_result = vmgr_list_manager_get_result(vdata->mgr_ctx, vdata->info.op_type, vdata->info.drv_id);
	if (cmd_result != NULL) {
		//unmatched command
		if (cmd_result->cmd_type != match_cmd_type) {
			err_vdec("dec_id:%u, unmatched cmd, result_type:(%s)%d, match_type:(%s)%d", vdata->info.drv_id, vmgr_cmd_name(cmd_result->cmd_type), cmd_result->cmd_type, vmgr_cmd_name(match_cmd_type), match_cmd_type);

			VPU_free(cmd_result->args);
			cmd_result->args = NULL;
			VPU_free(cmd_result);
			cmd_result = NULL;
		} else {
			if (cmd_result->args != NULL) {
				//set result
				*((enum vpu_return_code *)cmd_result->args) = cmd_result->result;
				if ((cmd_result->result != VPU_RETCODE_SUCCESS) && (cmd_result->result != VPU_RETCODE_INFO_INSUFFICIENT_DATA) && (cmd_result->result != VPU_RETCODE_CODEC_FINISH)) {
					dlog_vdec("dec_id:%u,  cmd:%s, result:%s (%d)", vdata->info.drv_id, vmgr_cmd_name(cmd_result->cmd_type), vmgr_get_return_name(cmd_result->result), cmd_result->result);
				}
			}
		}
	} else {
		err_vdec("dec_id:%u,  error, no result for %s(%d)", vdata->info.drv_id, vmgr_cmd_name(match_cmd_type), match_cmd_type);
	}

	return cmd_result;
}

static int vdec_cmd_result_to_user(vpu_dec_drv_t *vdata, void *arg, vpu_cmd_t *cmd_result, size_t copySize)
{
	int ret = 0;

	if (ksize(cmd_result->args) < copySize) {
		err_vdec("dec_id:%u, buffer size mismatch! actual:%zu, expected:%zu", vdata->info.drv_id, ksize(cmd_result->args), copySize);
		ret = -EINVAL;
	} else {
		if (vdec_is_from_kernel(vdata) == true) {
			vetc_memcpy(arg, cmd_result->args, copySize, 0);
		} else {
			if (copy_to_user(arg, cmd_result->args, copySize) != 0U) {
				ret = (int)-EFAULT;
				err_vdec("dec_id:%u, error copy to user", vdata->info.drv_id);
			}
		}
	}

	(void)vmgr_list_manager_add_pool(vdata->mgr_ctx, cmd_result);

	return ret;
}

static int vdec_cmd_get_user_result(vpu_dec_drv_t *vdata, void *arg, size_t copySize, enum vpu_cmd_type match_cmd_type)
{
	int ret = 0;
	vpu_cmd_t *cmd_result = NULL;

	cmd_result = vdec_cmd_get_result(vdata, copySize, match_cmd_type);
	if (cmd_result != NULL) {
		ret = vdec_cmd_result_to_user(vdata, arg, cmd_result, copySize);
	} else {
		ret = -EAGAIN;
	}

	return ret;
}

static void vdec_force_close(vpu_dec_drv_t *vdata)
{
	int ret = 0;

	dlog_vdec("dec_id:%u, vdec_force_close, opened:%d, vmgr_get_alive:%d", vdata->info.drv_id, vmgr_get_opened(vdata->mgr_ctx, vdata->info.op_type, vdata->info.drv_id), vmgr_get_alive(vdata->mgr_ctx));
	if ((vmgr_get_opened(vdata->mgr_ctx, vdata->info.op_type, vdata->info.drv_id) == true) && vmgr_get_alive(vdata->mgr_ctx) > 0) {
		int max_count = 100;
		vpu_cmd_t *node = NULL;

		dlog_vdec("dec_id:%u, call vmgr_process_ex", vdata->info.drv_id);

		node = vmgr_list_manager_alloc(vdata->mgr_ctx);

		vmgr_process_ex(vdata->mgr_ctx, node, vdata->info.op_type, vdata->info.drv_id, VPU_CMD_DEC_CLOSE, &ret);

		while (vmgr_get_opened(vdata->mgr_ctx, vdata->info.op_type, vdata->info.drv_id) == true) {
			max_count--;
			msleep(20);

			if (max_count <= 0) {
				break;
			}
		}
	}

}

static int vdec_mmap(struct file *filp, struct vm_area_struct *vma)
{
	int ret = 0;
	vpu_dec_drv_t *vdata = (vpu_dec_drv_t *)filp->private_data;

#if defined(CONFIG_PMAP)
	if (vma->vm_end < vma->vm_start) {
		err_vdec("dec_id:%u, %s :: mmap :: vm_address_range failed : start_addr(%p), end_addr(%p)", vdata->info.drv_id, vdata->dec_shared->misc.name, vma->vm_start, vma->vm_end);
		ret = (int)-EAGAIN;
	} else {
		if (range_is_allowed(vma->vm_pgoff, vma->vm_end - vma->vm_start) < 0) {
			err_vdec("dec_id:%u, %s :: mmap: this address is not allowed", vdata->info.drv_id, vdata->dec_shared->misc.name);
			ret = (int)-EAGAIN;
		}
	}
#endif

	vma->vm_page_prot = vmem_get_pgprot(vma->vm_page_prot, vma->vm_pgoff);
	if (remap_pfn_range(vma, vma->vm_start, vma->vm_pgoff, (vma->vm_end - vma->vm_start), vma->vm_page_prot) != 0) {
		V_DBG(VPU_DBG_ERROR,
			"dec_id:%u, %s :: mmap :: remap_pfn_range failed", vdata->info.drv_id, vdata->dec_shared->misc.name);
		ret = (int)-EAGAIN;
	}

	vma->vm_ops = NULL;
	vetc_vm_flags_set(vma, (VM_IO | VM_DONTEXPAND | VM_PFNMAP));

	return ret;
}

static unsigned int vdec_poll(struct file *filp, poll_table *wait)
{
	unsigned int ret = 0U;
	vpu_dec_drv_t *vdata = (vpu_dec_drv_t *)filp->private_data;

	if (vdata == NULL) {
		ret = (unsigned int)POLLERR | (unsigned int)POLLNVAL;
	} else {
		if (atomic_read(&vdata->drv_poll_data.count) == 0) {
			poll_wait(filp, &(vdata->drv_poll_data.wq), wait);
		}

		if (atomic_read(&vdata->drv_poll_data.count) > 0) {
			atomic_dec(&vdata->drv_poll_data.count);
			ret = (unsigned int)POLLIN;
		}
	}

	return ret;
}

long vdec_poll_2(struct file *filp, int timeout_ms)
{
	long ret = 0;
	unsigned long jtimeout;
	vpu_dec_drv_t *vdata = (vpu_dec_drv_t *)filp->private_data;

	if (vdata == NULL) {
		ret = (long)((unsigned int)POLLERR | (unsigned int)POLLNVAL);
	} else {
		if (timeout_ms < 0) {
			timeout_ms = 0;
		}

		jtimeout = msecs_to_jiffies(timeout_ms);
		if (jtimeout > (unsigned long)LONG_MAX) {
			jtimeout = (unsigned long)LONG_MAX;
		}

		(void) wait_event_interruptible_timeout(vdata->drv_poll_data.wq,
					atomic_read(&vdata->drv_poll_data.count) > 0,
					(long)jtimeout);

		if (atomic_read(&vdata->drv_poll_data.count) > 0) {
			atomic_dec(&vdata->drv_poll_data.count);
			ret = (long)POLLIN;
		}
	}

	//err_vdec("## poll time out, drv_id:%d", vdata->info.drv_id);
	return ret;
}

EXPORT_SYMBOL(vdec_poll_2);

static int vdec_init(vpu_dec_drv_t *vdata)
{
	V_DBG(VPU_DBG_SEQUENCE, "dec_id:%u, %s :: _vdec_open(%d)!!", vdata->info.drv_id, vdata->dec_shared->misc.name);

	vetc_memset(&vdata->drv_poll_data, 0, sizeof(vpu_drv_poll_t), 0);

	init_waitqueue_head(&vdata->drv_poll_data.wq);
	atomic_set(&vdata->drv_poll_data.count, 0);

	vdata->info.op_type = VPU_OP_TYPE_DEC;
	vdata->info.pmap_type = VPU_PMAP_MAX;

	return 0;
}

static int vdec_deinit(vpu_dec_drv_t *vdata)
{
	dlog_vdec("dec_id:%u, clear instance, pmap type:%s(%d)", vdata->info.drv_id, vmgr_get_pmap_name(vdata->info.pmap_type), vdata->info.pmap_type);

	if (vdata->mgr_ctx != NULL) {
		(void)vmgr_wait_drv_cmd_idle(vdata->mgr_ctx, &vdata->info, 10000);

		(void)vdec_force_close(vdata);

		(void)vmem_proc_free_memory((vputype)vdata->info.pmap_type);

		vmem_clear_instance(vdata->info.pmap_type);

		(void)vmgr_deregister(vdata->mgr_ctx, &vdata->info);
	} else {
		err_vdec("dec_id:%u the decoder was not initialized!", vdata->info.drv_id);

		(void)vmem_proc_free_memory((vputype)vdata->info.pmap_type);

		vmem_clear_instance(vdata->info.pmap_type);
	}

	return 0;
}

static enum vpu_pmap_type vdec_assign_pmap_type(vpu_dec_drv_t *vdata, vdec_v3_init_in_t *init_in)
{
	enum vpu_pmap_type pmap_type;

	if (init_in->use_forced_pmap_idx == 1U) {

		int inUse = 0;
		pmap_type = init_in->forced_pmap_idx;
		dlog_vdec("dec_id:%u, vdec get forced maptype:%s(%d)", vmgr_get_pmap_name(pmap_type), pmap_type);

		inUse = vmem_is_index_in_use(pmap_type);
		if (inUse == 1) {
			//already in-use index
			err_vdec("dec_id:%u, forced_pmap_idx:%d, already in-use index", vdata->info.drv_id, init_in->forced_pmap_idx);
			pmap_type = VPU_PMAP_MAX;
		} else if (inUse == 0) {
			int ret = vmem_set_instance(pmap_type);
			if (ret < 0) {
				err_vdec("dec_id:%u, fail to set forced_pmap_idx:%d, ret:%d", vdata->info.drv_id, init_in->forced_pmap_idx, ret);
				pmap_type = VPU_PMAP_MAX;
			} else {
				pmap_type = (enum vpu_pmap_type)ret;
				if (init_in->forced_pmap_idx != pmap_type) {
					err_vdec("dec_id:%u, fail to set forced_pmap_idx:%d, get pmap_type:%d", vdata->info.drv_id, init_in->forced_pmap_idx, pmap_type);
					pmap_type = VPU_PMAP_MAX;
				} else {
					vdata->info.pmap_type = pmap_type;
					dlog_vdec("dec_id:%u, succeed set forced_pmap_idx:%d, get pmap_type:%d", vdata->info.drv_id, init_in->forced_pmap_idx, pmap_type);
				}
			}
		}
	} else {
		int instance_id = (int)vdata->info.drv_id;
		vmem_get_instance(&instance_id);
		pmap_type = (enum vpu_pmap_type)instance_id;
	}

	return pmap_type;
}

static int vdec_register_info(vpu_dec_drv_t *vdata, int force_index)
{
	int ret = 0;

	vetc_mutex_lock(&vdata->dec_shared->shared_mutex);

	vdata->info.ip_type = vmgr_find_ip_type(vdata->info.drv_id, vdata->info.codec_id, vdata->info.op_type, force_index);
	dlog_vdec("dec_id:%u, codec_id:%d, ip_type:%s(%d), force_index:%d", vdata->info.drv_id, vdata->info.codec_id, vmgr_get_ip_name(vdata->info.ip_type), vdata->info.ip_type, force_index);

	if ((vdata->info.ip_type > VPU_IP_UNKNOWN) && (vdata->info.ip_type < VPU_IP_MAX)) {
		vdata->mgr_ctx = vmgr_get_context(vdata->info.ip_type);
		if (vdata->mgr_ctx != NULL) {
			dlog_vdec("dec_id:%u, mgr ctx:%p, ip type:%s", vdata->info.drv_id, vdata->mgr_ctx, vmgr_get_ip_name(vdata->mgr_ctx->each_ip->ip_type));

			if (vmem_get_free_memory((vputype)vdata->info.pmap_type) == 0) {
				ret = (int)-ENOMEM;
			} else {
				vmgr_register(vdata->mgr_ctx, &vdata->info);
			}
		} else {
			ret = (int)-EFAULT;
		}
	} else {
		ret = (int)-EFAULT;
		err_vdec("dec_id:%u, NULL mgr context for ip type:%s", vdata->info.drv_id, vmgr_get_ip_name(vdata->info.ip_type));
	}

	vetc_mutex_unlock(&vdata->dec_shared->shared_mutex);

	return ret;
}

static int vdec_v3_proc_get_drv_version(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_drv_version_t drv_version;
	VPU_DONOTHING(vdata);

	vetc_memset(&drv_version, 0x00, sizeof(vpu_drv_version_t), 0);
	drv_version.major = VPU_V3_VERSION_MAJOR;
	drv_version.minor = VPU_V3_VERSION_MINOR;
	drv_version.revision = VPU_V3_VERSION_REV;

	dlog_vdec("dec_id:%u, driver version v%d.%d.%02d", vdata->info.drv_id, drv_version.major, drv_version.minor, drv_version.revision);

	if (vdec_is_from_kernel(vdata) == true) {
		vetc_memcpy(arg, &drv_version, sizeof(vpu_drv_version_t), 0);
	} else {
		if (copy_to_user(arg, &drv_version, sizeof(vpu_drv_version_t)) != 0U) {
			ret = -EFAULT;
		}
	}

	return ret;
}

static void vdec_v3_get_instance_info(int *max_count, int *avail_count)
{
	int ii;
	int max_alloc_count = 0;
	int available_count = 0;

	for (ii = (int)VPU_PMAP_DEC; ii < (int)VPU_PMAP_ENC; ii++) {
		int avail = 0;

		avail = vrm_check_index_availability(ii);
		if (avail >= 0) {
			max_alloc_count++;

			if (avail > 0) {
				available_count++;
			}
		}
	}

	if (max_count != NULL) {
		*max_count = max_alloc_count;
		dlog_vdec("max alloc count:%d", max_alloc_count);
	}

	if (avail_count != NULL) {
		*avail_count = available_count;
		dlog_vdec("available count:%d", available_count);
	}
}

static int vdec_v3_proc_capability(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_capability_t *vpu_capability = NULL;

	vpu_capability = VPU_alloc(sizeof(vpu_capability_t));
	if (vpu_capability != NULL) {
		int max_count = 0;
		int avail_count = 0;
		unsigned int opened_count = 0U;
		unsigned int decoder_idx;

		vetc_memset(vpu_capability, 0x00, sizeof(vpu_capability_t), 0);
		(void)vmgr_get_capability(VPU_OP_TYPE_DEC, vpu_capability);

		vdec_v3_get_instance_info(&max_count, &avail_count);

		vpu_capability->max_supported_instance = max_count;
		vpu_capability->available_instance = avail_count;

		vetc_mutex_lock(&vdata->dec_shared->shared_mutex);
		for (decoder_idx = 0U; decoder_idx < VPU_DRV_ID_MAX; decoder_idx++) {
			if (decoder_map[decoder_idx] == true) {
				opened_count++;
			}
		}
		vpu_capability->opened_drv = opened_count;
		vetc_mutex_unlock(&vdata->dec_shared->shared_mutex);

		vpu_capability->drv_id = vdata->info.drv_id;

		dlog_vdec("dec_id:%u, max_supported_instance:%d, available_instance:%d, opened_drv:%d", vdata->info.drv_id, max_count, avail_count, opened_count);

		if (vdec_is_from_kernel(vdata) == true) {
			vetc_memcpy(arg, vpu_capability, sizeof(vpu_capability_t), 0);
		} else {
			if (copy_to_user(arg, vpu_capability, sizeof(vpu_capability_t)) != 0U) {
				ret = -EFAULT;
			}
		}

		VPU_free(vpu_capability);
		vpu_capability = NULL;
	} else {
		ret = -EFAULT;
	}

	return ret;
}

static int vdec_v3_proc_init(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	size_t copySize = 0;
	void *pArg = NULL;

	copySize = sizeof(vdec_v3_init_t);
	pArg = vdec_cmd_alloc_copy(vdata, arg, copySize);

	if (pArg != NULL) {
		vdec_v3_init_t *dec_init = (vdec_v3_init_t *)pArg;
		vdec_v3_init_in_t *init_in = &dec_init->input;

		vdata->info.codec_id = init_in->codec_id;
		if ((vdata->info.codec_id > 0) && (vdata->info.codec_id < VCODEC_ID_MAX)) {
			vdata->info.pmap_type = vdec_assign_pmap_type(vdata, init_in);
			dlog_vdec("dec_id:%u, map_type:%s", vdata->info.drv_id, vmgr_get_pmap_name((const int)vdata->info.pmap_type));

			if (vdata->info.pmap_type < VPU_PMAP_MAX) {
				int force_index = -1;
				if ((init_in->enable_force_vpu_ip == 1U) && (init_in->force_vpu_ip_index >= 0)) {
					force_index = init_in->force_vpu_ip_index;
				}

				ret = vdec_register_info(vdata, force_index);
			}

			if (ret == 0) {
				//save init info
				vetc_memcpy(&vdata->info.dec_init_info, init_in, sizeof(vdec_v3_init_in_t), 0);

				if ((init_in->enable_dma_buf_id == 1U) && (init_in->enable_external_bitstream_buffer == 1U) && (init_in->external_bitstream_buf_dma_id > 0)) {
					struct device *dev;
					int mem_ret;
					VPU_PhyMemInfo_t phy_info;

					dev = &vdata->mgr_ctx->pdev->dev;
					mem_ret = 0;
					vetc_memset(&phy_info, 0x00, sizeof(VPU_PhyMemInfo_t), 0);
					phy_info.fd = init_in->external_bitstream_buf_dma_id;
					mem_ret = tcc_mem_dma_buf_to_pmap(dev, &phy_info);
					if (mem_ret == 0) {
						init_in->external_bitstream_buf_addr[VPU_PA] = phy_info.phys;
						dlog_vdec("dec_id:%u, external_bitstream_buf_dma_id:%d, phys:0x%llx, size:0x%zx",
							    vdata->info.drv_id, init_in->external_bitstream_buf_dma_id,
							    (unsigned long long)init_in->external_bitstream_buf_addr[VPU_PA], phy_info.size);
					} else {
						err_vdec("dec_id:%u, Failed to convert external_bitstream_buf_dma_id:%d to pmap, ret=%d",
							 vdata->info.drv_id, init_in->external_bitstream_buf_dma_id, mem_ret);
						ret = -1;
					}
				}

				if (ret == 0) {
					ret = vdec_add_list(vdata, VPU_CMD_DEC_INIT, pArg);
				} else {
					VPU_free(pArg);
					pArg = NULL;
				}
			} else {
				VPU_free(pArg);
				pArg = NULL;
			}
		} else {
			err_vdec("dec_id:%u, invalid codec_id:%u", vdata->info.drv_id, vdata->info.codec_id);
			ret = -EINVAL;
		}
	}

	return ret;
}

static int vdec_v3_proc_init_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_cmd_t *cmd_result = NULL;

	cmd_result = vdec_cmd_get_result(vdata, sizeof(vdec_v3_init_t), VPU_CMD_DEC_INIT);
	if (cmd_result != NULL) {
		if (vdata->info.dec_init_info.enable_dma_buf_id == 1) {
			vdec_v3_init_t *cmd_init = cmd_result->args;
			vdec_v3_init_out_t *cmd_init_out = &cmd_init->output;
			VPU_PhyMemInfo_t mem_info;

			mem_info.phys = (unsigned long)cmd_init_out->next_bitstream_buf_addr[VPU_PA];
			mem_info.size = VPU_ALIGN_UP(cmd_init_out->next_bitstream_buf_size, 4096);

			cmd_init_out->next_bitstream_buf_dma_id = -1;

			if (mem_info.size != 0) {
				ret = tcc_mem_create_dma_buf(&mem_info);
				if (ret == 0) {
					cmd_init_out->next_bitstream_buf_dma_id = mem_info.fd;
				}
			}

			mem_info.phys = (unsigned long)cmd_init_out->userdata_buf_addr[VPU_PA];
			mem_info.size = VPU_ALIGN_UP(cmd_init_out->userdata_buf_size, 4096);

			cmd_init_out->userdata_buf_dma_id = -1;

			if (mem_info.size != 0) {
				ret = tcc_mem_create_dma_buf(&mem_info);
				if (ret == 0) {
					cmd_init_out->userdata_buf_dma_id = mem_info.fd;
				}
			}
		}

		ret = vdec_cmd_result_to_user(vdata, arg, cmd_result, sizeof(vdec_v3_init_t));
	} else {
		ret = -EAGAIN;
	}

	return ret;
}

static int vdec_v3_proc_seqheader(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	size_t copySize = 0;
	void *pArg = NULL;

	copySize = sizeof(vdec_v3_seqheader_t);

	pArg = vdec_cmd_alloc_copy(vdata, arg, copySize);
	if (pArg != NULL) {
		vdec_v3_seqheader_t *seqheader = (vdec_v3_seqheader_t *)pArg;
		vdec_v3_seqheader_in_t *seqheader_in = &seqheader->input;

		// Convert DMA-BUF ID to physical address if enabled
		if ((vdata->info.dec_init_info.enable_dma_buf_id == 1U) && (seqheader_in->bitstream_buf_dma_id > 0)) {
			struct device *dev;
			int mem_ret;
			VPU_PhyMemInfo_t phy_info;

			dev = &vdata->mgr_ctx->pdev->dev;
			vetc_memset(&phy_info, 0x00, sizeof(VPU_PhyMemInfo_t), 0);
			phy_info.fd = seqheader_in->bitstream_buf_dma_id;
			mem_ret = tcc_mem_dma_buf_to_pmap(dev, &phy_info);

			if (mem_ret == 0) {
				seqheader_in->bitstream_addr[VPU_PA] = phy_info.phys;
				seqheader_in->bitstream_addr[VPU_KVA] = 0;
				detail_vdec("dec_id:%u, bitstream_buf_dma_id:%d -> phys:0x%llx/0x%llx, buffer size:0x%zx, write size:%u(0x%x)",
					vdata->info.drv_id, seqheader_in->bitstream_buf_dma_id,
					(unsigned long long)seqheader_in->bitstream_addr[VPU_PA],
					(unsigned long long)seqheader_in->bitstream_addr[VPU_KVA], phy_info.size, seqheader_in->bitstream_size, seqheader_in->bitstream_size);
			} else {
				err_vdec("dec_id:%u, Failed to convert bitstream_buf_dma_id:%d, ret=%d",
					vdata->info.drv_id, seqheader_in->bitstream_buf_dma_id, mem_ret);
				ret = -1;
			}
		}

		if (ret == 0) {
			ret = vdec_add_list(vdata, VPU_CMD_DEC_SEQ_HEADER, pArg);
		} else {
			VPU_free(pArg);
			pArg = NULL;
		}
	} else {
		ret = -1;
	}

	return ret;
}

static int vdec_v3_proc_seqheader_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_cmd_t *cmd_result = NULL;

	cmd_result = vdec_cmd_get_result(vdata, sizeof(vdec_v3_seqheader_t), VPU_CMD_DEC_SEQ_HEADER);
	if (cmd_result != NULL) {
		if (vdata->info.dec_init_info.enable_dma_buf_id == 1) {
			vdec_v3_seqheader_t *cmd_seqheader = cmd_result->args;
			vdec_v3_seqheader_out_t *cmd_seqheader_out = &cmd_seqheader->output;
			VPU_PhyMemInfo_t mem_info;

			mem_info.phys = (unsigned long)cmd_seqheader_out->next_bitstream_buf_addr[VPU_PA];
			mem_info.size = VPU_ALIGN_UP(cmd_seqheader_out->next_bitstream_buf_size, 4096);

			cmd_seqheader_out->next_bitstream_buf_dma_id = -1;
			cmd_seqheader_out->next_bitstream_buf_offset = 0;

			if (mem_info.size != 0) {
				ret = tcc_mem_create_dma_buf(&mem_info);
				if (ret == 0) {
					cmd_seqheader_out->next_bitstream_buf_dma_id = mem_info.fd;

					// Calculate offset from base buffer address
					if (vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA] != 0) {
						if (cmd_seqheader_out->next_bitstream_buf_addr[VPU_PA] >= vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA]) {
							cmd_seqheader_out->next_bitstream_buf_offset =
								(unsigned int)(cmd_seqheader_out->next_bitstream_buf_addr[VPU_PA] - vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA]);
						} else {
							cmd_seqheader_out->next_bitstream_buf_offset = 0;
						}
						detail_vdec("dec_id:%u, seqheader offset:0x%x, base_pa:0x%llx, next_pa:0x%llx, dma_id:%d, size:0x%lx",
							vdata->info.drv_id, cmd_seqheader_out->next_bitstream_buf_offset,
							(unsigned long long)vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA],
							(unsigned long long)cmd_seqheader_out->next_bitstream_buf_addr[VPU_PA],
							cmd_seqheader_out->next_bitstream_buf_dma_id, mem_info.size);
					} else {
						detail_vdec("dec_id:%u, seqheader next_bitstream_buf_dma_id:%d, phys:0x%lx, size:0x%lx",
							vdata->info.drv_id, cmd_seqheader_out->next_bitstream_buf_dma_id, mem_info.phys, mem_info.size);
					}
				}
			}
		}

		ret = vdec_cmd_result_to_user(vdata, arg, cmd_result, sizeof(vdec_v3_seqheader_t));
	} else {
		ret = -EAGAIN;
	}
	return ret;
}

static int vdec_v3_proc_decode(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	size_t copySize = 0;
	void *pArg = NULL;

	copySize = sizeof(vdec_v3_decode_t);

	pArg = vdec_cmd_alloc_copy(vdata, arg, copySize);
	if (pArg != NULL) {
		vdec_v3_decode_t *decode = (vdec_v3_decode_t *)pArg;
		vdec_v3_decode_in_t *decode_in = &decode->input;

		// Convert DMA-BUF IDs to physical addresses if enabled
		if (vdata->info.dec_init_info.enable_dma_buf_id == 1U) {
			struct device *dev;
			int mem_ret;
			VPU_PhyMemInfo_t phy_info;

			dev = &vdata->mgr_ctx->pdev->dev;

			// Convert primary bitstream DMA-BUF ID
			if (decode_in->bitstream_dma_id > 0) {
				vetc_memset(&phy_info, 0x00, sizeof(VPU_PhyMemInfo_t), 0);
				phy_info.fd = decode_in->bitstream_dma_id;
				mem_ret = tcc_mem_dma_buf_to_pmap(dev, &phy_info);

				if (mem_ret == 0) {
					decode_in->bitstream_addr[VPU_PA] = phy_info.phys;
					decode_in->bitstream_addr[VPU_KVA] = 0;

					detail_vdec("dec_id:%u, bitstream_dma_id:%d -> phys:0x%llx/0x%llx, buffer size:0x%zx, write size:%u(0x%x)",
						vdata->info.drv_id, decode_in->bitstream_dma_id,
						(unsigned long long)decode_in->bitstream_addr[VPU_PA],
						(unsigned long long)decode_in->bitstream_addr[VPU_KVA], phy_info.size, decode_in->bitstream_size, decode_in->bitstream_size);
				} else {
					err_vdec("dec_id:%u, Failed to convert bitstream_dma_id:%d, ret=%d",
						vdata->info.drv_id, decode_in->bitstream_dma_id, mem_ret);
					ret = -1;
				}
			}

			// Convert secondary bitstream DMA-BUF ID
			if ((ret == 0) && (decode_in->bitstream_dma_id_2 > 0)) {
				vetc_memset(&phy_info, 0x00, sizeof(VPU_PhyMemInfo_t), 0);
				phy_info.fd = decode_in->bitstream_dma_id_2;
				mem_ret = tcc_mem_dma_buf_to_pmap(dev, &phy_info);

				if (mem_ret == 0) {
					decode_in->bitstream_addr_2[VPU_PA] = phy_info.phys;
					decode_in->bitstream_addr_2[VPU_KVA] = 0;
					detail_vdec("dec_id:%u, bitstream_dma_id_2:%d -> phys:0x%llx/0x%llx, buffer size:0x%zx, write size:%u(0x%x)",
						vdata->info.drv_id, decode_in->bitstream_dma_id_2,
						(unsigned long long)decode_in->bitstream_addr_2[VPU_PA],
						(unsigned long long)decode_in->bitstream_addr_2[VPU_KVA], phy_info.size, decode_in->bitstream_size_2, decode_in->bitstream_size_2);
				} else {
					err_vdec("dec_id:%u, Failed to convert bitstream_dma_id_2:%d, ret=%d",
						vdata->info.drv_id, decode_in->bitstream_dma_id_2, mem_ret);
					ret = -1;
				}
			}
		}

		if (ret == 0) {
			ret = vdec_add_list(vdata, VPU_CMD_DEC_DECODE, pArg);
		} else {
			VPU_free(pArg);
			pArg = NULL;
		}
	} else {
		ret = -1;
	}

	return ret;
}

// Helper function to create DMA-BUF for a single plane
static int create_plane_dma_buf(vpu_dec_drv_t *vdata,
				vdec_v3_decode_out_t *dec_output,
				enum vpu_component comp_idx,
				unsigned long size,
				const char *plane_name)
{
	VPU_PhyMemInfo_t mem_info;
	int ret = 0;

	vetc_memset(&mem_info, 0x00, sizeof(VPU_PhyMemInfo_t), 0);
	mem_info.phys = (unsigned long)dec_output->display_out[VPU_PA][comp_idx];
	mem_info.size = VPU_ALIGN_UP(size, 4096);

	if ((mem_info.size != 0) && (mem_info.phys != 0)) {
		ret = tcc_mem_create_dma_buf(&mem_info);
		detail_vdec("dec_id:%u, %s plane create_dma_buf: ret=%d, fd=%d",
			    vdata->info.drv_id, plane_name, ret, mem_info.fd);
		if (ret == 0) {
			dec_output->display_out_dma_id[comp_idx] = mem_info.fd;
		}
	} else {
		detail_vdec("dec_id:%u, %s plane skipped: size=%lu, phys=0x%lx",
			    vdata->info.drv_id, plane_name, mem_info.size, mem_info.phys);
		ret = 0;  // Not an error, just skip
	}

	return ret;
}

static int vdec_v3_proc_mapconv_dma_buf_id(vpu_dec_drv_t *vdata, vdec_v3_decode_out_t *dec_output)
{
	vdec_v3_mapconv_info_t *mapconv_info = &dec_output->out_info.disp_map_conv_info;
	VPU_PhyMemInfo_t mem_info;
	unsigned long compressed_y_size = 0UL;
	unsigned long compressed_cb_size = 0UL;
	unsigned long fbc_y_table_size = 0UL;
	unsigned long fbc_c_table_size = 0UL;
	unsigned long total_size = 0UL;
	unsigned long current_offset = 0UL;
	int ret = 0;

	// Get compressed buffer sizes from mapconv_info
	fbc_y_table_size = (unsigned long)mapconv_info->compression_table_luma_size;
	fbc_c_table_size = (unsigned long)mapconv_info->compression_table_chroma_size;

	// Calculate compressed Y/Cb buffer sizes
	// Compressed Y: from compressed_y PA to fbc_y_offset PA
	if (mapconv_info->fbc_y_offset_addr[VPU_PA] > mapconv_info->compressed_y[VPU_PA]) {
		compressed_y_size = (unsigned long)(mapconv_info->fbc_y_offset_addr[VPU_PA] - mapconv_info->compressed_y[VPU_PA]);
	}

	// Compressed Cb: from compressed_cb PA to fbc_c_offset PA
	if (mapconv_info->fbc_c_offset_addr[VPU_PA] > mapconv_info->compressed_cb[VPU_PA]) {
		compressed_cb_size = (unsigned long)(mapconv_info->fbc_c_offset_addr[VPU_PA] - mapconv_info->compressed_cb[VPU_PA]);
	}

	// Calculate total size (aligned to 4K for each component)
	total_size = VPU_ALIGN_UP(compressed_y_size, 4096) +
				VPU_ALIGN_UP(compressed_cb_size, 4096) +
				VPU_ALIGN_UP(fbc_y_table_size, 4096) +
				VPU_ALIGN_UP(fbc_c_table_size, 4096);

	detail_vdec("dec_id:%u, MAPCONV sizes - Y:%lu, Cb:%lu, FBC_Y_tbl:%lu, FBC_C_tbl:%lu, total:%lu",
		vdata->info.drv_id, compressed_y_size, compressed_cb_size,
		fbc_y_table_size, fbc_c_table_size, total_size);

	// Initialize mapconv DMA-BUF ID
	mapconv_info->mapconv_dma_id = -1;
	mapconv_info->dmabuff_offset_info[0] = 0;
	mapconv_info->dmabuff_offset_info[1] = 0;
	mapconv_info->dmabuff_offset_info[2] = 0;
	mapconv_info->dmabuff_offset_info[3] = 0;

	if (total_size > 0 && mapconv_info->compressed_y[VPU_PA] != 0) {
		// Create single DMA-BUF for all mapconv buffers
		mem_info.phys = (unsigned long)mapconv_info->compressed_y[VPU_PA];
		mem_info.size = total_size;

		ret = tcc_mem_create_dma_buf(&mem_info);
		detail_vdec("dec_id:%u, MAPCONV create_dma_buf: ret=%d, fd=%d, phys=0x%lx, size=%lu",
			vdata->info.drv_id, ret, mem_info.fd, mem_info.phys, mem_info.size);

		if (ret == 0) {
			mapconv_info->mapconv_dma_id = mem_info.fd;

			// Calculate offsets for each buffer
			// [0]: compressed_y offset (always 0, base address)
			mapconv_info->dmabuff_offset_info[0] = 0;
			current_offset += VPU_ALIGN_UP(compressed_y_size, 4096);

			// [1]: compressed_cb offset
			mapconv_info->dmabuff_offset_info[1] = (unsigned int)current_offset;
			current_offset += VPU_ALIGN_UP(compressed_cb_size, 4096);

			// [2]: fbc_y_offset_addr offset
			mapconv_info->dmabuff_offset_info[2] = (unsigned int)current_offset;
			current_offset += VPU_ALIGN_UP(fbc_y_table_size, 4096);

			// [3]: fbc_c_offset_addr offset
			mapconv_info->dmabuff_offset_info[3] = (unsigned int)current_offset;

			detail_vdec("dec_id:%u, MAPCONV offsets - Y:0x%x, Cb:0x%x, FBC_Y_tbl:0x%x, FBC_C_tbl:0x%x",
				vdata->info.drv_id,
				mapconv_info->dmabuff_offset_info[0],
				mapconv_info->dmabuff_offset_info[1],
				mapconv_info->dmabuff_offset_info[2],
				mapconv_info->dmabuff_offset_info[3]);
		}
	} else {
		detail_vdec("dec_id:%u, MAPCONV skipped: total_size=%lu, compressed_y_pa=0x%llx",
			vdata->info.drv_id, total_size, mapconv_info->compressed_y[VPU_PA]);
		ret = -1;
	}

	return ret;
}

static int vdec_v3_proc_decode_result_set_dma_buf_id(vpu_dec_drv_t *vdata, vdec_v3_decode_out_t *dec_output)
{
	vpu_drv_info_t *drv_info = NULL;
	vdec_v3_output_info_t *out_info = NULL;
	VPU_PhyMemInfo_t mem_info;

	int ret = 0;
	unsigned long y_size = 0UL;
	unsigned long cb_size = 0UL;
	unsigned long cr_size = 0UL;
	bool is_linear_format = false;

	unsigned int y_stride;
	unsigned int y_height;
	unsigned int uv_stride;
	unsigned int uv_height;

	drv_info = &vdata->info;
	out_info = &dec_output->out_info;

	// Initialize all DMA-BUF IDs to -1
	dec_output->display_out_dma_id[VPU_COMP_Y] = -1;
	dec_output->display_out_dma_id[VPU_COMP_U] = -1;
	dec_output->display_out_dma_id[VPU_COMP_V] = -1;

	if ((drv_info != NULL) && (out_info->display_idx >= 0)) {
		switch (drv_info->dec_init_info.output_format) {
		case VPU_OUTPUT_LINEAR_YUV420:
		case VPU_OUTPUT_LINEAR_10_TO_8_BIT_YUV420:
			is_linear_format = true;
			if (drv_info->initial_info.bitdepth == 8) { // 8 bit
				y_stride = (out_info->dma_buf_align_width > 0) ? out_info->dma_buf_align_width : out_info->display_width;
				y_height = out_info->display_height;

				uv_stride = y_stride / 2;  // Chroma stride is half of luma stride
				uv_height = y_height / 2;  // Chroma height is half of luma height

				y_size = (unsigned long)(y_stride * y_height);
				cb_size = (unsigned long)(uv_stride * uv_height);
				cr_size = cb_size;
			} else if (drv_info->initial_info.bitdepth == 10) { // 10 bit
				y_stride = (out_info->dma_buf_align_width > 0) ? out_info->dma_buf_align_width : out_info->display_width;
				y_height = out_info->display_height;

				uv_stride = y_stride / 2;
				uv_height = y_height / 2;

				y_size = (unsigned long)(y_stride * y_height) * 2;
				cb_size = (unsigned long)(uv_stride * uv_height) * 2;
				cr_size = cb_size;
			} else {
				dlog_vdec("dec_id:%u, YUV420: unsupported bitdepth=%d",
					vdata->info.drv_id, drv_info->initial_info.bitdepth);
				ret = -1;
			}
		break;

		case VPU_OUTPUT_LINEAR_NV12:
		case VPU_OUTPUT_LINEAR_10_TO_8_BIT_NV12:
			is_linear_format = true;
			if (drv_info->initial_info.bitdepth == 8) {  // 8 bit
				y_stride = (out_info->dma_buf_align_width > 0) ? out_info->dma_buf_align_width : out_info->display_width;
				y_height = out_info->display_height;

				uv_stride = y_stride;  // NV12: UV interleaved, same stride as Y
				uv_height = y_height / 2;  // UV height is half of Y height

				y_size = (unsigned long)(y_stride * y_height);
				cb_size = (unsigned long)(uv_stride * uv_height);
				cr_size = 0;
			} else if (drv_info->initial_info.bitdepth == 10) { // 10 bit
				y_stride = (out_info->dma_buf_align_width > 0) ? out_info->dma_buf_align_width : out_info->display_width;
				y_height = out_info->display_height;

				uv_stride = y_stride;
				uv_height = y_height / 2;

				y_size = (unsigned long)(y_stride * y_height) * 2;
				cb_size = (unsigned long)(uv_stride * uv_height) * 2;
				cr_size = 0;
			} else {
				dlog_vdec("dec_id:%u, NV12: unsupported bitdepth=%d",
					vdata->info.drv_id, drv_info->initial_info.bitdepth);
				ret = -1;
			}
		break;

		case VPU_OUTPUT_COMPRESSED_MAPCONV:
			ret = vdec_v3_proc_mapconv_dma_buf_id(vdata, dec_output);
		break;

		case VPU_OUTPUT_COMPRESSED_AFBC:
			dlog_vdec("dec_id:%u, COMPRESSED_AFBC format not supported for DMA-BUF",
				vdata->info.drv_id);
			ret = -1;
		break;

		default:
			dlog_vdec("dec_id:%u, Unknown output format: %d",
				vdata->info.drv_id, drv_info->dec_init_info.output_format);
			ret = -1;
		break;
		}

		// Create DMA-BUF for linear YUV formats
		if ((ret == 0) && is_linear_format) {
			int y_ret = 0;
			int cb_ret = 0;
			int cr_ret = 0;

			// Create Y plane DMA-BUF
			y_ret = create_plane_dma_buf(vdata, dec_output, VPU_COMP_Y, y_size, "Y");

			// Create Cb plane DMA-BUF (only if Y succeeded)
			if (y_ret == 0) {
				cb_ret = create_plane_dma_buf(vdata, dec_output, VPU_COMP_U, cb_size, "Cb");
			}

			// Create Cr plane DMA-BUF (only if Cb succeeded and cr_size > 0)
			if ((cb_ret == 0) && (cr_size > 0)) {
				cr_ret = create_plane_dma_buf(vdata, dec_output, VPU_COMP_V, cr_size, "Cr");
			} else if (cr_size == 0) {
				detail_vdec("dec_id:%u, Cr plane not needed (cr_size=0)", vdata->info.drv_id);
			}

			// Rollback on error
			if ((y_ret != 0) || (cb_ret != 0) || ((cr_size > 0) && (cr_ret != 0))) {
				dlog_vdec("dec_id:%u, DMA-BUF creation failed, rolling back (y_ret=%d, cb_ret=%d, cr_ret=%d)",
					  vdata->info.drv_id, y_ret, cb_ret, cr_ret);

				if (dec_output->display_out_dma_id[VPU_COMP_Y] > 0) {
					(void)tcc_mem_release_dma_buf(dec_output->display_out_dma_id[VPU_COMP_Y]);
					dec_output->display_out_dma_id[VPU_COMP_Y] = -1;
				}
				if (dec_output->display_out_dma_id[VPU_COMP_U] > 0) {
					(void)tcc_mem_release_dma_buf(dec_output->display_out_dma_id[VPU_COMP_U]);
					dec_output->display_out_dma_id[VPU_COMP_U] = -1;
				}
				if (dec_output->display_out_dma_id[VPU_COMP_V] > 0) {
					(void)tcc_mem_release_dma_buf(dec_output->display_out_dma_id[VPU_COMP_V]);
					dec_output->display_out_dma_id[VPU_COMP_V] = -1;
				}
				ret = -1;
			} else {
				/* Log DMA-BUF IDs for each component */
				detail_vdec("dec_id:%u, display_idx:%d, dma_buf_id: Y=%d, Cb=%d, Cr=%d",
					    vdata->info.drv_id, out_info->display_idx,
					    dec_output->display_out_dma_id[VPU_COMP_Y],
					    dec_output->display_out_dma_id[VPU_COMP_U],
					    dec_output->display_out_dma_id[VPU_COMP_V]);
				detail_vdec("dec_id:%u, buffer sizes: Y=%lu, Cb=%lu, Cr=%lu, display: %dx%d, align: %dx%d, calculated stride: Y=%u",
					    vdata->info.drv_id, y_size, cb_size, cr_size,
					    out_info->display_width, out_info->display_height,
					    out_info->dma_buf_align_width, out_info->dma_buf_align_height,
					    (unsigned int)(y_size / ((unsigned long)out_info->display_height > 0 ? out_info->display_height : 1)));
			}
		}

		if ((vdata->info.dec_init_info.enable_user_data == 1U) && (dec_output->out_info.userdata_buffer_size > 0)) {
			mem_info.phys = (unsigned long)dec_output->out_info.userdata_buf_addr[VPU_PA];
			mem_info.size = dec_output->out_info.userdata_buffer_size;

			ret = tcc_mem_create_dma_buf(&mem_info);
			if (ret == 0) {
				dec_output->out_info.userdata_buffer_dma_id = mem_info.fd;
				detail_vdec("dec_id:%u, userdata_buffer_dma_id:%d, phys:0x%lx, size:0x%lx", vdata->info.drv_id, dec_output->out_info.userdata_buffer_dma_id, mem_info.phys, mem_info.size);
			} else {
				detail_vdec("dec_id:%u, Failed to create userdata_buffer_dma_id, ret=%d", vdata->info.drv_id, ret);
			}
		}
	} else {
		detail_vdec("dec_id:%u, skip DMA-BUF creation: drv_info=%p, display_idx=%d", vdata->info.drv_id, drv_info, (out_info != NULL) ? out_info->display_idx : -999);
	}
	return ret;
}

static int vdec_v3_proc_decode_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_cmd_t *cmd_result = NULL;

	cmd_result = vdec_cmd_get_result(vdata, sizeof(vdec_v3_decode_t), VPU_CMD_DEC_DECODE);
	if (cmd_result != NULL) {
		if (vdata->info.dec_init_info.enable_dma_buf_id == 1) {
			vdec_v3_decode_t *cmd_decode = cmd_result->args;
			vdec_v3_decode_out_t *cmd_decode_out = &cmd_decode->output;
			VPU_PhyMemInfo_t mem_info;

			(void)vdec_v3_proc_decode_result_set_dma_buf_id(vdata, cmd_decode_out);

			mem_info.phys = (unsigned long)cmd_decode_out->next_bitstream_buf_addr[VPU_PA];
			mem_info.size = VPU_ALIGN_UP(cmd_decode_out->next_bitstream_buf_size, 4096);

			cmd_decode_out->next_bitstream_buf_dma_id = -1;
			cmd_decode_out->next_bitstream_buf_offset = 0;

			if (mem_info.size != 0) {
				ret = tcc_mem_create_dma_buf(&mem_info);
				if (ret == 0) {
					cmd_decode_out->next_bitstream_buf_dma_id = mem_info.fd;

					// Calculate offset from base buffer address
					if (vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA] != 0) {
						if (cmd_decode_out->next_bitstream_buf_addr[VPU_PA] >= vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA]) {
							cmd_decode_out->next_bitstream_buf_offset =
								(unsigned int)(cmd_decode_out->next_bitstream_buf_addr[VPU_PA] - vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA]);
						} else {
							cmd_decode_out->next_bitstream_buf_offset = 0;
						}
						detail_vdec("dec_id:%u, decode offset:0x%x, base_pa:0x%llx, next_pa:0x%llx, dma_id:%d, size:0x%lx",
							vdata->info.drv_id, cmd_decode_out->next_bitstream_buf_offset,
							(unsigned long long)vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA],
							(unsigned long long)cmd_decode_out->next_bitstream_buf_addr[VPU_PA],
							cmd_decode_out->next_bitstream_buf_dma_id, mem_info.size);
					} else {
						detail_vdec("dec_id:%u, next bitstream_buf_dma_id:%d, phys:0x%lx, size:0x%lx", vdata->info.drv_id, cmd_decode_out->next_bitstream_buf_dma_id, mem_info.phys, mem_info.size);
					}
				} else {
					detail_vdec("dec_id:%u, Failed to create next bitstream_buf_dma_id, ret=%d", vdata->info.drv_id, ret);
				}
			}

			cmd_decode_out->next_bitstream_buf2_dma_id = -1;
			cmd_decode_out->next_bitstream_buf2_offset = 0;

			if (cmd_decode_out->next_bitstream_buf2_size > 0) {
				mem_info.phys = (unsigned long)cmd_decode_out->next_bitstream_buf2_addr[VPU_PA];
				mem_info.size = VPU_ALIGN_UP(cmd_decode_out->next_bitstream_buf2_size, 4096);

				if (mem_info.size != 0) {
					ret = tcc_mem_create_dma_buf(&mem_info);
					if (ret == 0) {
						cmd_decode_out->next_bitstream_buf2_dma_id = mem_info.fd;

						// Calculate offset from base buffer address for secondary buffer
						if (vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA] != 0) {
							if (cmd_decode_out->next_bitstream_buf2_addr[VPU_PA] >= vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA]) {
								cmd_decode_out->next_bitstream_buf2_offset =
									(unsigned int)(cmd_decode_out->next_bitstream_buf2_addr[VPU_PA] - vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA]);
							} else {
								cmd_decode_out->next_bitstream_buf2_offset = 0;
							}
							detail_vdec("dec_id:%u, decode offset2:0x%x, base_pa:0x%llx, next_pa2:0x%llx, dma_id2:%d, size:0x%lx",
								vdata->info.drv_id, cmd_decode_out->next_bitstream_buf2_offset,
								(unsigned long long)vdata->info.pmap_alloc_info.bitstream_buf.addr[VPU_PA],
								(unsigned long long)cmd_decode_out->next_bitstream_buf2_addr[VPU_PA],
								cmd_decode_out->next_bitstream_buf2_dma_id, mem_info.size);
						} else {
							detail_vdec("dec_id:%u, next bitstream_buf2_dma_id:%d, phys:0x%lx, size:0x%lx", vdata->info.drv_id, cmd_decode_out->next_bitstream_buf2_dma_id, mem_info.phys, mem_info.size);
						}
					} else {
						detail_vdec("dec_id:%u, Failed to create next bitstream_buf2_dma_id, ret=%d", vdata->info.drv_id, ret);
					}
				}
			}
		}

		ret = vdec_cmd_result_to_user(vdata, arg, cmd_result, sizeof(vdec_v3_decode_t));
	} else {
		ret = -EAGAIN;
	}

	return ret;
}

static int vdec_v3_proc_buf_clear(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	size_t copySize = 0;

	copySize = sizeof(vdec_v3_buf_clear_t);

	ret = vdec_cmd_put(vdata, VPU_CMD_DEC_BUF_FLAG_CLEAR, arg, copySize);

	return ret;
}

static int vdec_v3_proc_buf_clear_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_cmd_t *cmd_result = NULL;
	cmd_result = vdec_cmd_get_result(vdata, sizeof(vdec_v3_buf_clear_t), VPU_CMD_DEC_BUF_FLAG_CLEAR);

	if (cmd_result != NULL) {
		vdec_v3_buf_clear_t *cmd_buf_clear = NULL;
		size_t copySize = 0;

		copySize = sizeof(vdec_v3_buf_clear_t);
		cmd_buf_clear = (vdec_v3_buf_clear_t *)cmd_result->args;

		ret = vdec_cmd_result_to_user(vdata, arg, cmd_result, copySize);
	} else {
		ret = -EAGAIN;
	}

	return ret;
}

static int vdec_v3_proc_drain(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	size_t copySize = 0;

	copySize = sizeof(vdec_v3_drain_t);

	ret = vdec_cmd_put(vdata, VPU_CMD_DEC_DRAIN, arg, copySize);

	return ret;
}

static int vdec_v3_proc_drain_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_cmd_t *cmd_result = NULL;

	cmd_result = vdec_cmd_get_result(vdata, sizeof(vdec_v3_drain_t), VPU_CMD_DEC_DRAIN);
	if (cmd_result != NULL) {
		if (vdata->info.dec_init_info.enable_dma_buf_id == 1) {
			vdec_v3_drain_t *cmd_drain = cmd_result->args;
			(void)vdec_v3_proc_decode_result_set_dma_buf_id(vdata, &cmd_drain->output);
		}

		ret = vdec_cmd_result_to_user(vdata, arg, cmd_result, sizeof(vdec_v3_drain_t));
	} else {
		ret = -EAGAIN;
	}

	return ret;
}

static int vdec_v3_proc_flush(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	size_t copySize = 0;

	copySize = sizeof(vdec_v3_flush_t);

	if (vdata->mgr_ctx != NULL) {
		vmgr_decode_pre_flush(vdata->mgr_ctx, &vdata->info);
	}

	ret = vdec_cmd_put(vdata, VPU_CMD_DEC_FLUSH, arg, copySize);

	return ret;
}

static int vdec_v3_proc_flush_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;

	ret = vdec_cmd_get_user_result(vdata, arg, sizeof(vdec_v3_flush_t), VPU_CMD_DEC_FLUSH);

	return ret;
}

static int vdec_v3_proc_close(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	size_t copySize = 0;

	copySize = sizeof(vdec_v3_close_t);

	ret = vdec_cmd_put(vdata, VPU_CMD_DEC_CLOSE, arg, copySize);

	return ret;
}

static int vdec_v3_proc_close_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;

	ret = vdec_cmd_get_user_result(vdata, arg, sizeof(vdec_v3_close_t), VPU_CMD_DEC_CLOSE);

	return ret;
}

static int vdec_v3_proc_reg_framebuffer(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	size_t copySize = 0;
	void *pArg = NULL;

	copySize = sizeof(vdec_v3_reg_framebuffer_t);

	pArg = vdec_cmd_alloc_copy(vdata, arg, copySize);
	if (pArg != NULL) {
		vdec_v3_reg_framebuffer_t *dec_reg = (vdec_v3_reg_framebuffer_t *)pArg;
		vdec_v3_reg_framebuffer_in_t *reg_in = &dec_reg->input;

		if (vdata->info.dec_init_info.enable_dma_buf_id == 1U) {
			struct device *dev;
			int mem_ret;
			VPU_PhyMemInfo_t phy_info;
			unsigned int buf_idx;
			unsigned int fb_type;
			unsigned int max_buf_count = (reg_in->frame_buffer_count < VDEC_V3_MAX_REG_BUFFER_COUNT) ?
				reg_in->frame_buffer_count : VDEC_V3_MAX_REG_BUFFER_COUNT;

			dev = &vdata->mgr_ctx->pdev->dev;

			for (buf_idx = 0; buf_idx < max_buf_count; buf_idx++) {

				// Process only Y, Cb, Cr buffers (not mvcol or other extended buffers)
				for (fb_type = VPU_FRAMEBUFFER_Y; fb_type <= VPU_FRAMEBUFFER_CR; fb_type++) {
					vdec_v3_framebuffer_info_t *fb_info = &reg_in->frameBuffer[buf_idx][fb_type];

					if (fb_info->framebuffer_dma_id > 0) {
						vetc_memset(&phy_info, 0x00, sizeof(VPU_PhyMemInfo_t), 0);
						phy_info.fd = fb_info->framebuffer_dma_id;
						mem_ret = tcc_mem_dma_buf_to_pmap(dev, &phy_info);

						if (mem_ret == 0) {
							fb_info->framebuffer[VPU_PA] = phy_info.phys;
							detail_vdec("dec_id:%u, frameBuffer[%u][%u] dma_id:%d -> phys:0x%llx, size:0x%zx",
								vdata->info.drv_id, buf_idx, fb_type,
								fb_info->framebuffer_dma_id,
								(unsigned long long)fb_info->framebuffer[VPU_PA],
								phy_info.size);
						} else {
							err_vdec("dec_id:%u, Failed to convert frameBuffer[%u][%u] dma_id:%d, ret=%d",
								vdata->info.drv_id, buf_idx, fb_type,
								fb_info->framebuffer_dma_id, mem_ret);
							ret = -1;
							break;
						}
					}
				}

				if (ret != 0) {
					break;
				}
			}
		}

		if (ret == 0) {
			ret = vdec_add_list(vdata, VPU_CMD_DEC_REG_USER_FRAME_BUFFER, pArg);
		} else {
			VPU_free(pArg);
			pArg = NULL;
		}
	} else {
		ret = -1;
	}

	return ret;
}

static int vdec_v3_proc_reg_framebuffer_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;

	ret = vdec_cmd_get_user_result(vdata, arg, sizeof(vdec_v3_reg_framebuffer_t), VPU_CMD_DEC_REG_USER_FRAME_BUFFER);

	return ret;
}


static int vdec_v3_get_next_result(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_cmd_t *cmd_result = NULL;
	vdec_v3_get_next_result_t next = {0};

	cmd_result = vmgr_list_manager_show_result(vdata->mgr_ctx, vdata->info.op_type, vdata->info.drv_id);
	if (cmd_result != NULL) {
		int array_size = sizeof(vdec_opcode_to_ioctl_map) / sizeof(vdec_opcode_to_ioctl_map[0]);

		next.result = VPU_RETCODE_SUCCESS;
		if ((cmd_result->cmd_type >= 0) && (cmd_result->cmd_type < array_size)) {
			next.next_result_cmd = vdec_opcode_to_ioctl_map[cmd_result->cmd_type];
		} else {
			next.next_result_cmd = -1;
		}

		if (next.next_result_cmd < 0) {
			err_vdec("dec_id:%d, mapping failed, result cmd:%s(%d)", vdata->info.drv_id, vmgr_cmd_name(cmd_result->cmd_type), cmd_result->cmd_type);
		}

		next.remain_result = vmgr_list_manager_result_remain(vdata->mgr_ctx, vdata->info.op_type, vdata->info.drv_id);
	} else {
		next.result = VPU_RETCODE_SUCCESS;
		next.next_result_cmd = -1;
		next.remain_result = 0;
	}

	//dlog_vdec("dec_id:%d, result cmd:%s(%d)", vdata->info.drv_id, vmgr_cmd_name(cmd_result->cmd_type), cmd_result->cmd_type);
	if (vdec_is_from_kernel(vdata) == true) {
		vetc_memcpy(arg, &next, sizeof(vdec_v3_get_next_result_t), 0);
	} else {
		if (copy_to_user(arg, &next, sizeof(vdec_v3_get_next_result_t)) != 0U) {
			ret = -EFAULT;
		}
	}

	return ret;
}

static int vdec_v3_alloc_memory(vpu_dec_drv_t *vdata, void *arg)
{
	int ret = 0;
	vpu_mem_alloc_t user_alloc_info;
	MEM_ALLOC_INFO_t alloc_info;
	int instance_id;
	int format_type;

	if (vdec_is_from_kernel(vdata) == true) {
		vetc_memcpy(&user_alloc_info, (vpu_mem_alloc_t *)arg, sizeof(vpu_mem_alloc_t), 0);
	} else {
		if (copy_from_user(&user_alloc_info, (vpu_mem_alloc_t *)arg, sizeof(vpu_mem_alloc_t)) != 0) {
			ret = -EFAULT;
		}
	}

	vdata->info.codec_id = user_alloc_info.codec;
	format_type = vmgr_get_bitstream_format(vdata->info.codec_id, VPU_OP_TYPE_DEC);

	//If memory allocation is being attempted when the VPU decoder is not initialized
	if (vdata->info.pmap_type == VPU_PMAP_MAX) {
		instance_id = (int)vdata->info.drv_id;
		vmem_get_instance(&instance_id);

		vdata->info.pmap_type = (enum vpu_pmap_type)instance_id;
		dlog_vdec("dec_id:%u, map_type:%s, instance_id:%d, format_type:%d, codec_id:%d", vdata->info.drv_id, vmgr_get_pmap_name((const int)vdata->info.pmap_type), instance_id, format_type, vdata->info.codec_id);
	}

	vetc_memset(&alloc_info, 0x00, sizeof(MEM_ALLOC_INFO_t), 0);

	alloc_info.buffer_type = vmgr_convert_buffer_type(user_alloc_info.buffer_type);
	alloc_info.request_size = user_alloc_info.request_size;

	dlog_vdec("buffer type:%d, req size:0x%x", alloc_info.buffer_type, alloc_info.request_size);
	ret = vmem_proc_alloc_memory(format_type, &alloc_info, (vputype)vdata->info.pmap_type);
	if (ret == 0) {
		user_alloc_info.phy_addr = alloc_info.phy_addr;
		user_alloc_info.kernel_remap_addr = alloc_info.kernel_remap_addr;
		dlog_vdec("buffer phy_addr:0x%x, kernel_remap_addr:0x%x, size:%d", alloc_info.phy_addr, alloc_info.kernel_remap_addr, alloc_info.request_size);

		if (vdec_is_from_kernel(vdata) == true) {
			vetc_memcpy(arg, &user_alloc_info, sizeof(vpu_mem_alloc_t), 0);
		} else {
			if (copy_to_user(arg, &user_alloc_info, sizeof(vpu_mem_alloc_t)) != 0U) {
				ret = -EFAULT;
			}
		}
	} else {
		ret = -ENOMEM;
	}

	return ret;
}


static long vdec_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	union {
		unsigned long ul_data;
		int *pi_data;	//NULL
		void *pv_data;
	} uarg;

	long ret = 0;
	vpu_dec_drv_t *vdata = (vpu_dec_drv_t *)filp->private_data;

	if (cmd >= KERNEL_OFFSET) {
		cmd -= KERNEL_OFFSET;

		if (vdata->info.is_kernel_call != true) {
			vdata->info.is_kernel_call = true;
			dlog_vdec("dec_id:%u, type:%d, ioctl:%s(%d), is_kernel_call:%d", vdata->info.drv_id, vdata->info.pmap_type, vdec_ioctl_name(cmd), cmd, vdata->info.is_kernel_call);
		}
	}

	uarg.pi_data = NULL;
	uarg.ul_data = arg;

	dlog_vdec("--- dec_id:%u, type:%d, ioctl:%s(%d), k:%d", vdata->info.drv_id, vdata->info.pmap_type, vdec_ioctl_name(cmd), cmd, vdata->info.is_kernel_call);

	if (ret == 0) {
		switch (cmd) {
		case VPU_V3_GET_DRV_VERSION_SYNC:
		{
			ret = vdec_v3_proc_get_drv_version(vdata, uarg.pv_data);
		}
		break;

		case VPU_V3_GET_CAPABILITY_SYNC:
		{
			ret = vdec_v3_proc_capability(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_INIT:
		{
			ret = vdec_v3_proc_init(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_INIT_RESULT:
		{
			ret = vdec_v3_proc_init_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_SEQ_HEADER:
		{
			ret = vdec_v3_proc_seqheader(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_SEQ_HEADER_RESULT:
		{
			ret = vdec_v3_proc_seqheader_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_DECODE:
		{
			ret = vdec_v3_proc_decode(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_DECODE_RESULT:
		{
			ret = vdec_v3_proc_decode_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_BUF_CLEAR:
		{
			ret = vdec_v3_proc_buf_clear(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_BUF_CLEAR_RESULT:
		{
			ret = vdec_v3_proc_buf_clear_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_DRAIN:
		{
			ret = vdec_v3_proc_drain(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_DRAIN_RESULT:
		{
			ret = vdec_v3_proc_drain_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_FLUSH:
		{
			ret = vdec_v3_proc_flush(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_FLUSH_RESULT:
		{
			ret = vdec_v3_proc_flush_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_CLOSE:
		{
			ret = vdec_v3_proc_close(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_CLOSE_RESULT:
		{
			ret = vdec_v3_proc_close_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_REG_FRAMEBUFFER:
		{
			ret = vdec_v3_proc_reg_framebuffer(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_REG_FRAMEBUFFER_RESULT:
		{
			ret = vdec_v3_proc_reg_framebuffer_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_GET_NEXT_RESULT_SYNC:
		{
			ret = vdec_v3_get_next_result(vdata, uarg.pv_data);
		}
		break;

		case VDEC_V3_ALLOC_MEMORY_SYNC:
		{
			ret = vdec_v3_alloc_memory(vdata, uarg.pv_data);
		}
		break;

		default:
		{
			ret = -EFAULT;
		}
		break;
		} //switch
	} //if (ret == 0)

	if (ret < 0) {
		err_vdec("dec_id:%u, type:%d, ioctl:%s(%d), ret:%d", vdata->info.drv_id, vdata->info.pmap_type, vdec_ioctl_name(cmd), cmd, ret);
	}

	return ret;
}

#ifdef CONFIG_COMPAT
static long vdec_compat_ioctl(struct file *file, unsigned int cmd,
			unsigned long arg)
{
	return vdec_ioctl(file, cmd, (unsigned long)compat_ptr(arg));
}
#endif

static int vdec_open(struct inode *pinode, struct file *filp)
{
	int ret = 0;
	struct miscdevice *misc = (struct miscdevice *)filp->private_data;
	vpu_drv_shared_t *shared = dev_get_drvdata(misc->parent);
	vpu_dec_drv_t *vdata = NULL;
	unsigned int decoder_idx;
	unsigned int dec_id = VPU_DRV_ID_MAX;

	// Find and reserve available decoder ID before allocation
	vetc_mutex_lock(&shared->shared_mutex);
	for (decoder_idx = 0U; decoder_idx < VPU_DRV_ID_MAX; decoder_idx++) {
		if (decoder_map[decoder_idx] == false) {
			// Reserve the ID immediately
			decoder_map[decoder_idx] = true;
			dec_id = decoder_idx;
			break;
		}
	}
	vetc_mutex_unlock(&shared->shared_mutex);

	if (dec_id < VPU_DRV_ID_MAX) {
		dlog_vdec("dec_id:%u, open, alloc cnt:%d", dec_id, VPU_get_alloc_count());
	} else {
		dlog_vdec("open (no available id), alloc cnt:%d", VPU_get_alloc_count());
	}

	vdata = VPU_alloc(sizeof(vpu_dec_drv_t));
	if (vdata != NULL) {
		//set each device private
		vdata->dec_shared = (vpu_drv_shared_t *)shared;
		filp->private_data = vdata;

		vetc_mutex_lock(&shared->shared_mutex);

		// Use the ID we already found and reserved
		vdata->info.drv_id = dec_id;
		if (dec_id < VPU_DRV_ID_MAX) {
			dlog_vdec("dec_id:%u, set used", vdata->info.drv_id);
		}

		atomic_inc(&shared->reference_count);
		vetc_mutex_unlock(&shared->shared_mutex);

		if (vdata->info.drv_id < VPU_DRV_ID_MAX) {
			(void)vdec_init(vdata);
		} else {
			ret = -ENODEV;
			dlog_vdec("dec_id:%u, Failed to allocate device ID", vdata->info.drv_id);
		}
	} else {
		ret = -ENOMEM;
		dlog_vdec("Failed to allocate memory");
	}

	if (ret != 0) {
		if (vdata != NULL) {
			VPU_free(vdata);
			vdata = NULL;
		}
	}

	return ret;
}

static int vdec_release(struct inode *pinode, struct file *filp)
{
	int dec_id = 0;
	vpu_dec_drv_t *vdata = (vpu_dec_drv_t *)filp->private_data;
	vpu_drv_shared_t *shared = vdata->dec_shared;

	dec_id = vdata->info.drv_id;

	mutex_lock(&shared->shared_mutex);
	atomic_dec(&shared->reference_count);

	(void)vdec_deinit(vdata);
	decoder_map[dec_id] = false;
	dlog_vdec("dec_id:%u, set unused\n", dec_id);

	mutex_unlock(&shared->shared_mutex);

	VPU_free(vdata);

	dlog_vdec("dec_id:%u, release, alloc cnt:%d", dec_id, VPU_get_alloc_count());
	VPU_mem_usage();
	return 0;
}

static const struct file_operations vdev_dec_fops = {
	.owner              = THIS_MODULE,
	.open               = vdec_open,
	.release            = vdec_release,
	.mmap               = vdec_mmap,
	.unlocked_ioctl     = vdec_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl       = vdec_compat_ioctl,
#endif
	.poll               = vdec_poll,
};

int vdec_probe(struct platform_device *pdev)
{
	struct miscdevice *misc = NULL;
	vpu_drv_shared_t *dec_shared = NULL;
	int ret = 0;

	dlog_vdec("VPU %s Driver(id:%d) probe", pdev->name, pdev->id);

	dec_shared = (vpu_drv_shared_t *)VPU_alloc(sizeof(vpu_drv_shared_t));
	if (dec_shared == NULL) {
		ret = -ENOMEM;
		err_vdec("dec_shared alloc failed");
	} else {
		misc = &dec_shared->misc;

		mutex_init(&dec_shared->shared_mutex);
		misc->minor = MISC_DYNAMIC_MINOR;
		misc->fops = &vdev_dec_fops;
		misc->name = pdev->name;
		misc->parent = &pdev->dev;

		if (misc_register(misc) != 0) {
			err_vdec("VPU %s: Couldn't register device.", pdev->name);
			ret = -EBUSY;
		} else {
			platform_set_drvdata(pdev, dec_shared);
		}
	}

	if (ret != 0) {
		if (dec_shared != NULL) {
			VPU_free(dec_shared);
		}

		(void)pr_info("VPU %s Driver(id:%d) Initialize Failed", pdev->name, pdev->id);
	} else {
		(void)pr_info("VPU %s Driver(id:%d) Initialized.", pdev->name, pdev->id);
	}

	return ret;
}

EXPORT_SYMBOL(vdec_probe);

VREMOVE_RET_TYPE vdec_remove(struct platform_device *pdev)
{
	vpu_drv_shared_t *dec_shared = (vpu_drv_shared_t *)platform_get_drvdata(pdev);

	misc_deregister(&dec_shared->misc);

	if (dec_shared != NULL) {
		VPU_free(dec_shared);
	}

	VREMOVE_RETURN();
}

EXPORT_SYMBOL(vdec_remove);

#endif /*CONFIG_VDEC_CNT_X*/
