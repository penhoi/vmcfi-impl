#include "vmcs_msrconfig.h"
#include "../com/rcdbuf.h"
#include "msr-index.h"
#include "vmcs.h"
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

#define MSRCFG_ENTRYLOAD_MAXCAP 20
#define MSRCFG_EXITLOAD_MAXCAP 20
#define MSRCFG_EXITSTORE_MAXCAP 60

/*************************************************************************************/
bool VMEXIT_DEBUGCTRL_NOSAVE = false;
bool VMEXIT_PERFGCTRL_LOAD0 = false;
bool VMEXIT_PERFGCTRL_NOSAVE = false;
bool VMEXIT_LBRCTRL_CLEAR = false;
bool VMENTRY_DEBUGCTRL_LOADED = false;
bool VMENTRY_PERFGCTRL_LOADED = false;
bool VMENTRY_LBRCTRL_LOADED = false;
int VMEXIT_MSRSTORE_LBRTOS_INDEX = 0;
int VMEXIT_MSRSTORE_PERFSTATUS_INDEX = 0;
int VMEXIT_MSRSTORE_PMC0_INDEX = 0;
int VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX = 0;
int VMEXIT_MSRSTORE_LBRSTK_TOIP0_INDEX = 1;
int VMEXIT_MSRSTORE_LBRSTK_INFO0_INDEX = 2;
int LBRSTACK_SIZE = 32; // Updated in msrcfg_loadstoremsr_init()
u64 GUEST_DEBUG_CTRL = 0UL;
u64 GUEST_PERF_GLOBAL_CTRL = 0UL;
u64 GUEST_BRANCH_FILTERING = 0UL;
u64 PMCMSR_INIT_VALUE = 0UL;

struct MSRCFGMD_Manager *MSRCFGMDMgr = NULL;
int CPU_VMX_VERSION = 0;

/**----------------------------------------------------------------------------
 * @brief Manager for MSRCFGMD_ModuVer instances.
 * @return 0 if successful, otherwise returns -1
 */
void msrcfg_loadstoremsr_setlayout(struct MSRCFGMD_ModuVer *MD);
int vmcscfg__create_manager(void)
{
#define VMXMSR_CFGBUF_ORDER 3 // define the number of buffers in pool

    void *buf = (void *)__get_free_pages(GFP_KERNEL | __GFP_ZERO, VMXMSR_CFGBUF_ORDER);
    if (!buf)
        return -ENOMEM;
    // end if()

    MSRCFGMDMgr = (struct MSRCFGMD_Manager *)buf;
    MSRCFGMDMgr->start_va = buf;
    MSRCFGMDMgr->start_pa = __pa(buf);
    MSRCFGMDMgr->buf_size = PAGE_SIZE << VMXMSR_CFGBUF_ORDER;
    MSRCFGMDMgr->pg_order = VMXMSR_CFGBUF_ORDER;
    MSRCFGMDMgr->nr_ent_total = (1 << VMXMSR_CFGBUF_ORDER) - 1;
    MSRCFGMDMgr->nr_ent_inuse = 0;

    struct MSRCFGMD_ModuVer **MDPtr = MSRCFGMDMgr->MDArr;
    char *pgaddr = (char *)buf + PAGE_SIZE;
    for (int i = 0; i < MSRCFGMDMgr->nr_ent_total; i++)
    {
        // Every MSRCFGMD_ModuVer instance starts at the beginning of a memory page.
        struct MSRCFGMD_ModuVer *MD = (struct MSRCFGMD_ModuVer *)pgaddr;
        MD->kernver = NULL;
        MD->start_va = pgaddr;
        MD->start_pa = __pa(pgaddr);
        MD->LBRRcd_DumpMgr = NULL;
        MD->MDinuse = MD->mmapped = false;

        msrcfg_loadstoremsr_setlayout(MD);

        MDPtr[i] = MD;
        pgaddr += PAGE_SIZE;
    }

    pr_info("%s, supports %u recording buffers\n", __FUNCTION__, MSRCFGMDMgr->nr_ent_total);
    return 0;
}

