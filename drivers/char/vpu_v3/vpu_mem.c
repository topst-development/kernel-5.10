// SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#include "vpu_comm.h"
#include "vpu_devices.h"
#include "vpu_rm.h"
#include "vpu_mem.h"

/* Debugfs support for DMA buffer tracking */
#ifdef CONFIG_DEBUG_FS
#include <linux/debugfs.h>
#include <linux/seq_file.h>
#include <linux/list.h>

struct dma_buf_info_entry {
	struct list_head list;
	struct tcc_dma_buf_priv *priv;
	int fd;
	unsigned long refcount;
};

static LIST_HEAD(dma_buf_info_list);
static DEFINE_MUTEX(dma_buf_info_mutex);
static struct dentry *vpu_debugfs_dir;
static struct dentry *vpu_debugfs_dma_buf_info;

static void vpu_debugfs_init(void);
static void vpu_debugfs_exit(void);
#endif

struct tcc_dma_buf_drv_info {
	struct platform_device *pdev;
	struct miscdevice *mdev;
	dev_t devt;
};

struct tcc_dma_buf_priv {
	struct dma_buf *buf;    // dma-buf handle structure
	dma_addr_t phys;        // physical address
	size_t size;            // allocation size
	void *virt;             // virtual address

	struct tcc_dma_buf_drv_info *drv_info;
};

struct tcc_dma_buf_data {
	int dmabuf_fd;
};


//#if defined(CONFIG_TCC_MEM)
static int curr_displaying_idx[VPU_INST_MAX];
static int curr_displayed_buffer_id[VPU_INST_MAX];
static struct mutex buff_io_mutex;

int set_displaying_index(unsigned long arg)
{
	int ret = 0;
	vbuffer_manager vBuffSt;

	mutex_lock(&buff_io_mutex);

	if (copy_from_user(&vBuffSt, (int *)arg, sizeof(vbuffer_manager))) {
		ret = -EFAULT;
	} else {
		if (vBuffSt.istance_index >= VPU_INST_MAX) {
			ret = -1;
		} else {
			curr_displaying_idx[vBuffSt.istance_index] = vBuffSt.index;
		}
	}

	mutex_unlock(&buff_io_mutex);

	return ret;
}

int get_displaying_index(int nInst)
{
	int ret = 0;

	mutex_lock(&buff_io_mutex);

	if (nInst < 0 || nInst >= VPU_INST_MAX) {
		ret = -1;
	} else {
		ret = curr_displaying_idx[nInst];
	}

	mutex_unlock(&buff_io_mutex);

	return ret;
}

int set_buff_id(unsigned long arg)
{
	int ret = 0;
	vbuffer_manager vBuffSt;

	mutex_lock(&buff_io_mutex);

	if (copy_from_user(&vBuffSt, (int *)arg, sizeof(vbuffer_manager))) {
		ret = -EFAULT;
	} else {
		if (vBuffSt.istance_index >= VPU_INST_MAX) {
			ret = -1;
		} else {
			curr_displayed_buffer_id[vBuffSt.istance_index] = vBuffSt.index;
		}
	}

	mutex_unlock(&buff_io_mutex);

	return ret;
}

int get_buff_id(int nInst)
{
	int ret = 0;

	mutex_lock(&buff_io_mutex);

	if (nInst < 0 || nInst >= VPU_INST_MAX) {
		ret = -1;
	} else {
		ret = curr_displayed_buffer_id[nInst];
	}

	mutex_unlock(&buff_io_mutex);

	return ret;
}

#if defined(CONFIG_HDMI_DISPLAY_LASTFRAME) && \
	defined(CONFIG_TCC_VIDEO_DISPLAY_BY_VSYNC_INT)
extern void tcc_vsync_set_deinterlace_mode(struct tcc_video_disp *p, int mode);

extern int tcc_video_last_frame(void *pVSyncDisp,
				struct stTcc_last_frame iLastFrame,
				struct tcc_lcdc_image_update *lastUpdated,
				unsigned int type);
#endif

#define vpu_dma_printk //printk
#define VPU_PRINT_LEVEL KERN_DEBUG

static struct device *mem_dev; //for debugging

