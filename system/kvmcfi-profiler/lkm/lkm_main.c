#include "apicdef.h"
#include "exit-reason.h"
#include "vmcs.h"
#include "vmcs_msrconfig.h"
#include <asm/msr.h>
#include <asm/processor-flags.h>
#include <asm/processor.h>
#include <asm/processor.h> // For the __cpuid macro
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

typedef void (*fty_vv)(void);
typedef void (*fty_vp)(void *);
typedef void (*fty_vt)(struct MSRCFGMD_KvmVer *);
typedef int (*fty_ip)(void *);
typedef int (*fty_it)(struct MSRCFGMD_KvmVer *);
typedef bool (*fty_bp)(void *);
typedef bool (*fty_bt)(struct MSRCFGMD_KvmVer *);

struct KVMCFI_Ctrl // Don't change the member layout
{
    spinlock_t lock;
    bool enable, disable;
    int ref_cnt;
    void (*init)(void *);          // Initialize configuration
    void (*fini)(void *);          // Resource reclaim operations
    bool (*pree_vcpu_run)(void *); // Before __vmx_vcpu_run() execution
    bool (*post_vcpu_run)(void *); // After __vmx_vcpu_run() execution
    void (*dump_vmcs)(void *);     // dump_vmcs() within main kernel.
};
struct KVMCFI_Ctrl *kvmcfi_ptr = NULL;

/**----------------------------------------------------------------------------
 * Support different CPU micro-architectures
 */
enum LBRMSR_GENERATION
{
    LBRMSR_LEGACY = 0,
    LBRMSR_NEWGEN = 1,
    CPU_ARCH_OTHER,
};
extern int CPU_VMX_VERSION; // LBRMSR_GENERATION

struct TransferRecord
{
    struct MSRCFGMD_ImageEle fm, to, nf;
};

/**----------------------------------------------------------------------------
 * @brief Print the first element in LBR stack
 */
static void _auxi_print_MSRStackTop_legacy(struct MSRCFGMD_ImageEle *elems)
{
    struct TransferRecord *trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
    unsigned int idx;
    u64 fm, to, nf;

    idx = elems[VMEXIT_MSRSTORE_LBRTOS_INDEX].value & 0xff;
    fm = trans[idx].fm.value;
    to = trans[idx].to.value;
    nf = trans[idx].nf.value;
    pr_info("LBRSTACK TOP: 0x%llx -> 0x%llx; 0x%llx\n", fm, to, nf);
}

static void _auxi_print_MSRStackTop_newarch(struct MSRCFGMD_ImageEle *elems)
{
    struct TransferRecord *trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
    u64 fm, to, nf;

    // Respect MSR_IA32_PMC0 rather than MSR_IA32_PERF_GLOBAL_STATUS;
    fm = trans->fm.value;
    to = trans->to.value;
    nf = trans->nf.value;
    pr_info("0x%llx -> 0x%llx; 0x%llx\n", fm, to, nf);
}

static void auxi_print_MSRStackTop(struct MSRCFGMD_ModuVer *MD)
{
    struct MSRCFGMD_ImageEle *elems = MD->vmexit_store->elems;
    u64 status = elems[VMEXIT_MSRSTORE_PERFSTATUS_INDEX].value;
    u64 pmc = elems[VMEXIT_MSRSTORE_PMC0_INDEX].value;
    u64 tos = elems[VMEXIT_MSRSTORE_LBRTOS_INDEX].value;
    pr_info("PERF_STATUS = 0x%016llx, PMC=0x%016llx, TOS=0x%016llx\n", status, pmc, tos);

    switch (CPU_VMX_VERSION)
    {
    case LBRMSR_LEGACY:
        _auxi_print_MSRStackTop_legacy(elems);
        break;

    case LBRMSR_NEWGEN:
        _auxi_print_MSRStackTop_newarch(elems);
        break;

    default:
        break;
    }
}

/**----------------------------------------------------------------------------
 * @brief Dump LBR records into buffer
 */
static void _auxi_print_LBRStack_legacy(struct MSRCFGMD_ModuVer *MD)
{
    struct MSRCFGMD_ImageEle *elems = MD->vmexit_store->elems;
    u64 pmc = elems[VMEXIT_MSRSTORE_PMC0_INDEX].value;
    int rcd_num;

    if (pmc > PMC0MSR_INIT_VALUE)
        rcd_num = pmc - PMC0MSR_INIT_VALUE;
    else
        rcd_num = LBRSTACK_SIZE;

    int tos = elems[VMEXIT_MSRSTORE_LBRTOS_INDEX].value & 0xff;
    u64 fm, to, nf;
    if (rcd_num > tos)
    {
        // [LBRSTACK_SIZE-tos-rcd_num+1, LBRSTACK_SIZE], [0,tos]
        struct TransferRecord *trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
        trans += (LBRSTACK_SIZE - (rcd_num - tos)) + 1;
        for (int m = LBRSTACK_SIZE - (rcd_num - tos) + 1; m < LBRSTACK_SIZE; m++, trans++)
        {
            fm = trans->fm.value;
            to = trans->to.value;
            nf = trans->nf.value;
            pr_info("LBRSTACK11 [%02x]: 0x%llx -> 0x%llx; 0x%llx\n", m, fm, to, nf);
        }

        // [0,tos]
        trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
        for (int n = 0; n <= tos; n++, trans++)
        {
            fm = trans->fm.value;
            to = trans->to.value;
            nf = trans->nf.value;
            pr_info("LBRSTACK12 [%02x]: 0x%llx -> 0x%llx; 0x%llx\n", n, fm, to, nf);
        }
    }
    else
    {
        // [tos-rcd_num+1, tos]
        struct TransferRecord *trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
        trans += (tos - rcd_num) + 1;
        for (int k = (tos - rcd_num) + 1; k <= tos; k++, trans++)
        {
            fm = trans->fm.value;
            to = trans->to.value;
            nf = trans->nf.value;
            pr_info("LBRSTACK2 [%02x]: 0x%llx -> 0x%llx; 0x%llx\n", k, fm, to, nf);
        }
    }
}

