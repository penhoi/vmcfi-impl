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

#define MSR_IA32_RTIT_OUTPUT_BASE 0x00000560
#define MSR_IA32_RTIT_OUTPUT_MASK_PTRS 0x00000561
#define MSR_IA32_RTIT_CTL 0x00000570
#define TRACE_EN BIT_ULL(0)
#define CYC_EN BIT_ULL(1)
#define CTL_OS BIT_ULL(2)
#define CTL_USER BIT_ULL(3)
#define PT_ERROR BIT_ULL(4)
#define CR3_FILTER BIT_ULL(7)
#define PWR_EVT_EN BIT_ULL(4)
#define FUP_ON_PTW_EN BIT_ULL(5)
#define TO_PA BIT_ULL(8)
#define MTC_EN BIT_ULL(9)
#define TSC_EN BIT_ULL(10)
#define DIS_RETC BIT_ULL(11)
#define PTW_EN BIT_ULL(12)
#define BRANCH_EN BIT_ULL(13)
#define MTC_MASK (0xf << 14)
#define CYC_MASK (0xf << 19)
#define PSB_MASK (0xf << 24)
#define ADDR0_SHIFT 32
#define ADDR1_SHIFT 36
#define ADDR0_MASK (0xfULL << ADDR0_SHIFT)
#define ADDR1_MASK (0xfULL << ADDR1_SHIFT)
#define MSR_IA32_RTIT_STATUS 0x00000571
#define MSR_IA32_CR3_MATCH 0x00000572
#define TOPA_STOP BIT_ULL(4)
#define TOPA_INT BIT_ULL(2)
#define TOPA_END BIT_ULL(0)
#define TOPA_SIZE_SHIFT 6

#define MSR_IA32_ADDR0_START 0x00000580
#define MSR_IA32_ADDR0_END 0x00000581
#define MSR_IA32_ADDR1_START 0x00000582
#define MSR_IA32_ADDR1_END 0x00000583
#define MSR_IA32_VMX_EXIT_CTLS 0x00000483
#define MSR_IA32_VMX_ENTRY_CTLS 0x00000484

// LBR related MSRs
#define MSR_LBR_SELECT 0x1c8
#define MSR_LBR_TOS 0x1c9
#define MSR_IA32_DEBUGCTL 0x1d9
#define MSR_LASTBRANCH_0_FROM_IP 0x680
#define MSR_LASTBRANCH_0_TO_IP 0x6C0

/* DEBUGCTLMSR bits (others vary by model): */
#define DEBUGCTLMSR_LBR (1UL << 0) /* last branch recording */
#define DEBUGCTLMSR_BTF_SHIFT 1
#define DEBUGCTLMSR_BTF (1UL << 1) /* single-step on branches */
#define DEBUGCTLMSR_TR (1UL << 6)
#define DEBUGCTLMSR_BTS (1UL << 7)
#define DEBUGCTLMSR_BTINT (1UL << 8)
#define DEBUGCTLMSR_BTS_OFF_OS (1UL << 9)
#define DEBUGCTLMSR_BTS_OFF_USR (1UL << 10)
#define DEBUGCTLMSR_FREEZE_LBRS_ON_PMI (1UL << 11)
#define DEBUGCTLMSR_FREEZE_PERFMON_ON_PMI (1UL << 12)
#define DEBUGCTLMSR_FREEZE_IN_SMM_BIT 14
#define DEBUGCTLMSR_FREEZE_IN_SMM (1UL << DEBUGCTLMSR_FREEZE_IN_SMM_BIT)

/* The LBR_CFI_SELECT register has the following options:
#  *
#  * Bit Field     Bit Offset Access Description
#  * CPL_EQ_0      0          R/W    When set, do not capture branches occurring in ring 0
#  * CPL_NEQ_0     1          R/W    When set, do not capture branches occurring in ring >0
#  * JCC           2          R/W    When set, do not capture conditional branches
#  * NEAR_REL_CALL 3          R/W When set, do not capture near relative calls
#  * NEAR_IND_CALL 4          R/W When set, do not capture near indirect calls
#  * NEAR_RET      5          R/W When set, do not capture near returns
#  * NEAR_IND_JMP  6          R/W    When set, do not capture near indirect jumps
#  * NEAR_REL_JMP  7          R/W    When set, do not capture near relative jumps
#  * FAR_BRANCH    8          R/W When set, do not capture far branches
#  * EN_CALLSTACK  9          Enable LBR stack to use LIFO filtering to capture call stack profile
#  * Reserved      63:10      Must be zero
#  *
#  * This is currently set to:
#  * 0x185 = 0110000101   -->
#  * capture branches occuring in ring >0;
#  * capture near relative calls
#  * capture near indirect calls
#  * capture near returns
#  * capture near indirect jumps
#
*/
// LBR_CFI_SELECT = 0001 1010 1110b
// #define LBR_CFI_SELECT 0x1ae
#define LBR_CFI_SELECT 0x18e
// #define LBRSTACK_SIZE 16
// #define PMC_INIT_VALUE 0xfffffffffff0UL
#define LBRSTACK_SIZE 32
#define PMC_INIT_VALUE 0xffffffffffe0UL

