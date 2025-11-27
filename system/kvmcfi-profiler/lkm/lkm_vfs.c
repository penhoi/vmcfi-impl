#include "../com/rcdbuf.h"
#include "vmcs_msrconfig.h"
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
struct MSRCFGMD_ModuVer *vmxmsr_config_ent__acquire_UnmappedMD(void)
{
    printk(KERN_INFO "%s\n", __FUNCTION__);
    BUG_ON(MSRCFGMDMgr == NULL);
    struct MSRCFGMD_ModuVer **MDPtr = MSRCFGMDMgr->MDArr;

    for (int i = 0; i < MSRCFGMDMgr->nr_ent_inuse; i++)
    {
        struct MSRCFGMD_ModuVer *MD = MDPtr[i];
        if (MD->MDinuse && !MD->mmapped)
        {
            MD->mmapped = true;
            return MD;
        }
    }
    return NULL;
}

void vmxmsr_config_ent__release_MappedMD(struct MSRCFGMD_ModuVer *MD)
{
    printk(KERN_INFO "%s\n", __FUNCTION__);
    MD->mmapped = false;
}

/******************************************file operation handlers********************************/
static int kvmcfi_open(struct inode *inode, struct file *file)
{
    printk(KERN_INFO "%s\n", __FUNCTION__);

    struct MSRCFGMD_ModuVer *MD = vmxmsr_config_ent__acquire_UnmappedMD();
    file->private_data = (void *)MD;

    if (MD)
        return 0; // Return success
    else
        return -EIO; // System is corrupted?
}

static int kvmcfi__mmap(struct file *file, struct vm_area_struct *vma)
{
    printk(KERN_INFO "%s\n", __FUNCTION__);

    struct MSRCFGMD_ModuVer *MD = (struct MSRCFGMD_ModuVer *)file->private_data;
    if (!MD || !MD->LBRRcd_DumpMgr || (vma->vm_pgoff != 0))
        return -EINVAL;
    // fi

    struct LBRRcd_DumpBufMgr *MGR = MD->LBRRcd_DumpMgr;
    struct LBRRcd_DumpBuf *buf_ptr = MGR->buffers;
    unsigned long vma_len = vma->vm_end - vma->vm_start;
    if ((vma_len != MGR->total_buflen) || !buf_ptr->rcd_ptr)
        return -EINVAL;
    // fi

    unsigned long vm_addr = vma->vm_start;
    unsigned long pfn = __pa(MGR) >> PAGE_SHIFT; // physical address of kernel memory
    remap_pfn_range(vma, vm_addr, pfn, PAGE_SIZE, vma->vm_page_prot);
    vm_addr += PAGE_SIZE;
    do
    {
        // physical address of kernel memory
        pfn = __pa(buf_ptr->rcd_ptr) >> PAGE_SHIFT;
        remap_pfn_range(vma, vm_addr, pfn, buf_ptr->rcd_siz, vma->vm_page_prot);

        vm_addr += buf_ptr->rcd_siz;
        buf_ptr = buf_ptr->next;
    } while ((buf_ptr != MGR->buffers) && buf_ptr->rcd_ptr);

    return 0; // Return success
}

static int kvmcfi__close(struct inode *inod, struct file *file)
{
    struct MSRCFGMD_ModuVer *MD = (struct MSRCFGMD_ModuVer *)file->private_data;
    if (MD)
        vmxmsr_config_ent__release_MappedMD(MD);

    return 0; // Return success
}

static long kvmcfi__ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    switch (cmd)
    {
    case LBRPMU_CFI_GET_BUFSIZE:
    {
        struct MSRCFGMD_ModuVer *ent = (struct MSRCFGMD_ModuVer *)file->private_data;
        if (ent && ent->LBRRcd_DumpMgr)
        {
            struct LBRRcd_DumpBufMgr *MGR = ent->LBRRcd_DumpMgr;
            return put_user(MGR->total_buflen, (int *)arg);
        }
        return put_user(0, (int *)arg);
    }
    break;

    default:
        return -ENOTTY;
    }
}

static const struct file_operations kvmcfi_fops = {
    .owner = THIS_MODULE,
    .open = kvmcfi_open,
    .mmap = kvmcfi__mmap,
    .release = kvmcfi__close,
    .unlocked_ioctl = kvmcfi__ioctl,
    .llseek = noop_llseek,
};

static struct miscdevice kvmcfi_miscdev = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "controlflow-profiler",
    .fops = &kvmcfi_fops,
    .mode = (S_IRUGO),
};

bool kvmvcfi_misc_init(void)
{
    int err;

    err = misc_register(&kvmcfi_miscdev);
    if (err < 0)
    {
        pr_err("Cannot register lbrpmu-cfi device\n");
        return false;
    }
    else
    {
        return true;
    }
}

void kvmcfi_misc_fini(void)
{
    misc_deregister(&kvmcfi_miscdev);
}