static void _auxi_print_LBStack_newgen(struct MSRCFGMD_ModuVer *MD)
{
    // CHAPTER 19 LAST BRANCH RECORDS
    // P705:  The most recent LBR entry is stored in IA32_LBR_0_*
    struct MSRCFGMD_ImageEle *elems = MD->vmexit_store->elems;
    struct TransferRecord *trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
    int rcd_num = LBRSTACK_SIZE;

    for (int i = 0; i < LBRSTACK_SIZE; i++, trans++)
    {
        u64 ipv = trans->fm.value;
        if (ipv == 0)
        {
            rcd_num = i;
            break;
        }
    }
    if (rcd_num == 0)
        return;

    // 19.1.3 Record Data
    // P708: Table 19-3. IA32_LBR_x_INFO and IA32_LER_INFO Branch Type Encodings
    // volume 4; P69, Register Address: 1200H−121FH
    trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
    trans += rcd_num - 1;
    for (int i = rcd_num - 1; i >= 0; i--, trans--)
    {
        u64 fm, to, nf;
        fm = trans->fm.value;
        to = trans->to.value;
        nf = trans->nf.value;
        pr_info("LBRSTACK3 [%02x]: 0x%llx -> 0x%llx; 0x%llx\n", i, fm, to, nf);
    }
}

static void auxi_print_LBRStack(struct MSRCFGMD_ModuVer *MD)
{
    switch (CPU_VMX_VERSION)
    {
    case LBRMSR_LEGACY:
        _auxi_print_LBRStack_legacy(MD);
        break;

    case LBRMSR_NEWGEN:
        _auxi_print_LBStack_newgen(MD);
        break;

    default:
        break;
    }
}

/**---------------------------------------------------------------------*/
static void _auxi_dump2buf_LBRStack_legacy(struct MSRCFGMD_ModuVer *MD)
{
    struct MSRCFGMD_ImageEle *elems = MD->vmexit_store->elems;
    u64 pmc = elems[VMEXIT_MSRSTORE_PMC0_INDEX].value;
    int rcd_num;

    if (pmc > PMC0MSR_INIT_VALUE)
        rcd_num = pmc - PMC0MSR_INIT_VALUE;
    else
        rcd_num = LBRSTACK_SIZE;

    struct LBRRcd_Data *rcd_ptr = &gRcdDumpBuf->rcd_ptr[rcd_num];
    int tos = elems[VMEXIT_MSRSTORE_LBRTOS_INDEX].value & 0xff;
    if (rcd_num > tos)
    {
        // [LBRSTACK_SIZE-tos-rcd_num+1, LBRSTACK_SIZE], [0,tos]
        struct TransferRecord *trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
        int first_idx = (LBRSTACK_SIZE - (rcd_num - tos)) + 1;
        trans += first_idx;
        for (int m = first_idx; m < LBRSTACK_SIZE; m++, trans++, rcd_ptr++)
        {
            rcd_ptr->fm = trans->fm.value;
            rcd_ptr->to = trans->to.value;
            rcd_ptr->nf = trans->nf.value;
        }

        // [0,tos]
        trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
        for (int n = 0; n <= tos; n++, trans++, rcd_ptr++)
        {
            rcd_ptr->fm = trans->fm.value;
            rcd_ptr->to = trans->to.value;
            rcd_ptr->nf = trans->nf.value;
        }
    }
    else
    {
        // [tos-rcd_num+1, tos]
        struct TransferRecord *trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
        trans += (tos - rcd_num) + 1;
        for (int k = (tos - rcd_num) + 1; k <= tos; k++, trans++, rcd_ptr++)
        {
            rcd_ptr->fm = trans->fm.value;
            rcd_ptr->to = trans->to.value;
            rcd_ptr->nf = trans->nf.value;
        }
    }

    gRcdDumpBuf->k_write_cursor += rcd_num;
}

static void _auxi_dump2buf_LBRStack_newgen(struct MSRCFGMD_ModuVer *MD)
{
    // CHAPTER 19 LAST BRANCH RECORDS
    // P705:  The most recent LBR entry is stored in IA32_LBR_0_*
    struct MSRCFGMD_ImageEle *elems = MD->vmexit_store->elems;
    struct TransferRecord *trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
    int rcd_num = LBRSTACK_SIZE;

    for (int i = 0; i < LBRSTACK_SIZE; i++, trans++)
    {
        u64 ipv = trans->fm.value;
        if (ipv == 0)
        {
            rcd_num = i;
            break;
        }
    }
    if (rcd_num == 0)
        return;

    // 19.1.3 Record Data
    // P708: Table 19-3. IA32_LBR_x_INFO and IA32_LER_INFO Branch Type Encodings
    // volume 4; P69, Register Address: 1200H−121FH
    struct LBRRcd_Data *rcd_ptr = &gRcdDumpBuf->rcd_ptr[rcd_num];
    trans = (struct TransferRecord *)(elems + VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX);
    trans += rcd_num - 1;
    for (int i = rcd_num - 1; i >= 0; i--, trans--, rcd_ptr++)
    {
        rcd_ptr->fm = trans->fm.value;
        rcd_ptr->to = trans->to.value;
        rcd_ptr->nf = trans->nf.value;
    }

    gRcdDumpBuf->k_write_cursor += rcd_num;
}

/* ------------------------------------------------------------------
 * @brief Algorithm for allocating buffer to dump LBR records
 * if (gCurFillingLBRBuf == NULL)
 *     alloc_kernel_fillable_buffer();
 *     return;
 * endif
 * if (buffer is almost full)
 *     gCurFillingLBRBuf->k_filled = 1;
 *     alloc_kernel_fillable_buffer();
 * endif
 */
static void auxi_dump2buf_LBRStack(struct MSRCFGMD_ModuVer *MD)
{
    if (!gRcdDumpBuf)
    {
        alloc_kernel_fillable_buffer(MD->LBRRcd_DumpMgr);
        return;
    }

    // Filling LBR-records into buffer;
    switch (CPU_VMX_VERSION)
    {
    case LBRMSR_LEGACY:
        _auxi_dump2buf_LBRStack_legacy(MD);
        break;

    case LBRMSR_NEWGEN:
        _auxi_dump2buf_LBRStack_newgen(MD);
        break;

    default:
        break;
    }

    if (gRcdDumpBuf->k_write_cursor >= gRcdDumpBuf->max_capacity)
    {
        gRcdDumpBuf->k_filled = 1;
        gRcdDumpBuf->rcd_num = gRcdDumpBuf->k_write_cursor;
        alloc_kernel_fillable_buffer(MD->LBRRcd_DumpMgr);
    }
}

