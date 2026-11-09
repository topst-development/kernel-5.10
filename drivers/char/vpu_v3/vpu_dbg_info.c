// SPDX-License-Identifier: BSD-3-Clause OR GPL-2.0
/*
 * Copyright 2025 Telechips Inc.
 * Contact: jayhouse@telechips.com
 */

#include "vpu_dbg_info.h"
#include "vpu_mgr_context.h"
#include <video/telechips/vpu_v3/tcc_vpu_v3_version.h>

int gs_iDebugTimeMeasure = INITIAL_ZERO;
int gs_iDebugCqCount = INITIAL_ZERO;
int gs_iDebugLogInfo = INITIAL_ZERO;

// VPU memtrace variables
unsigned int vpu_memtrace_enable = (unsigned int)INITIAL_ZERO;
unsigned int vpu_memtrace_show_block = (unsigned int)INITIAL_ZERO;

#define KERN_LOCAL_LOG_LEVEL KERN_WARNING

static struct kobject *vpudebug_kobj = INITIAL_NULL;
static atomic_t atomicVpuTimeMeasure;
static atomic_t atomicVpuCqCount;
static atomic_t atomicVpuLogInfo;

// TIME MEASURE
//  usage: echo {value} > /sys/kernel/vpudebug/vpu_time_measure //{value}: 0,1,2
// VPU CQ Count
//  usage: echo {value} > /sys/kernel/vpudebug/vpu_cq_count //{value}: 0,1,2
// VPU Log Info
//  usage: echo {value} > /sys/kernel/vpudebug/vpu_log_info //{value}:  0 : 0
//																		1 : 1
//																		2 : 1X
//																		4 : 1XX
//																		8 : 1XXX
//																		16: 1XXXX for vp9_superframe
// VPU Capability (Version + Decoder + Encoder)
//  usage: cat /sys/kernel/vpudebug/vpu_capa
// VPU Memory Trace Enable
//  usage: echo {value} > /sys/kernel/vpudebug/vpu_memtrace_enable //{value}: 0,1
//  usage: cat /sys/kernel/vpudebug/vpu_memtrace_enable
// VPU Memory Trace Show Block
//  usage: echo {value} > /sys/kernel/vpudebug/vpu_memtrace_show_block //{value}: 0,1
//  usage: cat /sys/kernel/vpudebug/vpu_memtrace_show_block
// VPU Memory Trace Status
//  usage: cat /sys/kernel/vpudebug/vpu_memtrace_status

//-------------------------------------------------------------------------------
static void vpudebug_attr_time_measure_set(int value)
{
	printk(KERN_LOCAL_LOG_LEVEL "%s : time measure = %d \n", __func__, value);
	atomic_set(&atomicVpuTimeMeasure, value);
	//vpudebug_set_attr_vpu_4kd2_time_measure(value); //vpu_4kd2_mgr
	gs_iDebugTimeMeasure = value;
}
static void vpudebug_attr_cq_count_set(int value)
{
	printk(KERN_LOCAL_LOG_LEVEL "%s : cq_count = %d \n", __func__, value);
	atomic_set(&atomicVpuCqCount, value);
	//vpudebug_set_attr_vpu_4kd2_cq_count(value); //vpu_4kd2_mgr
	gs_iDebugCqCount = value;
}
static void vpudebug_attr_log_info_set(int value)
{
	printk(KERN_LOCAL_LOG_LEVEL "%s : log_info = %d \n", __func__, value);
	atomic_set(&atomicVpuLogInfo, value);
	//vpudebug_set_attr_vpu_dec_log_info(value);  //vpu_dec
	//vpudebug_set_attr_vpu_4kd2_log_info(value); //vpu_4kd2_mgr
	gs_iDebugLogInfo = value;
}
//-------------------------------------------------------------------------------
static ssize_t vpudebug_attr_time_measure_show(
	struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", atomic_read(&atomicVpuTimeMeasure));
}
static ssize_t vpudebug_attr_cq_count_show(
	struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", atomic_read(&atomicVpuCqCount));
}
static ssize_t vpudebug_attr_log_info_show(
	struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", atomic_read(&atomicVpuLogInfo));
}

// VPU Memory Trace Enable/Show Block getter/setter functions
int get_memtrace_enable(void)
{
	return vpu_memtrace_enable;
}
EXPORT_SYMBOL(get_memtrace_enable);

void set_memtrace_enable(int value)
{
	vpu_memtrace_enable = (unsigned int)value;
}
EXPORT_SYMBOL(set_memtrace_enable);

int get_memtrace_show_block(void)
{
	return vpu_memtrace_show_block;
}
EXPORT_SYMBOL(get_memtrace_show_block);

void set_memtrace_show_block(int value)
{
	vpu_memtrace_show_block = (unsigned int)value;
}
EXPORT_SYMBOL(set_memtrace_show_block);