#define MSR_IA32_PERFEVTSEL0 0x186
#define MSR_IA32_PERF_GLOBAL_STATUS 0x38e
#define MSR_IA32_PERF_GLOBAL_OVF_CTRL 0x390
#define MSR_IA32_PERF_GLOBAL_CTRL 0x38f
#define MSR_IA32_PMC0 0x4c1

/**
# 38eH IA32_PERF_GLOBAL_STATUS:
# Global Performance Counter Status (RO)
# 0-3     Ovf_PMC0: Overflow status of IA32_PMC0...IA32_PMC3
# 58      BR_Frz: LBRs are frozen due to: 1) IA32_DEBUGCTL.FREEZE_LBR_ON_PMI=1;
2)The LBR stack overflowed

# 390H IA32_PERF_GLOBAL_OVF_CTRL:
# Global Performance Counter Overflow Control (R/W)
# 0-3     Clear_Ovf_PMC0: Set 1 to Clear Ovf_PMC0...Ovf_PMC3 bit.
# 55      Set 1 to Clear Trace_ToPA_PMI bit.

# 390H IA32_PERF_GLOBAL_STATUS_RESET ? Enhancement version of
IA32_PERF_GLOBAL_OVF_CTRL?: # Global Performance Counter Overflow Control (R/W)
# 0-3     Clear_Ovf_PMC0: Set 1 to Clear Ovf_PMC0...Ovf_PMC3 bit.
# 55      Set 1 to Clear Trace_ToPA_PMI bit.
# 58      Set 1 to Clear LBR_Frz bit. **/

/*************************************************************************************/
#define GUEST_IA32_DEBUGCTL 0x00002802
#define GUEST_IA32_DEBUGCTL_HIGH 0x00002803

#define VM_EXIT_MSR_STORE_ADDR 0x00002006
#define VM_EXIT_MSR_STORE_ADDR_HIGH 0x00002007
#define VM_EXIT_MSR_LOAD_ADDR 0x00002008
#define VM_EXIT_MSR_LOAD_ADDR_HIGH 0x00002009
#define VM_ENTRY_MSR_LOAD_ADDR 0x0000200a
#define VM_ENTRY_MSR_LOAD_ADDR_HIGH 0x0000200b
#define VM_EXIT_MSR_STORE_COUNT 0x0000400e
#define VM_EXIT_MSR_LOAD_COUNT 0x00004010
#define VM_ENTRY_MSR_LOAD_COUNT 0x00004014
#define VM_ENTRY_INTR_INFO_FIELD 0x00004016
#define VM_ENTRY_EXCEPTION_ERROR_CODE 0x00004018

#define VM_EXIT_REASON 0x00004402
#define VM_EXIT_INTR_INFO 0x00004404
#define EXIT_QUALIFICATION 0x00006400
#define GUEST_LINEAR_ADDRESS 0x0000640a

#include "xringdef.h"

register unsigned long current_stack_pointer asm(_ASM_SP);
#define ASM_CALL_CONSTRAINT "+r"(current_stack_pointer)

#define vmx_asm1(insn, op1, error_args...)            \
    do                                                \
    {                                                 \
        asm volatile("\t" __stringify(insn) " %0\n\t" \
                     :                                \
                     : op1);                          \
        return;                                       \
    } while (0)

static inline void vmcs_clear(void *vmcs)
{
    u64 phys_addr = __pa(vmcs);

    vmx_asm1(vmclear, "m"(phys_addr), vmcs, phys_addr);
}

static inline void vmcs_load(void *vmcs)
{
    u64 phys_addr = __pa(vmcs);

    vmx_asm1(vmptrld, "m"(phys_addr), vmcs, phys_addr);
}