/**----------------------------------------------------------------------------
 * @brief Print MSRs related to LBR+PMU
 */
void auxi_print_vmcs_status(struct MSRCFGMD_ModuVer *MD)
{
    u32 exit_reason, exit_intr_info;
    pr_info("VMEntry: intr_info=%08x errcode=%08x ilen=%08x\n",
            vmcs_read32(VM_ENTRY_INTERRUPTION_INFORMATION_FIELD),
            vmcs_read32(VM_ENTRY_EXCEPTION_ERROR_CODE),
            vmcs_read32(VM_ENTRY_INSTRUCTION_LENGTH));
    pr_info("VMExit: intr_info=%08x errcode=%08x ilen=%08x\n",
            vmcs_read32(VM_EXIT_INTERRUPTION_INFORMATION),
            vmcs_read32(VM_EXIT_INTERRUPTION_ERROR_CODE),
            vmcs_read32(VM_EXIT_INSTRUCTION_LENGTH));
    pr_info("Interruptibility = %08x  ActivityState = %08x\n",
            vmcs_read32(GUEST_INTERRUPTIBILITY_STATE),
            vmcs_read32(GUEST_ACTIVITY_STATE));
    exit_reason = vmcs_read32(VM_EXIT_REASON);
    exit_intr_info = vmcs_read32(VM_EXIT_INTERRUPTION_INFORMATION);
    pr_info("VMExit reason=%08x exit_intr_info=%08x", exit_reason, exit_intr_info);

    u64 host_perf_ctrl, guest_perf_ctrl, lbr_ctrl;
    host_perf_ctrl = vmcs_read64(HOST_IA32_PERF_GLOBAL_CTRL_FULL);
    guest_perf_ctrl = vmcs_read64(GUEST_IA32_PERF_GLOBAL_CTRL_FULL);
    lbr_ctrl = vmcs_read64(GUEST_IA32_LBR_CTL_FULL);
    pr_info("host_perf_ctrl=0x%016llx; guest_perf_ctrl=0x%016llx; lbr_ctrl=0x%016llx",
            host_perf_ctrl, guest_perf_ctrl, lbr_ctrl);
}

/**----------------------------------------------------------------------------
 * @brief Dump the Local Vector Table entries from a virtual-API memory page.
 */
static void auxi_dump_vapic_vectors(void)
{
    u64 VAPIC_BASE_ADDRESS, vapic_addr_ph, vapic_addr_va;

    // Map virtual-APIC memory page
    VAPIC_BASE_ADDRESS = vmcs_read64(VIRTUAL_APIC_ADDRESS_FULL);
    vapic_addr_ph = VAPIC_BASE_ADDRESS & (~0xFFFUL); // page aligned address

    if (!vapic_addr_ph)
        return;
    // end if()

    vapic_addr_va = (u64)__va(vapic_addr_ph);
    pr_info("MSR_IA32_APIC_BASE = %llx; vapic_addr_ph=%llx; vapic_addr_va=0x%llx\n", VAPIC_BASE_ADDRESS, vapic_addr_ph, vapic_addr_va);

    // Read LVT registers
    uint32_t lvt_timer, lvt_thermal, lvt_perf, lvt_lint0, lvt_lint1, lvt_error;
    lvt_timer = readl((void *)(vapic_addr_va + APIC_MMIO_LVT_TIMER));
    lvt_thermal = readl((void *)(vapic_addr_va + APIC_MMIO_LVT_THERMAL));
    lvt_perf = readl((void *)(vapic_addr_va + APIC_MMIO_LVT_PMC));
    lvt_lint0 = readl((void *)(vapic_addr_va + APIC_MMIO_LVT_LINT0));
    lvt_lint1 = readl((void *)(vapic_addr_va + APIC_MMIO_LVT_LINT1));
    lvt_error = readl((void *)(vapic_addr_va + APIC_MMIO_LVT_ERROR));

    // Dump LVT entries
    pr_info("Local Vector Table (LVT) Entries:\n");
    pr_info("LVT Timer:    0x%08x\n", lvt_timer);
    pr_info("LVT Thermal:  0x%08x\n", lvt_thermal);
    pr_info("LVT PerfMon:  0x%08x\n", lvt_perf);
    pr_info("LVT LINT0:    0x%08x\n", lvt_lint0);
    pr_info("LVT LINT1:    0x%08x\n", lvt_lint1);
    pr_info("LVT Error:    0x%08x\n", lvt_error);
}

static void vapiccfg_update_pmi_vector(void)
{
    u64 VAPIC_BASE_ADDRESS, vapic_addr_ph, vapic_addr_va;

    // Map virtual-APIC memory page
    VAPIC_BASE_ADDRESS = vmcs_read64(VIRTUAL_APIC_ADDRESS_FULL);
    vapic_addr_ph = VAPIC_BASE_ADDRESS & (~0xFFFUL); // page aligned address

    if (!vapic_addr_ph)
        return;
    // end if()

    vapic_addr_va = (u64)__va(vapic_addr_ph);
    // NMI mode, interrupt vector is 0x02
    writel(0x402, (void *)(vapic_addr_va + APIC_MMIO_LVT_PMC));
}

static void vapiccfg_restore_pmi_vector(void)
{
    // // Map virtual-APIC memory page
    // u64 VAPIC_BASE_ADDRESS = vmcs_read64(VIRTUAL_APIC_ADDRESS_FULL);
    // u64 vapic_addr_ph = VAPIC_BASE_ADDRESS & (~0xFFFUL); // page aligned address

    // if (!vapic_addr_ph)
    //     return;
    // // end if()

    // u64 vapic_addr_va = (u64)__va(vapic_addr_ph);
    // // NMI mode, interrupt vector is 0x02
    // writel(0x400, vapic_addr_va + APIC_MMIO_LVT_PMC);
}

/**------------------------------------------------------------------
 * @brief Dump MRS bitmaps for checking
 *
 */