// VPU Memory Trace Enable show/store functions
static ssize_t vpudebug_attr_memtrace_enable_show(
	struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", get_memtrace_enable());
}

static ssize_t vpudebug_attr_memtrace_enable_store(
	struct device *dev, struct device_attribute *attr, const char *buf,
	size_t count)
{
	unsigned long data = 0;

	data = simple_strtoul(buf, NULL, 0);
	printk(KERN_LOCAL_LOG_LEVEL "%s : memtrace_enable = %lu \n", __func__, data);
	set_memtrace_enable((int)data);
	return count;
}

// VPU Memory Trace Show Block show/store functions
static ssize_t vpudebug_attr_memtrace_show_block_show(
	struct device *dev, struct device_attribute *attr, char *buf)
{
	return sprintf(buf, "%d\n", get_memtrace_show_block());
}

static ssize_t vpudebug_attr_memtrace_show_block_store(
	struct device *dev, struct device_attribute *attr, const char *buf,
	size_t count)
{
	unsigned long data = 0;

	data = simple_strtoul(buf, NULL, 0);
	printk(KERN_LOCAL_LOG_LEVEL "%s : memtrace_show_block = %lu \n", __func__, data);
	set_memtrace_show_block((int)data);
	return count;
}

// VPU Memory Trace Status show function
static ssize_t vpudebug_attr_memtrace_status_show(
	struct device *dev, struct device_attribute *attr, char *buf)
{
	int mem_usage_result;

	// This will print detailed leak info to dmesg and return alloc count or size
	mem_usage_result = VPU_mem_usage();

	return sprintf(buf, "%d\n", mem_usage_result);
}

// VPU Capability show function (Version + Decoder + Encoder)
static ssize_t vpudebug_attr_capa_show(
	struct device *dev, struct device_attribute *attr, char *buf)
{
	vpu_capability_t *capability = NULL;
	unsigned int i;
	int len = 0;

	len += sprintf(buf + len, "VPU Driver Version: %s\n\n",
		VPU_V3_DRIVER_VERSION);

	// Output decoder capability
	capability = VPU_alloc(sizeof(vpu_capability_t));
	if (capability != NULL) {
		vetc_memset(capability, 0x00, sizeof(vpu_capability_t), 0);
		if (vmgr_get_capability(VPU_OP_TYPE_DEC, capability) == 0) {
			len += sprintf(buf + len, "Decoder Capability:\n");
			len += sprintf(buf + len, "Number of codecs: %u\n", capability->num_of_codec_cap);
			if (capability->num_of_codec_cap > 0) {
				len += sprintf(buf + len, "Codec | Profile | Level | Max Resolution\n");
				for (i = 0; i < capability->num_of_codec_cap && i < VPU_V3_MAX_CAP; i++) {
					len += sprintf(buf + len, "  [%u] %s | %s | %s | %ux%u@%ufps\n",
						i,
						capability->codec_caps[i].support_codec,
						capability->codec_caps[i].support_profile,
						capability->codec_caps[i].support_level,
						capability->codec_caps[i].max_width,
						capability->codec_caps[i].max_height,
						capability->codec_caps[i].max_fps);
				}
			}
		} else {
			len += sprintf(buf + len, "Failed to get decoder capability\n");
		}
		VPU_free(capability);
		capability = NULL;
	} else {
		len += sprintf(buf + len, "Failed to allocate memory for decoder capability\n");
	}

	len += sprintf(buf + len, "\n");

	// Output encoder capability
	capability = VPU_alloc(sizeof(vpu_capability_t));
	if (capability != NULL) {
		vetc_memset(capability, 0x00, sizeof(vpu_capability_t), 0);
		if (vmgr_get_capability(VPU_OP_TYPE_ENC, capability) == 0) {
			len += sprintf(buf + len, "Encoder Capability:\n");
			len += sprintf(buf + len, "Number of codecs: %u\n", capability->num_of_codec_cap);
			if (capability->num_of_codec_cap > 0) {
				len += sprintf(buf + len, "Codec | Profile | Level | Max Resolution\n");
				for (i = 0; i < capability->num_of_codec_cap && i < VPU_V3_MAX_CAP; i++) {
					len += sprintf(buf + len, "  [%u] %s | %s | %s | %ux%u@%ufps\n",
						i,
						capability->codec_caps[i].support_codec,
						capability->codec_caps[i].support_profile,
						capability->codec_caps[i].support_level,
						capability->codec_caps[i].max_width,
						capability->codec_caps[i].max_height,
						capability->codec_caps[i].max_fps);
				}
			}
		} else {
			len += sprintf(buf + len, "Failed to get encoder capability\n");
		}
		VPU_free(capability);
		capability = NULL;
	} else {
		len += sprintf(buf + len, "Failed to allocate memory for encoder capability\n");
	}

	return len;
}