static __always_inline unsigned long __vmcs_readl(unsigned long field)
{
    unsigned long value;

    asm volatile("\tvmread %2, %1\n\t"
                 : ASM_CALL_CONSTRAINT, "=r"(value)
                 : "r"(field));
    return value;
}

static __always_inline u64 vmcs_read64(unsigned long field) { return __vmcs_readl(field); }

static __always_inline u32 vmcs_read32(unsigned long field) { return __vmcs_readl(field); }

#define vmx_asm2(insn, op1, op2, error_args...) \
    do                                          \
    {                                           \
        asm volatile("\tvmwrite %1, %0\n\t"     \
                     :                          \
                     : op1, op2);               \
        return;                                 \
    } while (0)

static __always_inline void __vmcs_writel(unsigned long field, unsigned long value)
{
    vmx_asm2(vmwrite, "r"(field), "rm"(value), field, value);
}

static __always_inline void vmcs_write64(unsigned long field, u64 value)
{
    __vmcs_writel(field, value);
}

static __always_inline void vmcs_write32(unsigned long field, u32 value)
{
    __vmcs_writel(field, value);
}

// The sub-structure embeded into vcpu_vmx
struct vmx_lbrpmu
{
    bool status;      // true~on; false~off
    void *pool_entry; // Entry for managing recording buffer;
    uint entry_msrload_cnt;
    uint exit_msrstore_cnt;
    u64 entry_msrload_pa;
    u64 exit_msrstore_pa;
};

// MSR entries loaded/strored at VMEnter/VMExit
struct vmx_msr_entry
{
    u32 index;
    u32 reserved;
    u64 value;
} __aligned(16);

struct vmxmsr_config_ent;
struct vmx_msrs
{
    struct vmxmsr_config_ent *ent;
    uint nr_total, nr_used;
    struct vmx_msr_entry val[];
};

#include "lbrpmu_cfi.h"

typedef void (*fty_vv)(void);
typedef void (*fty_vt)(struct vmx_lbrpmu *);
typedef int (*fty_it)(struct vmx_lbrpmu *);

struct vmxmsr_config_all *vmxmsr_cfgs = NULL;

/************************************************vmxmsr_config_buffer*****************************/
// Current vmxmsr_config_ent instance is also used for MSR_ENTER_LOAD & MSR_EXIT_STORE.
static void _vmxmsr_config_buffer__init(void)
{
    struct vmxmsr_config_ent *ent;
    uint i, size;

    size = sizeof(struct vmx_msrs) + sizeof(struct vmx_msr_entry) * LBRSTACK_SIZE;
    for (ent = vmxmsr_cfgs->ents, i = 0; i < vmxmsr_cfgs->nr_ent_total; i++, ent++)
    {
        ent->this_entry_load_guest = (struct vmx_msrs *)ent->start_va;
        ent->this_exit_store_guest = (struct vmx_msrs *)((char *)ent->start_va + size);
        ent->this_entry_load_guest->ent = ent;
        ent->this_entry_load_guest->nr_total = LBRSTACK_SIZE;
        ent->this_exit_store_guest->ent = ent;
        ent->this_exit_store_guest->nr_total = LBRSTACK_SIZE * 2;
    }
}

// Define the number of recording buffers in the pool;
// For each buffer, uses one memory page to manage it!
static int vmxmsr_config_buffer__create(unsigned int page_order)
{
    void *buf = (void *)__get_free_pages(GFP_KERNEL, page_order);
    if (!buf)
        return -ENOMEM;

    memset(buf, 0, PAGE_SIZE << page_order);
    vmxmsr_cfgs = (struct vmxmsr_config_all *)buf;
    vmxmsr_cfgs->start_va = buf;
    vmxmsr_cfgs->start_pa = __pa(buf);
    vmxmsr_cfgs->buf_size = PAGE_SIZE << page_order;
    vmxmsr_cfgs->pg_order = page_order;
    vmxmsr_cfgs->nr_ent_total = (1 << page_order) - 1;

    struct vmxmsr_config_ent *ents = vmxmsr_cfgs->ents;
    char *addr = (char *)buf;
    unsigned int i;
    for (i = 0; i < vmxmsr_cfgs->nr_ent_total; i++)
    {
        addr += PAGE_SIZE;
        ents[i].start_va = addr;
    }
    _vmxmsr_config_buffer__init();
    atomic_set(&vmxmsr_cfgs->nr_ent_used, 0);

    pr_info("%s, supports %u recording buffers\n", __FUNCTION__, vmxmsr_cfgs->nr_ent_total);
    return 0;
}