static void auxi_dump_VMCSMSR_bitmaps(void)
{
    u64 msr_bitmap_pa = vmcs_read64(ADDRESS_OF_MSR_BITMAPS_FULL);
    u64 msr_bitmap_va = (u64)__va(msr_bitmap_pa);
    char *data = (char *)msr_bitmap_va;
    char buffer[512];

    pr_info("MSR bitmap: pa@0x%016llx; va@0x%016llx\n", msr_bitmap_pa, msr_bitmap_va);
    // Dump the memory region, which is already page aligned
    pr_info("Memory dump of 4KB starting at address %p:\n", data);
    for (int i = 0, idx = 0; i < PAGE_SIZE; i += 16)
    {
        idx = sprintf(buffer, "%04x: ", i);
        for (int j = 0; j < 16 && (i + j) < PAGE_SIZE; j++)
        {
            idx += sprintf(buffer + idx, "%02x ", data[i + j]);
        }
        pr_info("%s", buffer);
    }
}

static void msrbmcfg_update_MSR_bitmaps(void)
{
    // u64 msr_bitmap_pa = vmcs_read64(ADDRESS_OF_MSR_BITMAPS_FULL);
    // char *msr_bitmap_va = (char *)__va(msr_bitmap_pa);

    // // Make all MSRs are readable by VM
    // memset(msr_bitmap_va, 0, PAGE_SIZE / 2);

    // // IDX[IA32_TSC_DEADLINE] == 0x6e0
    // msr_bitmap_va[PAGE_SIZE / 2 + 0x6e0 / 8] &= ~(1UL << (0x6e0 % 8));
}

static void msrbmcfg_restore_MSR_bitmaps(void)
{
    // u64 msr_bitmap_pa = vmcs_read64(ADDRESS_OF_MSR_BITMAPS_FULL);
    // char *msr_bitmap_va = (char *)__va(msr_bitmap_pa);

    // // Make all MSRs are readable by VM
    // // memset(msr_bitmap_va, 1, PAGE_SIZE / 2);

    // // IDX[IA32_TSC_DEADLINE] == 0x6e0
    // msr_bitmap_va[PAGE_SIZE / 2 + 0x6e0 / 8] |= (1UL << (0x6e0 % 8));
}

/**********************************************kernel hooks **************************************/
bool expected_kernel_version = true;

/**----------------------------------------------------------------
 * @brief Important control bits
 */
#define VMEXEC_CTRL_USETRPSHADOW (1UL << 21)
#define VMEXEC_CTRL_MSRBITMAP (1UL << 28)
#define VMEXIT_CTRL_SAVEDEBUGCTRL (1UL << 2)
#define VMEXIT_CTRL_LOADPERFCTRL (1UL << 12)
#define VMEXIT_CTRL_CLEARLBRCTRL (1UL << 26)
#define VMEXIT_CTRL_SAVEPERFGCTRL (1UL << 30)
#define VMENTRY_CTRL_LOADDEBUGCTRL (1UL << 2)
#define VMENTRY_CTRL_LOADPERFGCTRL (1UL << 13)
#define VMENTRY_CTRL_LOADLBRCTRL (1UL << 21)

/**----------------------------------------------------------------
 * Invoked once by KVM if current vCPU is not monitored.
 * Invoked with mutex lock held
 * @param kvmcfi_cfg
 */