//-------------------------------------------------------------------------------
static ssize_t vpudebug_attr_time_measure_store(
	struct device *dev, struct device_attribute *attr, const char *buf,
	size_t count)
{
	unsigned long data = 0;

	data = simple_strtoul(buf, NULL, 0);
	printk(KERN_LOCAL_LOG_LEVEL "%s : data = %lu (0x%lx) \n", __func__, data, data);
	vpudebug_attr_time_measure_set(data);
	atomic_set(&atomicVpuTimeMeasure, (int)data);
	return count;
}
static ssize_t vpudebug_attr_cq_count_store(
	struct device *dev, struct device_attribute *attr, const char *buf,
	size_t count)
{
	unsigned long data = 0;

	data = simple_strtoul(buf, NULL, 0);
	printk(KERN_LOCAL_LOG_LEVEL "%s : data = %lu (0x%lx) \n", __func__, data, data);
	vpudebug_attr_cq_count_set(data);
	atomic_set(&atomicVpuCqCount, (int)data);
	return count;
}
static ssize_t vpudebug_attr_log_info_store(
	struct device *dev, struct device_attribute *attr, const char *buf,
	size_t count)
{
	unsigned long data = 0;

	data = simple_strtoul(buf, NULL, 0);
	printk(KERN_LOCAL_LOG_LEVEL "%s : data = %lu (0x%lx) \n", __func__, data, data);
	vpudebug_attr_log_info_set(data);
	atomic_set(&atomicVpuLogInfo, (int)data);
	return count;
}

//-------------------------------------------------------------------------------
static DEVICE_ATTR(vpu_time_measure, S_IRUGO | S_IWUSR | S_IWGRP,
	vpudebug_attr_time_measure_show, vpudebug_attr_time_measure_store);
static DEVICE_ATTR(vpu_cq_count, S_IRUGO | S_IWUSR | S_IWGRP,
	vpudebug_attr_cq_count_show, vpudebug_attr_cq_count_store);
static DEVICE_ATTR(vpu_log_info, S_IRUGO | S_IWUSR | S_IWGRP,
	vpudebug_attr_log_info_show, vpudebug_attr_log_info_store);
static DEVICE_ATTR(vpu_memtrace_enable, S_IRUGO | S_IWUSR | S_IWGRP,
	vpudebug_attr_memtrace_enable_show, vpudebug_attr_memtrace_enable_store);
static DEVICE_ATTR(vpu_memtrace_show_block, S_IRUGO | S_IWUSR | S_IWGRP,
	vpudebug_attr_memtrace_show_block_show, vpudebug_attr_memtrace_show_block_store);
static DEVICE_ATTR(vpu_memtrace_status, S_IRUGO, vpudebug_attr_memtrace_status_show, NULL);
static DEVICE_ATTR(vpu_capa, S_IRUGO, vpudebug_attr_capa_show, NULL);

//-------------------------------------------------------------------------------
static struct attribute *vpudebug_attributes[] = {
	&dev_attr_vpu_time_measure.attr,
	&dev_attr_vpu_cq_count.attr,
	&dev_attr_vpu_log_info.attr,
	&dev_attr_vpu_memtrace_enable.attr,
	&dev_attr_vpu_memtrace_show_block.attr,
	&dev_attr_vpu_memtrace_status.attr,
	&dev_attr_vpu_capa.attr,
	NULL
};
static struct attribute_group vpudebug_attribute_group = {
	.attrs = vpudebug_attributes
};

//-------------------------------------------------------------------------------
void vpudebug_attr_init(void)
{
	if (vpudebug_kobj == NULL) {
		int err = 0;
		vpudebug_kobj = kobject_create_and_add("vpudebug", kernel_kobj);
		if (!vpudebug_kobj) {
			printk(KERN_EMERG "\x1b[47m \x1b[31m %s kobject_create_and_add failed err %d \x1b[0m\n", __func__, err);
			return;
		}

		vpudebug_attr_time_measure_set(0); // default
		//printk(KERN_LOCAL_LOG_LEVEL "%s %d \n", __func__, __LINE__);
		vpudebug_attr_cq_count_set(0);	   // default
		//printk(KERN_LOCAL_LOG_LEVEL "%s %d \n", __func__, __LINE__);
		vpudebug_attr_log_info_set(0);	   // default
		//printk(KERN_LOCAL_LOG_LEVEL "%s %d \n", __func__, __LINE__);

		err = sysfs_create_group(
			vpudebug_kobj, &vpudebug_attribute_group);
		if (err) {
			kobject_put(vpudebug_kobj);
		}

		if (err < 0) {
			printk(KERN_EMERG "\x1b[47m \x1b[31m %s sysfs_create_group failed err %d \x1b[0m\n", __func__, err);
		}
	}
}

void vpudebug_attr_deinit(void)
{
	if (vpudebug_kobj != NULL) {
		sysfs_remove_group(vpudebug_kobj, &vpudebug_attribute_group);

		kobject_del(vpudebug_kobj);
		kobject_put(vpudebug_kobj);
		vpudebug_kobj = NULL;
	}
}