// Free the memory pages for managing recording buffer, not recording buffes
static void vmxmsr_config_buffer__destroy(void)
{
    if (vmxmsr_cfgs)
    {
        free_pages((ulong)vmxmsr_cfgs, vmxmsr_cfgs->pg_order);
        vmxmsr_cfgs = NULL;
    }
}

/************************************************vmxmsr_config_ent********************************/
bool _vmxmsr_config_ent__setup(struct vmxmsr_config_ent *ent);
void _vmxmsr_config_ent__teardown(struct vmxmsr_config_ent *ent);
static void _config_entryloadmsrs_guest(struct vmxmsr_config_ent *ent);
static void _config_exitstoremsrs_guest(struct vmxmsr_config_ent *ent);

static struct vmxmsr_config_ent *__vmxmsr_config_ent__findused(void *key)
{
    struct vmxmsr_config_ent *ents = vmxmsr_cfgs->ents;
    unsigned int i;

    for (i = 0; i < vmxmsr_cfgs->nr_ent_total; i++)
    {
        if (ents[i].occupied && ents[i].vmx_cfi == key)
            return &ents[i];
    }
    return NULL;
}

spinlock_t lock1;
// Accquire a vmxmsr_config_ent instance from recording buffer;
static struct vmxmsr_config_ent *vmxmsr_config_ent__acquire(void *key)
{
    struct vmxmsr_config_ent *ents, *ent, *res;
    unsigned int i;

    res = __vmxmsr_config_ent__findused(key);
    if (res != NULL) // An entry already bound to the **key**;
    {
        pr_info("%s: 0x%016llx\n", __FUNCTION__, res);
        return res;
    }

    res = NULL;
    spin_lock(&lock1);
    ents = vmxmsr_cfgs->ents;
    for (i = 0; i < vmxmsr_cfgs->nr_ent_total; i++)
    {
        if (ents[i].occupied)
            continue;

        ent = &ents[i];
        // Dynamically allocate memory pages for current recording buffer;
        if (!_vmxmsr_config_ent__setup(ent)) // failed because of no more memory pages
            break;

        ent->occupied = true;
        ent->vmx_cfi = key;
        ((struct vmx_lbrpmu *)key)->pool_entry = ent;
        atomic_inc(&vmxmsr_cfgs->nr_ent_used);
        res = ent;
        break;
    }
    spin_unlock(&lock1);

exit_me:
    if (res != NULL)
        pr_info("%s: allocate entry @0x%016llx for vmx_lbrpmu 0x%016llx\n", __FUNCTION__,
                (u64)res, (u64)key);
    else
        pr_info("%s: No more entries in the pool", __FUNCTION__);
    return NULL;
}

// Release a vmxmsr_config_ent instance to recording buffer;
void vmxmsr_config_ent__release(void *key)
{
    struct vmx_lbrpmu *stx = (struct vmx_lbrpmu *)key;
    struct vmxmsr_config_ent *ent = (struct vmxmsr_config_ent *)stx->pool_entry;
    pr_info("%s: free entry @0x%016llx\n", __FUNCTION__, (u64)ent);
    ent->occupied = false;
    atomic_dec(&vmxmsr_cfgs->nr_ent_used);
    // Fee memory pages for current recording buffer;
    _vmxmsr_config_ent__teardown(ent);
    stx->pool_entry = NULL;
}

// Allocate memory pages for current buffer;
bool _vmxmsr_config_ent__setup(struct vmxmsr_config_ent *ent)
{
    _config_entryloadmsrs_guest(ent);
    _config_exitstoremsrs_guest(ent);

    // alloc_LBRRcd_mapping_buffer(ent);
    void *buf = (void *)__get_free_pages(GFP_KERNEL, LBR_BUFFER_ORDER);
    if (!buf)
        return false;

    ent->LBRRcd_mmapping_buffer = buf;
    ent->LBRRcd_mmapping_order = LBR_BUFFER_ORDER;

    struct LBRBufHdr *hdr = (struct LBRBufHdr *)buf;
    memset(hdr, 0, sizeof(struct LBRBufHdr));

    uint szHdr = sizeof(struct LBRBufHdr);
    uint szRcd = sizeof(struct LBRRecord);
    hdr->minCurVal = szHdr / szRcd + 1;
    hdr->maxCurVal = (PAGE_SIZE << LBR_BUFFER_ORDER) / szRcd;
    hdr->csCurTip = hdr->prCurTip = hdr->minCurVal;

    return true;
}