void kvmcfi_cfgvcpu_init(struct MSRCFGMD_KvmVer *kvmcfi_cfg)
{
    BUG_ON(kvmcfi_cfg->moduver != NULL);
    struct MSRCFGMD_ModuVer *MD = vmcscfg__mdbuf_allocate();
    if (MD == NULL)
        goto vmcs_init_fail;
    // end if()
    kvmcfi_cfg->moduver = MD;
    MD->kernver = kvmcfi_cfg;

    // configure VMCS
    u64 val;
    switch (CPU_VMX_VERSION)
    {
    case LBRMSR_LEGACY:
    {
        // P949 25.6.1 Pin-Based VM-Execution Controls
        // A typical value returned by original KVM: 0x000000ff
        u32 old_pin_ctrl, new_pin_ctrl;
        new_pin_ctrl = old_pin_ctrl = vmcs_read32(PIN_BASED_VM_EXECUTION_CONTROLS);
        vmcs_write32(PIN_BASED_VM_EXECUTION_CONTROLS, new_pin_ctrl);
        MD->orig_pin_ctrl = old_pin_ctrl;

        // P950 25.6.2 Processor-Based VM-Execution Controls
        // A typical value returned by original KVM: 0xb5a06dfa
        u32 old_exec_ctrl, new_exec_ctrl;
        new_exec_ctrl = old_exec_ctrl = vmcs_read32(PRIMARY_PROCESSOR_BASED_VM_EXECUTION_CONTROLS);
        vmcs_write32(PRIMARY_PROCESSOR_BASED_VM_EXECUTION_CONTROLS, new_exec_ctrl);
        MD->orig_primary_exec_ctrl = old_exec_ctrl;

        // P961 25.7 VM-EXIT CONTROL FIELDS
        // A typical value returned by original KVM: 0x00abefff
        u32 old_vmexit_ctrl, new_vmexit_ctrl;
        new_vmexit_ctrl = old_vmexit_ctrl = vmcs_read32(PRIMARY_VM_EXIT_CONTROLS);
        if (old_vmexit_ctrl | VMEXIT_CTRL_SAVEDEBUGCTRL)
            new_vmexit_ctrl &= (~VMEXIT_CTRL_SAVEDEBUGCTRL);
        // endif
        VMEXIT_DEBUGCTRL_NOSAVE = true;

        // clear IA32_PERF_GLOBAL_CTL on VMEXIT
        if (!(old_vmexit_ctrl & VMEXIT_CTRL_LOADPERFCTRL))
            new_vmexit_ctrl |= VMEXIT_CTRL_LOADPERFCTRL;
        // end if()
        val = vmcs_read64(HOST_IA32_PERF_GLOBAL_CTRL_FULL);
        MD->orig_host_ia32_perf_global_ctrl = val;
        vmcs_write64(HOST_IA32_PERF_GLOBAL_CTRL_FULL, 0); // Load 0 on VMEXIT
        VMEXIT_PERFGCTRL_LOAD0 = true;

        WARN_ON((old_vmexit_ctrl & VMEXIT_CTRL_CLEARLBRCTRL) != 0);

        if (old_vmexit_ctrl | VMEXIT_CTRL_SAVEPERFGCTRL)
            new_vmexit_ctrl &= (~VMEXIT_CTRL_SAVEPERFGCTRL);
        // endif
        VMEXIT_PERFGCTRL_NOSAVE = true;

        // Update VM-EXIT CONTROL FIELDS
        vmcs_write32(PRIMARY_VM_EXIT_CONTROLS, new_vmexit_ctrl);
        MD->orig_vmexit_ctrl = old_vmexit_ctrl;

        // P963 25.8 VM-ENTRY CONTROL FIELDS
        // A typical value returned by original KVM: 0x0001d1ff
        u32 old_vmentry_ctrl, new_vmentry_ctrl;
        new_vmentry_ctrl = old_vmentry_ctrl = vmcs_read32(VM_ENTRY_CONTROLS);

        if (!(old_vmentry_ctrl & VMENTRY_CTRL_LOADDEBUGCTRL))
            new_vmentry_ctrl |= VMENTRY_CTRL_LOADDEBUGCTRL;
        // end if()
        val = vmcs_read64(GUEST_IA32_DEBUGCTL_FULL);
        MD->orig_guest_ia32_debug_ctrl = val;
        vmcs_write64(GUEST_IA32_DEBUGCTL_FULL, GUEST_DEBUG_CTRL);
        VMENTRY_DEBUGCTRL_LOADED = true;

        if (!(old_vmentry_ctrl & VMENTRY_CTRL_LOADPERFGCTRL))
            new_vmentry_ctrl |= VMENTRY_CTRL_LOADPERFGCTRL;
        // end if()
        val = vmcs_read64(GUEST_IA32_PERF_GLOBAL_CTRL_FULL);
        MD->orig_guest_ia32_perf_global_ctrl = val;
        vmcs_write64(GUEST_IA32_PERF_GLOBAL_CTRL_FULL, GUEST_PERF_GLOBAL_CTRL);
        VMENTRY_PERFGCTRL_LOADED = true;

        WARN_ON((old_vmentry_ctrl & VMENTRY_CTRL_LOADLBRCTRL) != 0);

        // Update VM-ENTRY CONTROL FIELDS
        vmcs_write32(VM_ENTRY_CONTROLS, new_vmentry_ctrl);
        MD->orig_vmentry_ctrl = old_vmentry_ctrl;

        // Setting MSR-load and MSR-store lists
        msrcfg_loadstoremsr_init_legacy(MD);

        // Print debug information
        pr_info("old_vmentry_ctrl @0x%08x; new_vmentry_ctrl @0x%08x", old_vmentry_ctrl, new_vmentry_ctrl);
        pr_info("old_vmexit_ctrl @0x%08x; new_vmexit_ctrl @0x%08x", old_vmexit_ctrl, new_vmexit_ctrl);
    }
    break;

    case LBRMSR_NEWGEN:
    {
        // P949 25.6.1 Pin-Based VM-Execution Controls
        // A typical value returned by original KVM: 0x000000ff
        u32 old_pin_ctrl, new_pin_ctrl;
        new_pin_ctrl = old_pin_ctrl = vmcs_read32(PIN_BASED_VM_EXECUTION_CONTROLS);
        vmcs_write32(PIN_BASED_VM_EXECUTION_CONTROLS, new_pin_ctrl);
        MD->orig_pin_ctrl = old_pin_ctrl;

        // P950 25.6.2 Processor-Based VM-Execution Controls
        // A typical value returned by original KVM: 0xb5a26dfa
        u32 old_exec_ctrl, new_exec_ctrl;
        new_exec_ctrl = old_exec_ctrl = vmcs_read32(PRIMARY_PROCESSOR_BASED_VM_EXECUTION_CONTROLS);
        vmcs_write32(PRIMARY_PROCESSOR_BASED_VM_EXECUTION_CONTROLS, new_exec_ctrl);
        MD->orig_primary_exec_ctrl = old_exec_ctrl;

        // P961 25.7 VM-EXIT CONTROL FIELDS
        // A typical value returned by original KVM: 0x000befff
        u32 old_vmexit_ctrl, new_vmexit_ctrl;
        new_vmexit_ctrl = old_vmexit_ctrl = vmcs_read32(PRIMARY_VM_EXIT_CONTROLS);
        if (old_vmexit_ctrl & VMEXIT_CTRL_SAVEDEBUGCTRL) // avoid corrupting our configuration
            new_vmexit_ctrl &= (~VMEXIT_CTRL_SAVEDEBUGCTRL);
        // endif
        VMEXIT_DEBUGCTRL_NOSAVE = true;

        // clear IA32_PERF_GLOBAL_CTL on VMEXIT
        if (!(old_vmexit_ctrl & VMEXIT_CTRL_LOADPERFCTRL))
            new_vmexit_ctrl |= VMEXIT_CTRL_LOADPERFCTRL;
        // end if()
        val = vmcs_read64(HOST_IA32_PERF_GLOBAL_CTRL_FULL);
        MD->orig_host_ia32_perf_global_ctrl = val;
        vmcs_write64(HOST_IA32_PERF_GLOBAL_CTRL_FULL, 0); // Load 0 on VMEXIT
        VMEXIT_PERFGCTRL_LOAD0 = true;

        // clear IA32_LBR_CTL on VMEXIT
        if (!(old_vmexit_ctrl & VMEXIT_CTRL_CLEARLBRCTRL))
            new_vmexit_ctrl |= VMEXIT_CTRL_CLEARLBRCTRL;
        // end if()
        VMEXIT_LBRCTRL_CLEAR = true;

        // Avoid corruptting our configurations
        if (old_vmexit_ctrl & VMEXIT_CTRL_SAVEPERFGCTRL)
            new_vmexit_ctrl &= (~VMEXIT_CTRL_SAVEPERFGCTRL);
        // endif
        VMEXIT_PERFGCTRL_NOSAVE = true;

        // Update VM-EXIT CONTROL FIELDS
        vmcs_write32(PRIMARY_VM_EXIT_CONTROLS, new_vmexit_ctrl);
        MD->orig_vmexit_ctrl = old_vmexit_ctrl;

        // P963 25.8 VM-ENTRY CONTROL FIELDS
        // A typical value returned by original KVM: 0x000053ff
        u32 old_vmentry_ctrl, new_vmentry_ctrl;
        new_vmentry_ctrl = old_vmentry_ctrl = vmcs_read32(VM_ENTRY_CONTROLS);

        if (!(old_vmentry_ctrl & VMENTRY_CTRL_LOADDEBUGCTRL))
            new_vmentry_ctrl |= VMENTRY_CTRL_LOADDEBUGCTRL;
        // end if()
        val = vmcs_read64(GUEST_IA32_DEBUGCTL_FULL);
        MD->orig_guest_ia32_debug_ctrl = val;
        vmcs_write64(GUEST_IA32_DEBUGCTL_FULL, GUEST_DEBUG_CTRL);
        VMENTRY_DEBUGCTRL_LOADED = true;

        if (!(old_vmentry_ctrl & VMENTRY_CTRL_LOADPERFGCTRL))
            new_vmentry_ctrl |= VMENTRY_CTRL_LOADPERFGCTRL;
        // end if()
        val = vmcs_read64(GUEST_IA32_PERF_GLOBAL_CTRL_FULL);
        MD->orig_guest_ia32_perf_global_ctrl = val;
        vmcs_write64(GUEST_IA32_PERF_GLOBAL_CTRL_FULL, GUEST_PERF_GLOBAL_CTRL);
        VMENTRY_PERFGCTRL_LOADED = true;

        if (!(old_vmentry_ctrl & VMENTRY_CTRL_LOADLBRCTRL))
            new_vmentry_ctrl |= VMENTRY_CTRL_LOADLBRCTRL;
        // end if()
        val = vmcs_read64(GUEST_IA32_LBR_CTL_FULL);
        MD->orig_guest_ia32_lbr_ctrl = val;
        vmcs_write64(GUEST_IA32_LBR_CTL_FULL, GUEST_BRANCH_FILTERING);
        VMENTRY_LBRCTRL_LOADED = true;

        // Update VM-ENTRY CONTROL FIELDS
        vmcs_write32(VM_ENTRY_CONTROLS, new_vmentry_ctrl);
        MD->orig_vmentry_ctrl = old_vmentry_ctrl;

        // Setting MSR-load and MSR-store lists
        msrcfg_loadstoremsr_init_newgen(MD);

        // Print debug information
        pr_info("old_vmentry_ctrl @0x%08x; new_vmentry_ctrl @0x%08x", old_vmentry_ctrl, new_vmentry_ctrl);
        pr_info("old_vmexit_ctrl @0x%08x; new_vmexit_ctrl @0x%08x", old_vmexit_ctrl, new_vmexit_ctrl);
    }
    break;

    default:
        break;
    }

    // MSR load and store areas at vm-entry and vm-exit events;
    struct MSRCFGMD_ImageSec *IMG = MD->vmentry_load;
    kvmcfi_cfg->entry_msrload_cnt = IMG->nr_inuse;
    kvmcfi_cfg->entry_msrload_pa = __pa(IMG->elems);
    MD->orig_vmentry_msrload_cnt = vmcs_read32(VM_ENTRY_MSR_LOAD_COUNT);
    MD->orig_vmentry_msrload_addr = vmcs_read64(VM_ENTRY_MSR_LOAD_ADDRESS_FULL);
    vmcs_write32(VM_ENTRY_MSR_LOAD_COUNT, kvmcfi_cfg->entry_msrload_cnt);
    vmcs_write64(VM_ENTRY_MSR_LOAD_ADDRESS_FULL, kvmcfi_cfg->entry_msrload_pa);
    // pr_info("vm-entry msr-load %d entries @0x%016llx", IMG->nr_inuse, kvmcfi_cfg->entry_msrload_pa);

    IMG = MD->vmexit_load;
    kvmcfi_cfg->exit_msrload_cnt = IMG->nr_inuse;
    kvmcfi_cfg->exit_msrload_pa = __pa(IMG->elems);
    MD->orig_vmexit_msrload_cnt = vmcs_read32(VM_EXIT_MSR_LOAD_COUNT);
    MD->orig_vmexit_msrload_addr = vmcs_read64(VM_EXIT_MSR_LOAD_ADDRESS_FULL);
    vmcs_write32(VM_EXIT_MSR_LOAD_COUNT, kvmcfi_cfg->exit_msrload_cnt);
    vmcs_write64(VM_EXIT_MSR_LOAD_ADDRESS_FULL, kvmcfi_cfg->exit_msrload_pa);
    // pr_info("vm-exit msr-load %d entries @0x%016llx", IMG->nr_inuse, kvmcfi_cfg->exit_msrload_pa);

    IMG = MD->vmexit_store;
    kvmcfi_cfg->exit_msrstore_cnt = IMG->nr_inuse;
    kvmcfi_cfg->exit_msrstore_pa = __pa(IMG->elems);
    MD->orig_vmexit_msrstore_cnt = vmcs_read32(VM_EXIT_MSR_STORE_COUNT);
    MD->orig_vmexit_msrstore_addr = vmcs_read64(VM_EXIT_MSR_STORE_ADDRESS_FULL);
    vmcs_write32(VM_EXIT_MSR_STORE_COUNT, kvmcfi_cfg->exit_msrstore_cnt);
    vmcs_write64(VM_EXIT_MSR_STORE_ADDRESS_FULL, kvmcfi_cfg->exit_msrstore_pa);
    // pr_info("vm-exit msr-store %d entries @0x%016llx", IMG->nr_inuse, kvmcfi_cfg->exit_msrstore_pa);

    if (MD->orig_primary_exec_ctrl & VMEXEC_CTRL_USETRPSHADOW)
    {
        vapiccfg_update_pmi_vector();
        auxi_dump_vapic_vectors();
    }

    if (MD->orig_primary_exec_ctrl & VMEXEC_CTRL_MSRBITMAP)
    {
        msrbmcfg_update_MSR_bitmaps();
        // auxi_dump_VMCSMSR_bitmaps();
    }

    // kvmcfi_ptr->dump_vmcs(kvmcfi_cfg->vcpu);

    // Create a memory region remapped to user space;
    lbrstack_create__dumpping_buffer(MD);

    return;

vmcs_init_fail:
    WARN_ON(MD == NULL);
    return;
}