void vmcscfg_destroy_manager(void)
{
    if (MSRCFGMDMgr)
    {
        free_pages((ulong)MSRCFGMDMgr, MSRCFGMDMgr->pg_order);
        MSRCFGMDMgr = NULL;
    }
}

static struct MSRCFGMD_ModuVer *vmcscfg_entry_lookup(struct MSRCFGMD_KvmVer *kvmcfi_cfg)
{
    struct MSRCFGMD_ModuVer **MDPtr = MSRCFGMDMgr->MDArr;

    for (int i = 0; i < MSRCFGMDMgr->nr_ent_total; i++, MDPtr++)
    {
        struct MSRCFGMD_ModuVer *MD = *MDPtr;
        if (MD->MDinuse && MD->kernver == kvmcfi_cfg)
            return MD;
    }
    return NULL;
}

/**------------------------------------------------------------------
 * @brief Allocate a MSRCFGMD_ModuVer instance from buffer pool;
 *
 */
struct MSRCFGMD_ModuVer *vmcscfg__mdbuf_allocate(void)
{
    printk(KERN_INFO "%s\n", __FUNCTION__);
    // No more entries
    if (MSRCFGMDMgr->nr_ent_inuse >= MSRCFGMDMgr->nr_ent_total)
        return NULL;
    // end if()

    struct MSRCFGMD_ModuVer **MDPtr = MSRCFGMDMgr->MDArr;
    for (int i = 0; i < MSRCFGMDMgr->nr_ent_total; i++)
    {
        struct MSRCFGMD_ModuVer *MD = MDPtr[i];
        if (MD->MDinuse)
            continue;

        MD->MDinuse = true;
        printk(KERN_INFO "%p: %d\n", MD, (int)MD->mmapped);
        MSRCFGMDMgr->nr_ent_inuse++;
        return MD;
    }

    return NULL;
}

/**----------------------------------------------------------------------------
 * Release a vmxmsr_config_ent instance to recording buffer;
 */
void vmcscfg__mdbuf_release(struct MSRCFGMD_ModuVer *MD)
{
    printk(KERN_INFO "%s\n", __FUNCTION__);
    BUG_ON(MD == NULL);
    MD->kernver = NULL;
    MD->MDinuse = false;
    MD->mmapped = false;
    MSRCFGMDMgr->nr_ent_inuse--;
}

/**----------------------------------------------------------------------------
 * Configure MSR-load list at VMEntry; MSR-load and MSR-store list at VMExit.
 *---------------------------------------------------------------------------*/

// See 18.4.7 Freezing LBR and Performance Counters on PMI
void _msrcfg_entryloadmsrs_init_legacy(struct MSRCFGMD_ImageSec *SEC)
{
    struct MSRCFGMD_ImageEle *m = SEC->elems;
    int idx = 0;

    // Select ROB_MISC_EVENTS.LBR_INSERTS
    m->index = MSR_IA32_PERFEVTSEL0; // (0x186)
    m->value = PMUEVTSELMSR_ROB_MISC_EVENTS_LBR_INSERTS;
    m++, idx++;

    // Branch filtering.
    WARN_ON(VMENTRY_LBRCTRL_LOADED == true);
    m->index = MSR_LBR_SELECT;         // (0x1C8)
    m->value = GUEST_BRANCH_FILTERING; // fix-me
    m++, idx++;

    // Legacy Freeze_Perfmon_On_PMI
    if (!VMENTRY_DEBUGCTRL_LOADED)
    {
        m->index = MSR_IA32_DEBUGCTL; // (0x1D9)
        m->value = GUEST_DEBUG_CTRL;
        m++, idx++;
    }

    // Disable all fixed-function counters
    // m->index = MSR_CORE_PERF_FIXED_CTR_CTRL; // (0x38D)
    // m->value = 0;    // disable all counters
    // m++, idx++;

    // Enable IA32_PMC0
    if (!VMENTRY_PERFGCTRL_LOADED)
    {
        m->index = MSR_IA32_PERF_GLOBAL_CTRL; // (0x38F)
        m->value = GUEST_PERF_GLOBAL_CTRL;
        m++, idx++;
    }

    // Set 1 to Clear Ovf_PMC0 bit in IA32_PERF_GLOBAL_OVF_CTRL
    m->index = MSR_IA32_PERF_GLOBAL_OVF_CTRL; // (0x390)
    m->value = PERF_OVFCTRL_RESET_ALL;
    m++, idx++;

    // Initialize to "~31UL"
    m->index = MSR_IA32_PMC0; // (0x4C1)
    m->value = PMC0MSR_INIT_VALUE;
    m++, idx++;

    SEC->nr_inuse = idx;
    // assert(SEC->nr_inuse < SEC->nr_total);
}