static long vmem_ioctl(struct file *filep, unsigned int cmd, unsigned long arg)
{
	struct platform_device *pdev;
	struct device *dev;
	int ret = 0;
	union {
		unsigned long ul_data;
		int *pi_data;
		void *pv_data;	//NULL
		const void *pcv_Data;
	} uarg;

	uarg.pv_data = NULL;
	uarg.ul_data = arg;

	pdev = (struct platform_device *)filep->private_data;
	if (!pdev)
		return -ENODEV;

	dev = &pdev->dev;
	mem_dev = dev;

	V_DBG(VPU_DBG_INFO, "vpu_mem, ioctl:%d", cmd);

	switch (cmd) {
	case TCC_VIDEO_SET_DISPLAYING_IDX:
		{
			ret = set_displaying_index(arg);
		}
		break;

	case TCC_VIDEO_GET_DISPLAYING_IDX:
		{
			int nInstIdx = 0, nId = 0;

			if (copy_from_user(&nInstIdx, (int *)uarg.pi_data,
								sizeof(int)) != 0U) {
				ret = -EFAULT;
			} else {
				nId = get_displaying_index(nInstIdx);
				if (copy_to_user((int *)uarg.pi_data,
						 &nId, sizeof(int)) != 0U) {
					ret = -EFAULT;
				}
			}
		}
		break;

	case TCC_VIDEO_SET_DISPLAYED_BUFFER_ID:
		{
			ret = set_buff_id(uarg.ul_data);
		}
		break;

	case TCC_VIDEO_GET_DISPLAYED_BUFFER_ID:
		{
			int nInstIdx = 0, nId = 0;

			if (copy_from_user(&nInstIdx, (int *)uarg.pi_data,
								sizeof(int)) != 0U) {
				ret = -EFAULT;
			} else {
				nId = get_buff_id(nInstIdx);
				if (copy_to_user((int *)uarg.pi_data,
						 &nId, sizeof(int)) != 0U) {
					ret = -EFAULT;
				}
			}
		}
		break;

#if defined(CONFIG_HDMI_DISPLAY_LASTFRAME) && \
	defined(CONFIG_TCC_VIDEO_DISPLAY_BY_VSYNC_INT)
	case TCC_LCDC_VIDEO_KEEP_LASTFRAME:
		{
			struct stTcc_last_frame lastframe_info;

			if (copy_from_user((void *)&lastframe_info,
				(const void *)uarg.pcv_Data,
				sizeof(struct stTcc_last_frame)) != 0U) {
				ret = -EFAULT;
			} else {
				struct tcc_lcdc_image_update lastUpdated;

				// Only support VSYNC_MAIN
				ret = tcc_video_last_frame(NULL, lastframe_info,
						&lastUpdated, 0/*VSYNC_MAIN*/);
				if (ret > 0) {
					tcc_vsync_set_deinterlace_mode(NULL, 0);
				}
			}
		}
		break;
#endif
	case TCC_VIDEO_CREATE_DMA_BUF:
		{
			stVpuPhysInfo pmap_info;
			if (copy_from_user((void *)&pmap_info,
				(const void *)arg,
				sizeof(stVpuPhysInfo)) != 0U)	{
				ret = -EFAULT;
			} else {
				VPU_PhyMemInfo_t mem_info;
				mem_info.phys = pmap_info.phys;
				mem_info.size = pmap_info.size;
				mem_info.fd = pmap_info.fd;

				ret = tcc_mem_create_dma_buf(&mem_info);
				if (ret == 0) {
					pmap_info.phys = mem_info.phys;
					pmap_info.size = mem_info.size;
					pmap_info.fd = mem_info.fd;

					if (copy_to_user((stVpuPhysInfo *)arg,
						&pmap_info,
						sizeof(stVpuPhysInfo)) != 0U)	{
						(void)tcc_mem_release_dma_buf(pmap_info.fd);
						ret = -EFAULT;
					}
				}
			}
		}
		break;
	case TCC_VIDEO_RELEASE_DMA_BUF:
		{
			int ifd;
			if (copy_from_user((void *)&ifd,
				(void *)arg,
				sizeof(int)) != 0U) {
				ret = -EFAULT;
			} else {
				ret = tcc_mem_release_dma_buf(ifd);
			}
		}
		break;

	case TCC_VIDEO_DMA_BUF_TO_PMAP:
		{
			stVpuPhysInfo pmap_info;
			VPU_PhyMemInfo_t vpu_map_info;

			if (copy_from_user((void *)&pmap_info, (const void *)arg, sizeof(stVpuPhysInfo)) != 0U) {
				ret = -EFAULT;
			}

			vpu_map_info.fd = pmap_info.fd;
			ret = tcc_mem_dma_buf_to_pmap(dev, &vpu_map_info);
			if (ret == 0) {
				pmap_info.phys = vpu_map_info.phys;
				pmap_info.size = vpu_map_info.size;
				V_DBG(VPU_DBG_INFO, "dma-buf id to pmap, id:%d, phys:0x%x, size:%d", pmap_info.fd, pmap_info.phys, pmap_info.size);
				if (copy_to_user((stVpuPhysInfo *)arg, &pmap_info, sizeof(stVpuPhysInfo)) != 0U) {
					ret = -EFAULT;
				}
			}
		}
		break;
	break;

	default:
		V_DBG(VPU_DBG_ERROR,
			"Unsupported cmd(0x%x) for vmem_ioctl_fn.", cmd);
		ret = -EFAULT;
		break;
	}

	return ret;
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static int tcc_dma_buf_attach(struct dma_buf *buf, struct dma_buf_attachment *attach)
{
	struct tcc_dma_buf_priv *priv = NULL;
	int ret = 0;

	if (buf == NULL || attach == NULL) {
		V_DBG(VPU_DBG_ERROR, "Invalid argument: buf=%p, attach=%p", buf, attach);
		ret = -EINVAL;
	} else {
		priv = buf->priv;
		if (priv == NULL) {
			V_DBG(VPU_DBG_ERROR, "Failed to get private data");
			ret = -EINVAL;
		} else {
			attach->priv = priv;
			V_DBG(VPU_DBG_DETAIL, "DMA-BUF attach successful");
			ret = 0;
		}
	}

	return ret;
}

#else

static int tcc_dma_buf_attach(struct dma_buf *buf, struct device *dev, struct dma_buf_attachment *attach)
{
	return 0;
}
#endif

static void tcc_dma_buf_detach(struct dma_buf *buf, struct dma_buf_attachment *attach)
{
	struct tcc_dma_buf_priv *priv = NULL;

	if (buf == NULL || attach == NULL) {
		V_DBG(VPU_DBG_ERROR, "Invalid argument: buf=%p, attach=%p", buf, attach);
	} else {
		priv = attach->priv;
		if (priv == NULL) {
			V_DBG(VPU_DBG_ERROR, "tcc_dma_buf_detach: attach->priv is NULL");
		} else {
			V_DBG(VPU_DBG_DETAIL, "DMA-BUF detach successful");

			// Clear private data reference
			attach->priv = NULL;
		}
	}
}

static struct sg_table *tcc_dma_buf_map(struct dma_buf_attachment *attach, enum dma_data_direction dir)
{
	struct tcc_dma_buf_priv *dma_buf_priv = NULL;
	struct sg_table *sgt = NULL;
	struct scatterlist *sg = NULL;
	int ret = 0;

	if (attach == NULL || attach->dmabuf == NULL || dir == DMA_NONE) {
		V_DBG(VPU_DBG_ERROR, "Invalid arguments: attach=%p, dir=%d", attach, dir);
		sgt = ERR_PTR(-EINVAL);
	} else {
		dma_buf_priv = (struct tcc_dma_buf_priv *)attach->dmabuf->priv;
		if (dma_buf_priv == NULL) {
			V_DBG(VPU_DBG_ERROR, "dma_buf_priv is NULL");
			sgt = ERR_PTR(-EINVAL);
		} else {
			sgt = kzalloc(sizeof(*sgt), GFP_KERNEL);
			if (sgt == NULL) {
				V_DBG(VPU_DBG_ERROR, "Failed to allocate sg_table");
				sgt = ERR_PTR(-ENOMEM);
			} else {
#ifdef USE_VPU_SMMU
				/* USE_VPU_SMMU: Use DMA API with drv_info */
				if ((dma_buf_priv->virt != NULL) && (dma_buf_priv->drv_info != NULL)) {
					struct platform_device *pdev = NULL;
					struct device *dev = NULL;
					struct tcc_dma_buf_drv_info *buf_drv = NULL;
					int i = 0;

					buf_drv = dma_buf_priv->drv_info;
					pdev = buf_drv->pdev;
					dev = &pdev->dev;

					ret = dma_get_sgtable(dev, sgt, dma_buf_priv->virt, dma_buf_priv->phys, dma_buf_priv->size);
					if (ret != 0) {
						V_DBG(VPU_DBG_ERROR, "dma_get_sgtabl() failed");
						kfree(sgt);
						sgt = ERR_PTR(ret);
					} else {
						dma_map_sgtable(dev, sgt, dir, 0);
						for_each_sg(sgt->sgl, sg, sgt->orig_nents, i) {
							if (sg_dma_len(sg) == 0) {
								continue;
							}
							dev_err(dev, "sg[%d] dma_address: %llx, dma_length: %u phys: %llx\n",
									i, sg_dma_address(sg), sg_dma_len(sg), sg_phys(sg));
						}
					}
				} else {
					V_DBG(VPU_DBG_ERROR, "SMMU: virt=%p or drv_info=%p is NULL", dma_buf_priv->virt, dma_buf_priv->drv_info);
					kfree(sgt);
					sgt = ERR_PTR(-EINVAL);
				}
#else
				/* NO SMMU: Use physical address directly */
				ret = sg_alloc_table(sgt, 1, GFP_KERNEL);
				if (ret != 0) {
					V_DBG(VPU_DBG_ERROR, "sg_alloc_table() failed");
					kfree(sgt);
					sgt = ERR_PTR(ret);
				} else {
					sg = sgt->sgl;
					sg_set_page(sg, NULL, dma_buf_priv->size, 0);
					sg_dma_address(sg) = dma_buf_priv->phys;
					sg_dma_len(sg) = (dma_buf_priv->size <= UINT_MAX) ?
						(unsigned int)dma_buf_priv->size : (unsigned int)UINT_MAX;
				}
#endif
			}
		}
	}

	return sgt;
}

static void tcc_dma_buf_unmap(struct dma_buf_attachment *attach, struct sg_table *sgt, enum dma_data_direction dir)
{
	if (sgt != NULL) {
#ifdef USE_VPU_SMMU
#else
		sg_free_table(sgt);
#endif
		kfree(sgt);
	}
}

#ifdef CONFIG_DEBUG_FS
static void dma_buf_info_remove(struct tcc_dma_buf_priv *priv)
{
	struct dma_buf_info_entry *entry, *tmp;

	mutex_lock(&dma_buf_info_mutex);
	list_for_each_entry_safe(entry, tmp, &dma_buf_info_list, list) {
		if (entry->priv == priv) {
			list_del(&entry->list);
			kfree(entry);
			break;
		}
	}
	mutex_unlock(&dma_buf_info_mutex);
}

static void dma_buf_info_add(struct tcc_dma_buf_priv *priv, int fd)
{
	struct dma_buf_info_entry *entry;

	entry = kzalloc(sizeof(*entry), GFP_KERNEL);
	if (entry != NULL) {
		entry->priv = priv;
		entry->fd = fd;
		entry->refcount = 0; /* Will be updated when reading */

		mutex_lock(&dma_buf_info_mutex);
		list_add_tail(&entry->list, &dma_buf_info_list);
		mutex_unlock(&dma_buf_info_mutex);
	}
}
#endif

static void tcc_dma_buf_release(struct dma_buf *buf)
{
	struct tcc_dma_buf_priv *dma_buf_priv;

	V_DBG(VPU_DBG_INFO, "dma buf:%p release", buf);

	if (buf != NULL) {
		dma_buf_priv = buf->priv;

		if (dma_buf_priv != NULL) {
#ifdef CONFIG_DEBUG_FS
			dma_buf_info_remove(dma_buf_priv);
#endif
			/* Free driver info */
			if (dma_buf_priv->drv_info != NULL) {
				kfree(dma_buf_priv->drv_info);
				dma_buf_priv->drv_info = NULL;
				V_DBG(VPU_DBG_INFO, "drv_info freed");
			}

			/* Free main structure */
			kfree(dma_buf_priv);
			V_DBG(VPU_DBG_INFO, "dma_buf_priv freed");
		}

		buf->priv = NULL;
	} else {
		V_DBG(VPU_DBG_ERROR, "buf is null");
	}
}

static int tcc_dma_buf_begin_cpu_access(struct dma_buf *buf, enum dma_data_direction direction)
{
	int ret = 0;
	struct tcc_dma_buf_priv *priv = buf->priv;

	if (priv != NULL) {
		V_DBG(VPU_DBG_DETAIL, "DMA-BUF begin_cpu_access: dir=%d", direction);

		// Ensure data consistency before CPU access by flushing the cache
		dma_sync_single_for_cpu(NULL, priv->phys, priv->size, direction);
	} else {
		ret = -EINVAL;
	}

	return ret;
}

static int tcc_dma_buf_end_cpu_access(struct dma_buf *buf, enum dma_data_direction direction)
{
	int ret = 0;
	struct tcc_dma_buf_priv *priv = buf->priv;

	if (priv != NULL) {
		V_DBG(VPU_DBG_DETAIL, "DMA-BUF end_cpu_access: dir=%d", direction);

		// Ensure data consistency before DMA access by flushing the cache
		dma_sync_single_for_device(NULL, priv->phys, priv->size, direction);
	} else {
		ret = -EINVAL;
	}

	return ret;
}

#if LINUX_VERSION_CODE <= KERNEL_VERSION(5, 1, 0)
static void *tcc_dma_buf_kmap_atomic(struct dma_buf *buf, unsigned long page_num)
{

	return NULL;
}
#endif

static void tcc_dma_buf_vm_open(struct vm_area_struct *vma)
{
}

static void tcc_dma_buf_vm_close(struct vm_area_struct *vma)
{
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 1, 0)
static vm_fault_t tcc_dma_buf_vm_fault(struct vm_fault *vmf)
#else
static int tcc_dma_buf_vm_fault(struct vm_fault *vmf)
#endif
{
	return 0;
}

static const struct vm_operations_struct tcc_dma_buf_vm_ops = {
	.open = tcc_dma_buf_vm_open,
	.close = tcc_dma_buf_vm_close,
	.fault = tcc_dma_buf_vm_fault,
};

static int tcc_dma_buf_mmap(struct dma_buf *buf, struct vm_area_struct *vma)
{
	int ret = -EINVAL;

	if ((vma != NULL) && (buf != NULL)) {
		struct tcc_dma_buf_priv *dma_buf_priv = buf->priv;

		if (dma_buf_priv != NULL) {
			int size = vma->vm_end - vma->vm_start;

#ifdef USE_VPU_SMMU
			struct device *dev = &dma_buf_priv->drv_info->pdev->dev;

			ret = dma_mmap_attrs(dev, vma, dma_buf_priv->virt, dma_buf_priv->phys, size, DMA_ATTR_WRITE_COMBINE);
#else
			pgprot_t prot = vm_get_page_prot(vma->vm_flags);
			vetc_vm_flags_set(vma, (VM_IO | VM_PFNMAP | VM_DONTEXPAND | VM_DONTDUMP));
			vma->vm_ops = &tcc_dma_buf_vm_ops;
			vma->vm_private_data = dma_buf_priv;
			vma->vm_page_prot = pgprot_writecombine(prot);
			//vma->vm_page_prot = pgprot_noncached(prot);

			ret = remap_pfn_range(vma, vma->vm_start,
					dma_buf_priv->phys >> PAGE_SHIFT,
					size,
					vma->vm_page_prot);
#endif
			if (ret != 0) {
				V_DBG(VPU_DBG_ERROR, "remap_pfn_range() failed: ret=%d", ret);
			}
		} else {
			V_DBG(VPU_DBG_ERROR, "buf:%p, vma:%p dma_buf_priv is null", buf, vma);
		}
	} else {
		V_DBG(VPU_DBG_ERROR, "Invalid argument buf:%p, vma:%p", buf, vma);
	}

	return ret;
}

static const struct dma_buf_ops vpu_dma_buf_ops = {
	.attach = tcc_dma_buf_attach,
	.detach = tcc_dma_buf_detach,
	.map_dma_buf = tcc_dma_buf_map,
	.unmap_dma_buf = tcc_dma_buf_unmap,
	.release = tcc_dma_buf_release,
	.mmap = tcc_dma_buf_mmap,
	.begin_cpu_access = tcc_dma_buf_begin_cpu_access,
	.end_cpu_access = tcc_dma_buf_end_cpu_access,
#if LINUX_VERSION_CODE <= KERNEL_VERSION(5, 1, 0)
	.map_atomic = tcc_dma_buf_kmap_atomic
#endif
};

int tcc_mem_create_dma_buf(VPU_PhyMemInfo_t *pmap_info)
{
	int ret = 0;
	struct tcc_dma_buf_priv *dma_buf_priv = NULL;
	struct dma_buf_export_info export_info;
	int free_obj = 0;
	void *tTmpPtr = NULL;

	dma_buf_priv = kzalloc(sizeof(struct tcc_dma_buf_priv), GFP_KERNEL);
	if (dma_buf_priv != NULL) {
		// Telechips specific code for get the reserved memory
		dma_buf_priv->phys = (dma_addr_t)pmap_info->phys;
		dma_buf_priv->size = (size_t)pmap_info->size;
		pmap_info->fd = -1;

#ifdef USE_VPU_SMMU
		dma_buf_priv->drv_info = kzalloc(sizeof(struct tcc_dma_buf_drv_info), GFP_KERNEL);

		if (dma_buf_priv->drv_info == NULL) {
			V_DBG(VPU_DBG_ERROR, "drv_info is NULL");
			dma_buf_priv->virt = NULL;
		} else {
			dma_buf_priv->virt = pmap_info->virt;
			dma_buf_priv->drv_info->pdev = pmap_info->pdev;

			V_DBG(VPU_DBG_ERROR, "DMA Create PA: 0x%llx KVA: 0x%llx", dma_buf_priv->phys, dma_buf_priv->virt);
		}

		if (dma_buf_priv->virt == NULL) {
			V_DBG(VPU_DBG_ERROR, "virt is NULL for SMMU mode");
			ret = -ENOMEM;
			free_obj = 1;
		}
#endif

		if (ret == 0) {
			export_info.exp_name = "vpu_dma_exp";
			export_info.owner = THIS_MODULE;
			export_info.ops = &vpu_dma_buf_ops;
			export_info.size = dma_buf_priv->size;
			export_info.flags = (int)((unsigned int)O_CLOEXEC | (unsigned int)O_RDWR);
			// Don't set resv to NULL - let dma_buf_export() allocate and initialize it
			export_info.priv = dma_buf_priv;

			dma_buf_priv->buf = dma_buf_export(&export_info);

			if (dma_buf_priv->buf != NULL) {
				VPU_CAST_PT(tTmpPtr, dma_buf_priv->buf);
				if (IS_ERR(tTmpPtr)) {
					long lret;

					V_DBG(VPU_DBG_ERROR, "phys:0x%lx size:0x%lx.. IS_ERR(buf)", pmap_info->phys, pmap_info->size);
					lret = PTR_ERR(dma_buf_priv->buf);
					if (lret > (long)INT_MAX) {
						ret = (int)INT_MAX;
					} else if (lret < (long)INT_MIN) {
						ret = (int)INT_MIN;
					} else {
						ret = (int)lret;
					}

					free_obj = 1;
				} else {
					// get the dma-buf fd for pass to target device through userspace
					pmap_info->fd = dma_buf_fd(dma_buf_priv->buf, (O_CLOEXEC | O_RDWR));
					if (pmap_info->fd < 0) {
						V_DBG(VPU_DBG_ERROR, "phys:0x%lx size:0x%lx.. dma_buf_fd(buf)", pmap_info->phys, pmap_info->size);
						dma_buf_put(dma_buf_priv->buf);
						free_obj = 1;
						ret = -1;
					} else {
						ret = 0;
#ifdef CONFIG_DEBUG_FS
						dma_buf_info_add(dma_buf_priv, pmap_info->fd);
#endif
					}

					V_DBG(VPU_DBG_DETAIL, "call dma_buf_export with phys:0x%lx, size:%lu(0x%lx), dmabuf_id:%d", pmap_info->phys, pmap_info->size, pmap_info->fd);
				}
			} else {
				V_DBG(VPU_DBG_ERROR, "phys:0x%lx size:0x%lx.. dma_buf_export() failed", pmap_info->phys, pmap_info->size);
				free_obj = 1;
				ret = -1;
			}
		}
	} else {
		V_DBG(VPU_DBG_ERROR, "phys:0x%lx size:0x%lx.. kzalloc() failed", pmap_info->phys, pmap_info->size);
		ret = -1;
	}

	if (free_obj == 1) {
		kfree(dma_buf_priv);
		dma_buf_priv = NULL;
	}

	return ret;
}
EXPORT_SYMBOL(tcc_mem_create_dma_buf);

int tcc_mem_release_dma_buf(int ifd)
{
	int ret = 0;
	struct dma_buf *dmabuf = NULL;

	dmabuf = dma_buf_get(ifd);
	if (IS_ERR_OR_NULL(dmabuf)) {
		//V_DBG(VPU_DBG_ERROR, "fd %d, IS_ERR_OR_NULL(dmabuf)", ifd);
		return -EINVAL;
	}

	V_DBG(VPU_DBG_DETAIL, "fd %d releasing dma_buf", ifd);

	/*
	 * Do NOT free dma_buf_priv here!
	 * DMA-BUF framework will automatically call tcc_dma_buf_release()
	 * when the reference count reaches zero.
	 * The release callback will properly clean up all resources.
	 */

	// Release dma_buf reference
	dma_buf_put(dmabuf);

	return ret;
}
EXPORT_SYMBOL(tcc_mem_release_dma_buf);


int tcc_mem_dma_buf_to_pmap(struct device *device, VPU_PhyMemInfo_t *pmap_info)
{
	struct dma_buf *dmabuf = NULL;
	struct dma_buf_attachment *attachment = NULL;
	struct sg_table *sgt = NULL;
	struct file *file = NULL;
	int ret = 0;

	file = fget(pmap_info->fd);
	if (file == NULL) {
		V_DBG(VPU_DBG_ERROR, "invalid fd: %d", pmap_info->fd);
		ret = -EINVAL;
	} else {
		// dma_buf_get: Retrieve DMA-Buf from the file descriptor
		dmabuf = dma_buf_get(pmap_info->fd);
		if (IS_ERR(dmabuf)) {
			ret = PTR_ERR(dmabuf);
			V_DBG(VPU_DBG_ERROR, "Failed to get dma_buf from fd: %d, error: %d", pmap_info->fd, ret);
		} else {
			// dma_buf_attach: Attach the DMA-Buf to the specified device
			attachment = dma_buf_attach(dmabuf, device);
			if (IS_ERR(attachment)) {
				ret = PTR_ERR(attachment);
				V_DBG(VPU_DBG_ERROR, "Failed to attach dma_buf to device, error: %d", ret);
			} else {
				// dma_buf_map_attachment: Map the DMA-Buf to physical memory
				sgt = dma_buf_map_attachment(attachment, DMA_BIDIRECTIONAL);
				if (IS_ERR(sgt)) {
					ret = PTR_ERR(sgt);
					V_DBG(VPU_DBG_ERROR, "Failed to map dma_buf to physical memory, error: %d", ret);
				} else {
					// Scatterlist processing: Use the first SG entry (physical address)
					if (sgt->nents > 0) {
						struct scatterlist *sg = sgt->sgl;

						pmap_info->phys = sg_dma_address(sg);
						pmap_info->size = sg_dma_len(sg);
						V_DBG(VPU_DBG_ERROR, "DMA Addr: 0x%llx, Size: %zu", (unsigned long long)pmap_info->phys, pmap_info->size);
					} else {
						V_DBG(VPU_DBG_ERROR, "No valid scatterlist entry found");
					}

					// Unmap the attachment mapping
					dma_buf_unmap_attachment(attachment, sgt, DMA_BIDIRECTIONAL);
				}

				// Detach the dma_buf attachment
				dma_buf_detach(dmabuf, attachment);
			}

			// Release the dma_buf reference
			dma_buf_put(dmabuf);
		}

		// Release the file reference from fget()
		fput(file);
	}

	return ret;
}
EXPORT_SYMBOL(tcc_mem_dma_buf_to_pmap);

#ifdef CONFIG_COMPAT
static long vmem_compat_ioctl(struct file *filep, unsigned int cmd,
				  unsigned long arg)
{
	return vmem_ioctl(filep, cmd, (unsigned long)compat_ptr(arg));
}
#endif

static unsigned int vmem_poll(struct file *filp, poll_table *wait)
{
	unsigned int ret = 0U;
/*
	vpu_dec_drv_t *vdata = (vpu_dec_drv_t *)filp->private_data;

	if (vpu_data == NULL) {
		ret = (unsigned int)POLLERR | (unsigned int)POLLNVAL;
	} else {
		if (vdata->drv_poll_data.count == 0U) {
			poll_wait(filp, &(vpu_data->wq), wait);
		}

		if (vdata->drv_poll_data.count > 0U) {
			atomic_dec(&vdata->drv_poll_data.count);
			ret = (unsigned int)POLLIN;
		}
	}
*/
	return ret;
}

static int vmem_open(struct inode *pinode, struct file *filp)
{
	int ret = 0;
	struct miscdevice *mdev;
	struct platform_device *pdev;

	// Get miscdevice from inode
	mdev = container_of(filp->private_data, struct miscdevice, fops);

	// Get platform_device
	if (mdev->parent != NULL) {
		pdev = to_platform_device(mdev->parent);
		// Store pdev in file->private_data
		filp->private_data = pdev;
	} else {
		ret = -ENODEV;
	}

	return ret;
}

static int vmem_release(struct inode *pinode, struct file *filp)
{
	V_DBG(VPU_DBG_CLOSE, "Out!!");
	return 0;
}

static int vmem_mmap(struct file *filep, struct vm_area_struct *vma)
{
	int ret = 0;

#if defined(CONFIG_TCC_MEM)
	if (range_is_allowed(vma->vm_pgoff, (vma->vm_end >= vma->vm_start) ? (vma->vm_end - vma->vm_start) : 0U) < 0) {
		V_DBG(VPU_DBG_ERROR,
			"mem_mmap: this address is not allowed");
		ret = -EAGAIN;
	}
#endif
	if (ret == 0) {
		vma->vm_page_prot = vmem_get_pgprot(vma->vm_page_prot, vma->vm_pgoff);
		if (remap_pfn_range(vma, vma->vm_start, vma->vm_pgoff, (vma->vm_end - vma->vm_start), vma->vm_page_prot) != 0) {
			V_DBG(VPU_DBG_ERROR, "mem_mmap :: remap_pfn_range failed");
			ret = -EAGAIN;
		} else {
			vma->vm_ops = NULL;
			vetc_vm_flags_set(vma, (VM_IO | VM_DONTEXPAND | VM_PFNMAP));
		}
	}

	return ret;
}

static const struct file_operations vdev_mem_fops = {
	.owner = THIS_MODULE,
	.open = vmem_open,
	.release = vmem_release,
	.mmap = vmem_mmap,
	.unlocked_ioctl = vmem_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = vmem_compat_ioctl,
#endif
	.poll = vmem_poll,
};

static struct miscdevice vmem_misc_device = {
	MISC_DYNAMIC_MINOR,
	MEM_NAME,
	&vdev_mem_fops,
};

int vmem_probe(struct platform_device *pdev)
{
	int ret = 0;

	if (misc_register(&vmem_misc_device) != 0) {
		(void)pr_info("VPU mem: Couldn't register device.\n");
		ret = -EBUSY;
	} else {
		mutex_init(&buff_io_mutex);
#ifdef CONFIG_DEBUG_FS
		vpu_debugfs_init();
#endif
	}

	vmem_misc_device.parent = &pdev->dev;
	platform_set_drvdata(pdev, &vmem_misc_device);

	return ret;
}

#ifdef CONFIG_DEBUG_FS
static int dma_buf_info_show(struct seq_file *m, void *v)
{
	struct dma_buf_info_entry *entry;
	unsigned long total_size = 0;
	int count = 0;

	seq_printf(m, "%-6s %-18s %-18s %-12s %-10s\n",
		   "FD", "Physical Addr", "Virtual Addr", "Size (bytes)", "Refcount");
	seq_printf(m, "%-6s %-18s %-18s %-12s %-10s\n",
		   "---", "---------------", "---------------", "------------", "--------");

	mutex_lock(&dma_buf_info_mutex);
	list_for_each_entry(entry, &dma_buf_info_list, list) {
		struct tcc_dma_buf_priv *priv = entry->priv;
		unsigned long refcount = 0;

		if (priv == NULL) {
			continue;
		}

		if (priv->buf != NULL) {
			/* Get reference count from dma_buf file */
			struct dma_buf *dmabuf = priv->buf;
			if (dmabuf != NULL && dmabuf->file != NULL) {
				refcount = atomic_long_read(&dmabuf->file->f_count);
			}
		}

		seq_printf(m, "%-6d 0x%016llx 0x%016llx %-12zu %-10lu\n",
			   entry->fd,
			   (unsigned long long)priv->phys,
#ifdef USE_VPU_SMMU
			   (unsigned long long)(unsigned long)priv->virt,
#else
			   0ULL,
#endif
			   priv->size,
			   refcount);

		total_size += priv->size;
		count++;
	}
	mutex_unlock(&dma_buf_info_mutex);

	seq_printf(m, "\nTotal buffers: %d\n", count);
	seq_printf(m, "Total size: %lu bytes (%lu KB, %lu MB)\n",
		   total_size, total_size / 1024, total_size / (1024 * 1024));

	return 0;
}

static int dma_buf_info_open(struct inode *inode, struct file *file)
{
	return single_open(file, dma_buf_info_show, NULL);
}

static const struct file_operations dma_buf_info_fops = {
	.open = dma_buf_info_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static void vpu_debugfs_init(void)
{
	vpu_debugfs_dir = debugfs_create_dir("vpu", NULL);
	if (IS_ERR_OR_NULL(vpu_debugfs_dir)) {
		V_DBG(VPU_DBG_ERROR, "Failed to create vpu debugfs directory");
		return;
	}

	vpu_debugfs_dma_buf_info = debugfs_create_file("dma_buf_info", 0444,
							vpu_debugfs_dir, NULL,
							&dma_buf_info_fops);
	if (IS_ERR_OR_NULL(vpu_debugfs_dma_buf_info)) {
		V_DBG(VPU_DBG_ERROR, "Failed to create dma_buf_info debugfs file");
		debugfs_remove_recursive(vpu_debugfs_dir);
		vpu_debugfs_dir = NULL;
	}
}

static void vpu_debugfs_exit(void)
{
	if (vpu_debugfs_dir != NULL) {
		debugfs_remove_recursive(vpu_debugfs_dir);
		vpu_debugfs_dir = NULL;
		vpu_debugfs_dma_buf_info = NULL;
	}
}
#else
static inline void vpu_debugfs_init(void) { }
static inline void vpu_debugfs_exit(void) { }
#endif

VREMOVE_RET_TYPE vmem_remove(struct platform_device *pdev)
{
	misc_deregister(&vmem_misc_device);
#ifdef CONFIG_DEBUG_FS
	vpu_debugfs_exit();
#endif

	VREMOVE_RETURN();
}