bool vm_trigger_pmi = false;
bool kvmcfi_vcpu_preerun(struct MSRCFGMD_KvmVer *kvmcfi_cfg)
{
    // struct kvm_vcpu *vcpu = (struct kvm_vcpu *)kvmcfi_cfg->vcpu;

    if (vm_trigger_pmi)
    {
        pr_info("%s\n", __FUNCTION__);
        // kvmcfi_ptr->dump_vmcs(kvmcfi_cfg->vcpu);
        vm_trigger_pmi = false;
    }
    return false;
}

/**----------------------------------------------------------------------------
 * @brief This function dumps LBR records into a recording buffer.
 * @return TRUE if INTERRUPT is triggered by LBR+PMU.
 */
bool kvmcfi_vcpu_profiler(struct MSRCFGMD_KvmVer *kvmcfi_cfg)
{
    struct MSRCFGMD_ModuVer *MD = kvmcfi_cfg->moduver;
    struct MSRCFGMD_ImageEle *elems = MD->vmexit_store->elems;
    u64 pmc = elems[VMEXIT_MSRSTORE_PMC0_INDEX].value;
    if (pmc == PMC0MSR_INIT_VALUE) // No new LBR record
        return false;
    // end if()

    u32 exit_reason = vmcs_read32(VM_EXIT_REASON);
    switch (exit_reason)
    {
    case EXIT_REASON_EXCEPTION_NMI:
    {
        // kvmcfi_ptr->dump_vmcs(kvmcfi_cfg->vcpu);

        u64 status = elems[VMEXIT_MSRSTORE_PERFSTATUS_INDEX].value;
        u64 pmc = elems[VMEXIT_MSRSTORE_PMC0_INDEX].value;
        u32 exit_intr_info = vmcs_read32(VM_EXIT_INTERRUPTION_INFORMATION);
        if (status && exit_intr_info == 0x80000202)
        {
            pr_info("PMI captured: PERF_STATUS = 0x%016llx, PMC=0x%016llx\n", status, pmc);

            // Notify vmx_vcpu_enter_exit() there is a PMI trigged during VM execution.
            struct kvm_vcpu *vcpu = (struct kvm_vcpu *)kvmcfi_cfg->vcpu;
            vcpu->arch.kvmcfi_pmi = 0x80000022;

            vm_trigger_pmi = true;
            // return true;
        }
    }
    break;

    case EXIT_REASON_MSR_WRITE:
    {
        // struct kvm_vcpu *vcpu = (struct kvm_vcpu *)kvmcfi_cfg->vcpu;
        // WARN_ON(vcpu == NULL);
        // if (vcpu != NULL)
        // {
        //     ulong rcx = vcpu->arch.regs[VCPU_REGS_RCX];
        //     pr_info("REASON=%x; [rcx] = 0x%016lx", exit_reason, rcx);
        // }
    }
    break;

    default:
    {
        // auxi_print_vmcs_status(MD);
    }
    break;
    }

    // auxi_print_MSRStackTop(MD);
    // auxi_print_LBRStack(MD);
    auxi_dump2buf_LBRStack(MD);

    return false;
}