void _msrcfg_exitloadmsrs_init_legacy(struct MSRCFGMD_ImageSec *SEC)
{
    struct MSRCFGMD_ImageEle *m = SEC->elems;
    int idx = 0;

    if (!VMEXIT_PERFGCTRL_LOAD0)
    {
        m->index = MSR_IA32_PERF_GLOBAL_CTRL; // (0x38F)
        m->value = 0UL;
        m++, idx++;
    }

    SEC->nr_inuse = idx;
    // assert(SEC->nr_inuse < SEC->nr_total);
}

void _msrcfg_exitstoremsrs_init_legacy(struct MSRCFGMD_ImageSec *SEC)
{
    struct MSRCFGMD_ImageEle *m = SEC->elems;
    int idx = 0;

    VMEXIT_MSRSTORE_LBRTOS_INDEX = idx;
    m->index = MSR_LBR_TOS; // (0x1C9)
    m++, idx++;

    VMEXIT_MSRSTORE_PERFSTATUS_INDEX = idx;
    m->index = MSR_IA32_PERF_GLOBAL_STATUS; // (0x38E)
    m++, idx++;

    VMEXIT_MSRSTORE_PMC0_INDEX = idx;
    m->index = MSR_IA32_PMC0; // (0x4C1)
    m++, idx++;

    VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX = idx + 0;
    VMEXIT_MSRSTORE_LBRSTK_TOIP0_INDEX = idx + 1;
    VMEXIT_MSRSTORE_LBRSTK_INFO0_INDEX = idx + 2;
    for (int i = 0; i < LBRSTACK_SIZE; i++)
    {
        m->index = MSR_LBR_NHM_FROM + i; // (0x680)
        m++, idx++;
        m->index = MSR_LBR_NHM_TO + i; // (0x6C0)
        m++, idx++;
        m->index = MSR_LBR_INFO_0 + i; // (0xDC0)
        m++, idx++;
    }

    SEC->nr_inuse = idx;
    // assert(SEC->nr_inuse < SEC->nr_total);
}

void msrcfg_loadstoremsr_init_legacy(struct MSRCFGMD_ModuVer *MD)
{
    _msrcfg_entryloadmsrs_init_legacy(MD->vmentry_load);
    _msrcfg_exitloadmsrs_init_legacy(MD->vmexit_load);
    _msrcfg_exitstoremsrs_init_legacy(MD->vmexit_store);
}

void _msrcfg_entryloadmsrs_init_newgen(struct MSRCFGMD_ImageSec *SEC)
{
    struct MSRCFGMD_ImageEle *m = SEC->elems;
    int idx = 0;

    // Select ROB_MISC_EVENTS.LBR_INSERTS
    m->index = MSR_IA32_PERFEVTSEL0; // (0x186)
    m->value = PMUEVTSELMSR_ROB_MISC_EVENTS_LBR_INSERTS;
    m++, idx++;

    // Streamlined Freeze_Perfmon_On_PMI: DEBUGCTLMSR_LBR is not work, but can still be set
    if (!VMENTRY_DEBUGCTRL_LOADED)
    {
        m->index = MSR_IA32_DEBUGCTL; // (0x1D9)
        m->value = GUEST_DEBUG_CTRL;
        m++, idx++;
    }

    // Disable all fixed-function counters
    // m->index = MSR_CORE_PERF_FIXED_CTR_CTRL; // (0x38D)
    // m++, idx++;

    // Enable IA32_PMC0
    if (!VMENTRY_PERFGCTRL_LOADED)
    {
        m->index = MSR_IA32_PERF_GLOBAL_CTRL; // (0x38F)
        m->value = GUEST_PERF_GLOBAL_CTRL;
        m++, idx++;
    }

    // Handler writes mask into MSR_IA32_PERF_GLOBAL_OVF_RESET (0x390)
    m->index = MSR_IA32_PERF_GLOBAL_OVF_RESET; // (0x390)
    m->value = PERF_OVFCTRL_RESET_ALL;
    m++, idx++;

    // Initialize to "~31UL"
    m->index = MSR_IA32_PMC0; // (0x4C1)
    m->value = PMC0MSR_INIT_VALUE;
    m++, idx++;

    // Branch filtering.
    if (!VMENTRY_LBRCTRL_LOADED)
    {
        m->index = MSR_ARCH_LBR_CTL;       // (0x14CE)
        m->value = GUEST_BRANCH_FILTERING; // fix-me
        m++, idx++;
    }

    SEC->nr_inuse = idx;
    // assert(SEC->nr_inuse < SEC->nr_total);
}

