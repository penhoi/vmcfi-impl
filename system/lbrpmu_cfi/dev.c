#include "lbrpmu_cfi.h"
#include "xringdef.h"
#include <asm/msr.h>
#include <asm/processor-flags.h>
#include <asm/processor.h>
#include <linux/cpu.h>
#include <linux/ctype.h>
#include <linux/dcache.h>
#include <linux/delay.h>
#include <linux/fs.h>
#include <linux/gfp.h>
#include <linux/io.h>
#include <linux/kallsyms.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/kvm_host.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/nodemask.h>
#include <linux/sched.h>
#include <linux/syscore_ops.h>
#include <linux/types.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <trace/events/sched.h>

/************************************************vmxmsr_config_ent********************************/
// Count occupied entries
int vmxmsr_config_ent__countused(void)
{
    struct vmxmsr_config_ent* ents = vmxmsr_cfgs->ents;
    unsigned int i, cnt = 0;

    pr_info("%s\n", __FUNCTION__);
    for (i = 0; i < vmxmsr_cfgs->nr_ent_total; i++)
    {
        if (ents[i].occupied)
            cnt++;
    }
    return cnt;
}

struct vmxmsr_config_ent* vmxmsr_config_ent__acquireUnmappedOne(void)
{
    struct vmxmsr_config_ent* ents = vmxmsr_cfgs->ents;
    unsigned int i;

    pr_info("%s\n", __FUNCTION__);
    for (i = 0; i < vmxmsr_cfgs->nr_ent_total; i++)
    {
        if (ents[i].occupied && !ents[i].mapped)
        {
            ents[i].mapped = true;
            return &ents[i];
        }
    }
    return NULL;
}

void vmxmsr_config_ent__releaseMappedOne(struct vmxmsr_config_ent* ent)
{
    pr_info("%s\n", __FUNCTION__);
    ent->mapped = false;
}

/******************************************file operation handlers********************************/
static int lbrpmu_cfi__mmap(struct file* file, struct vm_area_struct* vma)
{
    unsigned long lbr_bufsz = PAGE_SIZE << LBR_BUFFER_ORDER;
    unsigned long vma_len = vma->vm_end - vma->vm_start;
    struct vmxmsr_config_ent* ent;

    pr_info("%s\n", __FUNCTION__);
    vma->vm_flags &= ~VM_MAYWRITE;
    if (vma_len % PAGE_SIZE || vma_len != lbr_bufsz || vma->vm_pgoff)
        return -EINVAL;

    if (vma->vm_flags & VM_WRITE)
        return -EPERM;

    ent = (struct vmxmsr_config_ent*)file->private_data;
    return remap_pfn_range(vma, vma->vm_start, __pa(ent->LBRRcd_mmapping_buffer) >> PAGE_SHIFT,
        lbr_bufsz, vma->vm_page_prot);
}

static int lbrpmu_cfi__close(struct inode* inod, struct file* file)
{
    if (file->private_data != NULL)
    {
        struct vmxmsr_config_ent* ent = (struct vmxmsr_config_ent*)file->private_data;
        if (ent != NULL)
            vmxmsr_config_ent__releaseMappedOne(ent);
    }
    return 0;
}

static long lbrpmu_cfi__ioctl(struct file* file, unsigned int cmd, unsigned long arg)
{
    switch (cmd)
    {
    case LBRPMU_CFI_GET_VCPUCNT:
    {
        int num = vmxmsr_config_ent__countused();
        return put_user(num, (int*)arg);
    }

    case LBRPMU_CFI_GET_BUFSIZE:
    {
        long sz = PAGE_SIZE << LBR_BUFFER_ORDER;
        return put_user(sz, (int*)arg);
    }

    case LBRPMU_CFI_BIND_VCPU:
    {
        struct vmxmsr_config_ent* ent = vmxmsr_config_ent__acquireUnmappedOne();
        if (ent != NULL)
        {
            file->private_data = (void*)ent;
            return put_user((long)ent, (long*)arg);
        }
        else
        {
            pr_err("%s system is corrupted?\n", __FUNCTION__);
            return -EIO;
        }
    }

    case LBRPMU_CFI_FREE_VCPU:
    {
        // Dont use \c arg
        struct vmxmsr_config_ent* ent = (struct vmxmsr_config_ent*)file->private_data;
        if (ent != NULL)
        {
            vmxmsr_config_ent__releaseMappedOne(ent);
            file->private_data = NULL;
        }
        return 0;
    }

    default:
        return -ENOTTY;
    }
}

static const struct file_operations lbrpmu_cfi_fops = {
    .owner = THIS_MODULE,
    .mmap = lbrpmu_cfi__mmap,
    .release = lbrpmu_cfi__close,
    .unlocked_ioctl = lbrpmu_cfi__ioctl,
    .llseek = noop_llseek,
};

static struct miscdevice lbrpmu_cfi_miscdev = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "lbrpmu-cfi",
    .fops = &lbrpmu_cfi_fops,
    .mode = (S_IRUGO),
};

bool extra_misc_init(void)
{
    int err;

    err = misc_register(&lbrpmu_cfi_miscdev);
    if (err < 0)
    {
        pr_err("Cannot register lbrpmu-cfi device\n");
        return false;
    }

    // if (dumpvmcs_flag_ptr)
    //     *dumpvmcs_flag_ptr = 1;

    return true;
}

void extra_misc_fini(void)
{
    misc_deregister(&lbrpmu_cfi_miscdev);

    // if (dumpvmcs_flag_ptr)
    //     *dumpvmcs_flag_ptr = 0;
}