// Free memory pages for current buffer;
void _vmxmsr_config_ent__teardown(struct vmxmsr_config_ent *ent)
{
    // free_LBRRcd_mapping_buffer(ent);
    if (ent->LBRRcd_mmapping_buffer)
    {
        free_pages((ulong)ent->LBRRcd_mmapping_buffer, LBR_BUFFER_ORDER);
        ent->LBRRcd_mmapping_buffer = NULL;
    }
}

static void _config_entryloadmsrs_guest(struct vmxmsr_config_ent *ent)
{
    struct vmx_msrs *msrs = ent->this_entry_load_guest;
    unsigned int idx = 0;

    struct vmx_msr_entry *m = msrs->val;
    m->index = MSR_LBR_SELECT;
    m->value = LBR_CFI_SELECT;
    m++, idx++;

    m->index = MSR_IA32_DEBUGCTL;
    m->value = DEBUGCTLMSR_LBR | DEBUGCTLMSR_FREEZE_LBRS_ON_PMI;
    m++, idx++;

    // #select ROB_MISC_EVENTS.LBR_INSERTS
    m->index = MSR_IA32_PERFEVTSEL0;
    m->value = 0x5320CC;
    m++, idx++;

    // #Clear overflow status
    m->index = MSR_IA32_PERF_GLOBAL_OVF_CTRL;
    m->value = 0x0;
    m++, idx++;

    // #enable IA32_PMC0 : fire !
    m->index = MSR_IA32_PERF_GLOBAL_CTRL;
    m->value = 0x1;
    m++, idx++;

    // #Initialize to "~31UL"
    m->index = MSR_IA32_PMC0;
    m->value = PMC_INIT_VALUE;
    m++, idx++;

    msrs->nr_used = idx;
}

static void _config_exitstoremsrs_guest(struct vmxmsr_config_ent *ent)
{
    struct vmx_msrs *msrs = ent->this_exit_store_guest;
    unsigned int i;

    struct vmx_msr_entry *m = msrs->val;
    for (i = 0; i < LBRSTACK_SIZE; i++, m++)
    {
        m->index = MSR_LASTBRANCH_0_FROM_IP + i;
    }
    for (i = 0; i < LBRSTACK_SIZE; i++, m++)
    {
        m->index = MSR_LASTBRANCH_0_TO_IP + i;
    }
    msrs->nr_used = LBRSTACK_SIZE * 2;
}

/************************************************dump & output************************************/
static void dump_MSRStack_log(struct vmxmsr_config_ent *ent, struct vmx_msr_entry *ents)
{
    struct vmx_msr_entry *mfm, *mto;
    u64 status, pmc, tos, fm, to, nRcd;
    unsigned int idx, cpuid, i;

    pr_info("%s store entries @ = 0x%016llx\n", __FUNCTION__, (u64)ents);

    cpuid = get_cpu();
    rdmsrl(MSR_LBR_TOS, tos);
    rdmsrl(MSR_IA32_PMC0, pmc);
    rdmsrl(MSR_IA32_PERF_GLOBAL_STATUS, status);
    pr_info("cpu@%d: LBR_TOS = %llx, PMC0 = %llx, STATUS = 0x%016llx\n", cpuid, tos, pmc, status);

    // Respect MSR_IA32_PMC0 rather than MSR_IA32_PERF_GLOBAL_STATUS;
    if (pmc >= PMC_INIT_VALUE)
        nRcd = (pmc - PMC_INIT_VALUE) % LBRSTACK_SIZE;
    else
        nRcd = LBRSTACK_SIZE;

    tos = (tos & 0xff) - (nRcd - 1); // bottom?
    mfm = &ents[0], mto = &ents[LBRSTACK_SIZE];
    for (i = 0; i < nRcd; i++)
    {
        idx = (tos + i) % LBRSTACK_SIZE;
        fm = mfm[idx].value;
        to = mto[idx].value;
        pr_info("%2d: %llx -> %llx\n", idx, fm, to);
    }
}