void kvmcfi_cfgvcpu_fini(struct MSRCFGMD_KvmVer *kvmcfi_cfg)
{
    struct MSRCFGMD_ModuVer *MD = kvmcfi_cfg->moduver;
    WARN_ON(MD == NULL);

    // Restore the original settings
    vmcs_write64(HOST_IA32_PERF_GLOBAL_CTRL_FULL, MD->orig_host_ia32_perf_global_ctrl);
    vmcs_write64(GUEST_IA32_DEBUGCTL_FULL, MD->orig_guest_ia32_debug_ctrl);
    vmcs_write64(GUEST_IA32_PERF_GLOBAL_CTRL_FULL, MD->orig_guest_ia32_perf_global_ctrl);
    vmcs_write64(GUEST_IA32_LBR_CTL_FULL, MD->orig_guest_ia32_lbr_ctrl);

    // // Restore the msr-load & msr-store lists
    vmcs_write32(VM_ENTRY_MSR_LOAD_COUNT, MD->orig_vmentry_msrload_cnt);
    vmcs_write64(VM_ENTRY_MSR_LOAD_ADDRESS_FULL, MD->orig_vmentry_msrload_addr);
    vmcs_write32(VM_EXIT_MSR_LOAD_COUNT, MD->orig_vmexit_msrload_cnt);
    vmcs_write64(VM_EXIT_MSR_LOAD_ADDRESS_FULL, MD->orig_vmexit_msrload_addr);
    vmcs_write32(VM_EXIT_MSR_STORE_COUNT, MD->orig_vmexit_msrstore_cnt);
    vmcs_write64(VM_EXIT_MSR_STORE_ADDRESS_FULL, MD->orig_vmexit_msrstore_addr);

    vmcs_write32(PIN_BASED_VM_EXECUTION_CONTROLS, MD->orig_pin_ctrl);
    vmcs_write32(PRIMARY_PROCESSOR_BASED_VM_EXECUTION_CONTROLS, MD->orig_primary_exec_ctrl);
    vmcs_write32(VM_ENTRY_CONTROLS, MD->orig_vmentry_ctrl);
    vmcs_write32(PRIMARY_VM_EXIT_CONTROLS, MD->orig_vmexit_ctrl);

    if (MD->orig_primary_exec_ctrl & VMEXEC_CTRL_USETRPSHADOW)
        vapiccfg_restore_pmi_vector();
    // end if()

    if (MD->orig_primary_exec_ctrl & VMEXEC_CTRL_MSRBITMAP)
        msrbmcfg_restore_MSR_bitmaps();
    // end if()

    // Dump VMCS for correctness checking
    // kvmcfi_ptr->dump_vmcs(kvmcfi_cfg->vcpu);

    // Fee memory pages for current recording buffer;
    if (MD->mmapped)
        lbrstack_destroy_dumpping_buffer(MD);
    // end if()

    // Release vmcs_msrconfig_md entry
    if (MD != NULL)
    {
        vmcscfg__mdbuf_release(MD);
        kvmcfi_cfg->moduver = NULL;
    }
}