void _msrcfg_exitloadmsrs_init_newgen(struct MSRCFGMD_ImageSec *SEC)
{
    struct MSRCFGMD_ImageEle *m = SEC->elems;
    int idx = 0;

    if (!VMEXIT_PERFGCTRL_LOAD0)
    {
        m->index = MSR_IA32_PERF_GLOBAL_CTRL; // (0x38F)
        m->value = 0UL;
        m++, idx++;
    }

    SEC->nr_inuse = idx;
    // assert(SEC->nr_inuse < SEC->nr_total);
}

void _msrcfg_exitstoremsrs_init_newgen(struct MSRCFGMD_ImageSec *SEC)
{
    struct MSRCFGMD_ImageEle *m = SEC->elems;
    int idx = 0;

    VMEXIT_MSRSTORE_PERFSTATUS_INDEX = idx;
    m->index = MSR_IA32_PERF_GLOBAL_STATUS; // (0x38E)
    m++, idx++;

    VMEXIT_MSRSTORE_PMC0_INDEX = idx;
    m->index = MSR_IA32_PMC0; // (0x4C1)
    m++, idx++;

    VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX = idx + 0;
    VMEXIT_MSRSTORE_LBRSTK_TOIP0_INDEX = idx + 1;
    VMEXIT_MSRSTORE_LBRSTK_INFO0_INDEX = idx + 2;
    for (int i = 0; i < LBRSTACK_SIZE; i++)
    {
        m->index = MSR_ARCH_LBR_FROM_0 + i; // (0x1500)
        m++, idx++;
        m->index = MSR_ARCH_LBR_TO_0 + i; // (0x1600)
        m++, idx++;
        m->index = MSR_ARCH_LBR_INFO_0 + i; // (0x1200)
        m++, idx++;
    }

    SEC->nr_inuse = idx;
    // assert(SEC->nr_inuse < SEC->nr_total);
}

void msrcfg_loadstoremsr_init_newgen(struct MSRCFGMD_ModuVer *MD)
{
    _msrcfg_entryloadmsrs_init_newgen(MD->vmentry_load);
    _msrcfg_exitloadmsrs_init_newgen(MD->vmexit_load);
    _msrcfg_exitstoremsrs_init_newgen(MD->vmexit_store);
}

/**----------------------------------------------------------------------------
 * @brief Setting auto-load or auto-store MSR lists.
 */