static void dump_MSRStack_buf(struct vmxmsr_config_ent *ent, struct vmx_msr_entry *ents)
{
    unsigned int idx, i, nRcd, nCap, nL1, nL2, cursor;
    struct vmx_msr_entry *mfm, *mto;
    u64 status, pmc, tos, fm, to;
    struct LBRRecord *pLBRRcds;
    struct LBRBufHdr *hdr;

    // pr_info("%s store entries @ = 0x%016llx\n", __FUNCTION__, (u64)ents);

    rdmsrl(MSR_LBR_TOS, tos);
    rdmsrl(MSR_IA32_PMC0, pmc);

    if (pmc >= PMC_INIT_VALUE)
        nRcd = (pmc - PMC_INIT_VALUE) % LBRSTACK_SIZE;
    else
        nRcd = LBRSTACK_SIZE;

    tos = (tos & 0xff) - (nRcd - 1); // bottom?
    mfm = &ents[0], mto = &ents[LBRSTACK_SIZE];
    hdr = (struct LBRBufHdr *)ent->LBRRcd_mmapping_buffer;
    nCap = hdr->maxCurVal - hdr->prCurTip; // capacity for new records
    if (nCap >= nRcd)
    {
        nL1 = nRcd;
        nL2 = 0;
    }
    else
    {
        nL1 = nCap;
        nL2 = nRcd - nCap;
        hdr->prCycles++;
    }

    hdr->rwlock = 1;
    cursor = hdr->prCurTip;
    pLBRRcds = &((struct LBRRecord *)ent->LBRRcd_mmapping_buffer)[cursor];
    for (i = 0; i < nL1; i++, pLBRRcds++)
    {
        idx = (tos + i) % LBRSTACK_SIZE;
        fm = mfm[idx].value;
        to = mto[idx].value;
        pLBRRcds->fm = fm;
        pLBRRcds->to = to;
    }
    hdr->prCurTip += nL1;

    if (nL2 > 0)
    {
        cursor = hdr->prCurTip = hdr->minCurVal;
        pLBRRcds = &((struct LBRRecord *)ent->LBRRcd_mmapping_buffer)[cursor];
        for (i = nL1; i < nRcd; i++, pLBRRcds++)
        {
            idx = (tos + i) % LBRSTACK_SIZE;
            fm = mfm[idx].value;
            to = mto[idx].value;
            pLBRRcds->fm = fm;
            pLBRRcds->to = to;
        }
        hdr->prCurTip += nL2;
    }
    hdr->rwlock = 0;
}

static void dump_PMUStatus(void)
{
    u64 evsel, status, pfctl, pmc, dbgctrl, tos;
    // uint cpuid = get_cpu();

    rdmsrl(MSR_IA32_DEBUGCTL, dbgctrl);
    rdmsrl(MSR_LBR_TOS, tos);
    pr_info("MSR_IA32_DEBUGCTL = 0x%016llx; MSR_LBR_TOS = 0x%016llx\n", dbgctrl, tos);

    rdmsrl(MSR_IA32_PERFEVTSEL0, evsel);
    rdmsrl(MSR_IA32_PERF_GLOBAL_CTRL, pfctl);
    pr_info("ERFEVTSEL0 = 0x%016llx, PERF_CTRL = 0x%016llx\n", evsel, pfctl);

    rdmsrl(MSR_IA32_PERF_GLOBAL_STATUS, status);
    rdmsrl(MSR_IA32_PMC0, pmc);
    pr_info("PERF_STATUS = 0x%016llx, PMC=0x%016llx\n", status, pmc);

    u32 exit_reason, exit_intr_info;
    exit_reason = vmcs_read32(VM_EXIT_REASON);
    exit_intr_info = vmcs_read32(VM_EXIT_INTR_INFO);
    if (exit_reason == 0 && exit_intr_info == 0x80000202 && status != 0)
    {
        pr_err("YES: VMExit reason=%08x exit_intr_info=%08x, PERF_STATUS = 0x%016llx\n", exit_reason,
               exit_intr_info, status);
    }
    else
    {
        pr_err("NO: VMExit reason=%08x exit_intr_info=%08x, PERF_STATUS = 0x%016llx\n", exit_reason,
               exit_intr_info, status);
    }
}

/**********************************************kernel hooks **************************************/
bool expected_kernel = true;
bool start_lbrpmucfi = false;