/*******************************************Module init & fini************************************/

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 7, 0)
#define KPROBE_LOOKUP 1
#include <linux/kprobes.h>
typedef unsigned long (*kallsyms_lookup_name_t)(const char *name);
static struct kprobe kp = {.symbol_name = "kallsyms_lookup_name"};
#endif

static int auxi_identify_cpuarch(void)
{
    // Call CPUID with eax = 1, which returns CPU info in eax register
    unsigned int eax = 1, ebx = 0, ecx = 0, edx = 0;
    native_cpuid(&eax, &ebx, &ecx, &edx);

    // Extract family and model
    unsigned int cpu_family = (eax >> 8) & 0xF;       // Bits 11:8
    unsigned int cpu_model = (eax >> 4) & 0xF;        // Bits 7:4
    unsigned int cpu_ext_family = (eax >> 20) & 0xFF; // Bits 27:20
    unsigned int cpu_ext_model = (eax >> 16) & 0xF;   // Bits 19:16

    // Combine extended model and family if needed
    cpu_family += cpu_ext_family;
    cpu_model += (cpu_ext_model << 4);

    if (cpu_family == 0x6)
    {
        switch (cpu_model)
        {
        case 0x3F: // 06_3FH
        case 0x55: // 06_55H
            CPU_VMX_VERSION = LBRMSR_LEGACY;
            GUEST_DEBUG_CTRL = DEBUGCTLMSR_ENLBR;
            GUEST_PERF_GLOBAL_CTRL = PERFCTRLMSR_ENABLE_PMC0;
            GUEST_BRANCH_FILTERING = LBRSELMSR_FILTERING;
            LBRSTACK_SIZE = 32;
            break;

        case 0xBA: // 06_BAH
        case 0xB7: // 06_B7H
        case 0xBF: // 06_BFH
            CPU_VMX_VERSION = LBRMSR_NEWGEN;
            GUEST_DEBUG_CTRL = DEBUGCTLMSR_ENLBR;
            GUEST_PERF_GLOBAL_CTRL = PERFCTRLMSR_ENABLE_PMC0;
            GUEST_BRANCH_FILTERING = LBRCTLMSR_FILTERING;
            LBRSTACK_SIZE = 32;
            break;

        default:
            CPU_VMX_VERSION = LBRMSR_LEGACY;
            LBRSTACK_SIZE = 32;
            GUEST_DEBUG_CTRL = 0UL;
            GUEST_PERF_GLOBAL_CTRL = 0UL;
            GUEST_BRANCH_FILTERING = 0UL;
            break;
        }
    }
    else
    {
        CPU_VMX_VERSION = LBRMSR_LEGACY;
        LBRSTACK_SIZE = 32;
    }

    pr_info("DisplayFamily_DisplayModel: %02X_%02X\n", cpu_family, cpu_model);
    return 0;
}

static int kvmvcfi_profiler__init(void)
{
    unsigned long symaddr;
    char *pstrSym = NULL;

    pr_info("%s loaded.\n", __FUNCTION__);
    pr_info("Important notice: please configure VM using only 1 vcpu to run this profiler!\n");

    auxi_identify_cpuarch();

#ifdef KPROBE_LOOKUP
    kallsyms_lookup_name_t kallsyms_lookup_name;
    if (register_kprobe(&kp) != 0)
    {
        pstrSym = "kallsyms_lookup_name";
        goto exit_badkernel;
    }

    kallsyms_lookup_name = (kallsyms_lookup_name_t)kp.addr;
    unregister_kprobe(&kp);
    // pr_info("kallsyms_lookup_name: @0x%016llx\n", (u64)kallsyms_lookup_name);
#endif

    symaddr = kallsyms_lookup_name("kvmcfi_ctl");
    if (!symaddr)
    {
        pstrSym = "kvmcfi_ctl";
        goto exit_badkernel;
    }
    kvmcfi_ptr = (struct KVMCFI_Ctrl *)symaddr;
    if (!kvmcfi_ptr->dump_vmcs)
        goto exit_badkernel;
    // end if
    pr_info("kvmcfi_ctl @0x%016llx\n", (u64)kvmcfi_ptr);

    // return -ENOMEM if failed, otherwise 0 if success
    if (vmcscfg__create_manager())
    {
        pstrSym = "vmcs_msrcfg_create_manager";
        goto exit_cmgr_fail;
    }

    if (!kvmvcfi_misc_init())
    {
        pstrSym = "kvmvcfi_misc_init";
        goto exit_misc_fail;
    }
    expected_kernel_version = true;

    // Initialize kvmcfi_ctl
    spin_lock_init(&kvmcfi_ptr->lock);
    kvmcfi_ptr->ref_cnt = 0;
    kvmcfi_ptr->init = (fty_vp)kvmcfi_cfgvcpu_init;
    kvmcfi_ptr->fini = (fty_vp)kvmcfi_cfgvcpu_fini;
    kvmcfi_ptr->pree_vcpu_run = (fty_bp)kvmcfi_vcpu_preerun;
    kvmcfi_ptr->post_vcpu_run = (fty_bp)kvmcfi_vcpu_profiler;
    kvmcfi_ptr->enable = true;
    return 0;

exit_misc_fail:
    vmcscfg_destroy_manager();

exit_cmgr_fail:
exit_badkernel:
    pr_info("Failed to find %s\n", pstrSym);
    expected_kernel_version = false;
    return -1;
}

static void kvmvcfi_profiler__fini(void)
{
    if (!expected_kernel_version)
        goto exit_badkernel;

    // Set flags for kvmcfi exiting
    kvmcfi_ptr->disable = true;
    while (kvmcfi_ptr->ref_cnt > 0)
        msleep(1000);
    kvmcfi_ptr->enable = false;  // Allow re-load this module
    kvmcfi_ptr->disable = false; // Allow re-load this module

    // Reclaim resources
    kvmcfi_misc_fini();
    vmcscfg_destroy_manager();

exit_badkernel:
    pr_info("%s exited\n", __FUNCTION__);
}

module_init(kvmvcfi_profiler__init);
module_exit(kvmvcfi_profiler__fini);
MODULE_LICENSE("Dual BSD/GPL");