void msrcfg_loadstoremsr_setlayout(struct MSRCFGMD_ModuVer *MD)
{
    struct MSRCFGMD_ImageSec *entrysec = MD->image_secs;
    int size = 0;

    entrysec->nr_total = MSRCFG_ENTRYLOAD_MAXCAP;
    entrysec->MD = MD;
    MD->vmentry_load = entrysec;
    // msrcfg_entryloadmsrs_init(entrysec);

    size = MSRCFG_ENTRYLOAD_MAXCAP * sizeof(struct MSRCFGMD_ImageEle);
    size += sizeof(struct MSRCFGMD_ImageSec);
    size = (size + 63) & 0xFFFFC0; // align to 64-byte boundary
    entrysec = (struct MSRCFGMD_ImageSec *)((char *)MD->vmentry_load + size);
    entrysec->nr_total = MSRCFG_EXITLOAD_MAXCAP;
    entrysec->MD = MD;
    MD->vmexit_load = entrysec;
    // msrcfg_exitloadmsrs_init(entrysec);

    size = MSRCFG_EXITLOAD_MAXCAP * sizeof(struct MSRCFGMD_ImageEle);
    size += sizeof(struct MSRCFGMD_ImageSec);
    size = (size + 63) & 0xFFFFC0; // align to 64-byte boundary
    entrysec = (struct MSRCFGMD_ImageSec *)((char *)MD->vmexit_load + size);
    entrysec->nr_total = MSRCFG_EXITSTORE_MAXCAP;
    entrysec->MD = MD;
    MD->vmexit_store = entrysec;
    // msrcfg_exitstoremsrs_init(entrysec);
}

/**----------------------------------------------------------------------------
 * @brief Allocate & free memory buffers remapped to userland memory;
 ----------------------------------------------------------------------------*/
bool lbrstack_create__dumpping_buffer(struct MSRCFGMD_ModuVer *MD)
{
    // alloc_LBRRcd_mapping_buffer(ent);
    void *head = (void *)__get_free_pages(GFP_KERNEL | __GFP_ZERO, 0);
    if (!head)
        return false;
    // end if()

    struct LBRRcd_DumpBufMgr *mgr = MD->LBRRcd_DumpMgr = (struct LBRRcd_DumpBufMgr *)head;
    struct LBRRcd_DumpBuf *buffers = mgr->buffers;
    for (int i = 0; i < TOTAL_LBRBUF_NUM; i++)
    {
        // Allocate 4 pages for each buffer
        buffers[i].rcd_ptr = (struct LBRRcd_Data *)__get_free_pages(GFP_KERNEL, MAX_BUFFER_ORDER);
        buffers[i].rcd_siz = PAGE_SIZE << MAX_BUFFER_ORDER;
        if (!buffers[i].rcd_ptr)
        {
            printk(KERN_ERR "Failed to allocate buffer %d\n", i);
            // Free any previously allocated buffers if allocation fails
            while (--i >= 0)
            {
                free_pages((unsigned long)buffers[i].rcd_ptr, MAX_BUFFER_ORDER);
                // return -ENOMEM;
                return false;
            }
        }
    }
    mgr->k_header = mgr->u_header = buffers; // points to the first buffer

    // Initialize metadata of all buffers
    for (int i = 0; i < TOTAL_LBRBUF_NUM; i++)
    {
        struct LBRRcd_DumpBuf *buf = &buffers[i];
        buf->next = &buffers[i + 1];
        buf->k_filled = buf->u_consumed = 0;

        int szRcd = sizeof(struct LBRRcd_Data);
        buf->max_capacity = (PAGE_SIZE << MAX_BUFFER_ORDER) / szRcd - LBRSTACK_SIZE;
        buf->rcd_num = 0;

        buf->k_write_cursor = buf->u_read_cursor = 0;
    }
    buffers[TOTAL_LBRBUF_NUM - 1].next = &buffers[0];
    mgr->total_buflen = (1 + (1 << MAX_BUFFER_ORDER) * TOTAL_LBRBUF_NUM) * PAGE_SIZE;

    return true;
}

void lbrstack_destroy_dumpping_buffer(struct MSRCFGMD_ModuVer *MD)
{
    struct LBRRcd_DumpBufMgr *mgr = MD->LBRRcd_DumpMgr;
    if (!mgr)
        return;
    // end if()

    // free_LBRRcd_mapping_buffer(ent);
    struct LBRRcd_DumpBuf *buffers = mgr->buffers;
    for (int i = 0; i < TOTAL_LBRBUF_NUM; i++)
    {
        WARN_ON(buffers[i].rcd_ptr == 0);
        free_pages((ulong)buffers[i].rcd_ptr, MAX_BUFFER_ORDER);
    }

    // free LBRRcd_DumpBufMgr
    free_pages((ulong)MD->LBRRcd_DumpMgr, 0);
    MD->LBRRcd_DumpMgr = NULL;
}