// Invoked once by KVM if current vCPU is not monitored.
void lbrpmu_hook__setter(struct vmx_lbrpmu *vmx_cfi)
{
    struct vmxmsr_config_ent *ent;
    struct vmx_msrs *msrs;

    // unlikely to happen
    if (!start_lbrpmucfi || !vmx_cfi)
        goto unexpected;

    ent = vmxmsr_config_ent__acquire(vmx_cfi);
    if (ent == NULL)
        goto unexpected;

    pr_info("%s: ent-addr = 0x%016lx", __FUNCTION__, (ulong)ent);

    msrs = ent->this_entry_load_guest;
    vmx_cfi->entry_msrload_cnt = msrs->nr_used;
    vmx_cfi->entry_msrload_pa = __pa(msrs->val);

    msrs = ent->this_exit_store_guest;
    vmx_cfi->exit_msrstore_cnt = msrs->nr_used;
    vmx_cfi->exit_msrstore_pa = __pa(msrs->val);

    vmx_cfi->status = true; // True indicates that current vCPU is under monitoring now.
    return;

unexpected:
    return;
}

#ifdef DEBUG_ME
static ulong heartbeat = 0;
// Invoked freqently by KVM if current vCPU is monitored.
// This function dumps LBR record to recording buffer;
int lbrpmu_hook__dumper(struct vmx_lbrpmu *vmx_cfi)
{
    struct vmxmsr_config_ent *ent;
    struct vmx_msr_entry *storex;
    int res = 0;

    // unlikely to happen
    if (!start_lbrpmucfi || !vmx_cfi || !vmx_cfi->pool_entry)
        return 0;

    if (heartbeat > 800 && heartbeat < 880)
    // if (heartbeat % 1000 == 0)
    {
        ent = vmx_cfi->pool_entry;
        storex = ent->this_exit_store_guest->val;
        if (ent->mapped)
            dump_MSRStack_buf(ent, storex);
        // else
        dump_MSRStack_log(ent, storex);
    }
    heartbeat++;
    return res;
}
#else
// Invoked freqently by KVM if current vCPU is monitored.
// This function dumps LBR record to recording buffer;
int lbrpmu_hook__dumper(struct vmx_lbrpmu *vmx_cfi)
{
    struct vmxmsr_config_ent *ent;
    struct vmx_msr_entry *storex;

    // unlikely to happen
    if (!start_lbrpmucfi || !vmx_cfi || !vmx_cfi->pool_entry)
        return 0;

    ent = vmx_cfi->pool_entry;
    storex = ent->this_exit_store_guest->val;
    if (ent->mapped)
    {
        dump_MSRStack_buf(ent, storex);
    }
    return 0;
}
#endif // DEBUG_ME

struct task_struct *SS = NULL;
void lbrpmu_hook__unsetr(struct vmx_lbrpmu *vmx_cfi)
{
    // unlikely to happen
    if (start_lbrpmucfi || !vmx_cfi)
        return;

    vmx_cfi->status = false; // Don't monitor current vCPU any more;
    if (!vmx_cfi->pool_entry)
    {
        pr_info("%s: System has a bug!\n", __FUNCTION__);
        goto exit_me;
    }

    vmcs_write32(VM_ENTRY_MSR_LOAD_COUNT, 0);
    vmcs_write32(VM_EXIT_MSR_STORE_COUNT, 0);
    pr_info("%s: ent-addr = 0x%016llx\n", __FUNCTION__, (u64)vmx_cfi->pool_entry);

    vmxmsr_config_ent__release(vmx_cfi);

exit_me:
    // Wake up module exiting process
    if (SS != NULL)
    {
        wake_up_process(SS);
        SS = NULL;
    }
}

/*******************************************Module init & fini************************************/
int *lbrpmu_on_ptr = NULL;
int *lbrpmu_dumplock_ptr = NULL;
fty_vt *lbrpmu_setter_ptr = NULL;
fty_vt *lbrpmu_unsetr_ptr = NULL;
fty_it *lbrpmu_dumper_ptr = NULL;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 7, 0)
#define KPROBE_LOOKUP 1
#include <linux/kprobes.h>
static struct kprobe kp = {.symbol_name = "kallsyms_lookup_name"};
#endif

static int lbrpmu_cfi__init(void)
{
    unsigned long symaddr;
    char *pstrSym = NULL;

    pr_info("%s loaded\n", __FUNCTION__);
#ifdef KPROBE_LOOKUP
    typedef unsigned long (*kallsyms_lookup_name_t)(const char *name);
    kallsyms_lookup_name_t kallsyms_lookup_name;
    if (register_kprobe(&kp) != 0)
    {
        pstrSym = "kallsyms_lookup_name";
        goto unexpected_kernel;
    }

    kallsyms_lookup_name = (kallsyms_lookup_name_t)kp.addr;
    unregister_kprobe(&kp);
    // pr_info("kallsyms_lookup_name: @0x%016llx\n", (u64)kallsyms_lookup_name);
#endif

    // return -ENOMEM if failed, otherwise 0 if success
    if (vmxmsr_config_buffer__create(VMXMSR_CFGBUF_ORDER))
    {
        pstrSym = "vmxmsr_config_buffer__create";
        goto unexpected_kernel;
    }

    symaddr = kallsyms_lookup_name("kvm_lbrpmu_on");
    if (symaddr == 0UL)
    {
        pstrSym = "kvm_lbrpmu_on";
        goto unexpected_kernel;
    }
    lbrpmu_on_ptr = (int *)symaddr;

    symaddr = kallsyms_lookup_name("kvm_lbrpmu_setter");
    if (symaddr == 0UL)
    {
        pstrSym = "kvm_lbrpmu_setter";
        goto unexpected_kernel;
    }
    lbrpmu_setter_ptr = (fty_vt *)symaddr;

    // set kvm_intel.dump_invalid_vmcs=1 to dump internal KVM state
    symaddr = kallsyms_lookup_name("kvm_lbrpmu_unsetr");
    if (symaddr == 0UL)
    {
        pstrSym = "kvm_lbrpmu_unsetr";
        goto unexpected_kernel;
    }
    lbrpmu_unsetr_ptr = (fty_vt *)symaddr;

    symaddr = kallsyms_lookup_name("kvm_lbrpmu_dumper");
    if (symaddr == 0UL)
    {
        pstrSym = "kvm_lbrpmu_dumper";
        goto unexpected_kernel;
    }
    lbrpmu_dumper_ptr = (fty_it *)symaddr;

    symaddr = kallsyms_lookup_name("kvm_lbrpmu_dumplock");
    if (symaddr == 0UL)
    {
        pstrSym = "kvm_lbrpmu_dumplock";
        goto unexpected_kernel;
    }
    lbrpmu_dumplock_ptr = (int *)symaddr;

    if (extra_misc_init())
    {
        // pr_info("flag_on ptr: @0x%016llx, #0x%d\n", (u64)symaddr, (int)*lbrpmu_on_ptr);
        *lbrpmu_on_ptr = 1; // Notify KVM to turn on monitoring
        // pr_info("setter ptr: @0x%016llx, #0x%016llx\n", (u64)symaddr, (u64)*lbrpmu_setter_ptr);
        *lbrpmu_setter_ptr = lbrpmu_hook__setter;
        // pr_info("enable ptr: @0x%016llx, #0x%016llx\n", (u64)symaddr, (u64)*lbrpmu_dumper_ptr);
        *lbrpmu_dumper_ptr = lbrpmu_hook__dumper;
        // pr_info("unsetr ptr: @0x%016llx, #0x%016llx\n", (u64)symaddr, (u64)*lbrpmu_unsetr_ptr);
        *lbrpmu_unsetr_ptr = NULL;

        expected_kernel = true;
        start_lbrpmucfi = true;
    }
    else
    {
        expected_kernel = false;
        start_lbrpmucfi = false;
    }
    return 0;

unexpected_kernel:
    pr_info("Failed to find %s\n", pstrSym);
    return -1;
}

static void lbrpmu_cfi__exit(void)
{
    if (expected_kernel)
    {
        // don't change its NULLing-order with other ptrs like lbrpmu_unsetr_ptr
        uint tick;

        start_lbrpmucfi = false;
        while (*lbrpmu_dumplock_ptr != 0)
            schedule();

        *lbrpmu_setter_ptr = NULL;
        *lbrpmu_dumper_ptr = NULL;
        *lbrpmu_unsetr_ptr = lbrpmu_hook__unsetr;

        pr_info("waiting all vCPUs out of monitoring\n");
        for (tick = 0; atomic_read(&vmxmsr_cfgs->nr_ent_used) > 0 && tick < 10; tick++)
        {
            // msleep(100);
            set_current_state(TASK_INTERRUPTIBLE);
            SS = current;
            schedule();
        }

        // Notify KVM to turn off monitoring
        lbrpmu_on_ptr = 0;
        extra_misc_fini();
    }

    vmxmsr_config_buffer__destroy();
    pr_info("%s exited\n", __FUNCTION__);
}

module_init(lbrpmu_cfi__init);
module_exit(lbrpmu_cfi__exit);
MODULE_LICENSE("Dual BSD/GPL");
