#ifndef _LBR_PMU_CFI_H__
#define _LBR_PMU_CFI_H__

#include "../com/rcdbuf.h"
#include <linux/kernel.h>
#include <linux/kvm_host.h>
#include <linux/types.h>

// Related MSRs
#define MSR_IA32_PERFEVTSEL0 0x186
#define MSR_LBR_SELECT 0x1C8 // Legacy LBR related MSRs
#define MSR_LBR_TOS 0x1C9    // Legacy LBR related MSRs
#define MSR_IA32_DEBUGCTL 0x1D9
#define MSR_CORE_PERF_FIXED_CTR_CTRL 0x38D
#define MSR_IA32_PERF_GLOBAL_STATUS 0x38E
#define MSR_IA32_PERF_GLOBAL_CTRL 0x38F
#define MSR_IA32_PERF_GLOBAL_OVF_CTRL 0x390
#define MSR_IA32_PERF_GLOBAL_STATUS MSR_CORE_PERF_GLOBAL_STATUS      // 0x38E
#define MSR_IA32_PERF_GLOBAL_OVF_RESET MSR_CORE_PERF_GLOBAL_OVF_CTRL // 0x390
#define MSR_IA32_PERF_GLOBAL_STATUS_RESET MSR_IA32_PERF_GLOBAL_OVF_RESET
#define MSR_IA32_PERF_GLOBAL_STATUS_SET 0x391
#define MSR_IA32_PMC0 0x4C1
#define MSR_LASTBRANCH_0_FROM_IP 0x680 // Legacy LBR related MSRs
#define MSR_LASTBRANCH_0_TO_IP 0x6C0   // Legacy LBR related MSRs

/* DEBUGCTLMSR bits (others vary by model): */
#define DEBUGCTLMSR_LBR (1UL << 0) /* last branch recording */
#define DEBUGCTLMSR_BTF (1UL << 1) /* single-step on branches */
#define DEBUGCTLMSR_TR (1UL << 6)
#define DEBUGCTLMSR_BTS (1UL << 7)
#define DEBUGCTLMSR_BTINT (1UL << 8)
#define DEBUGCTLMSR_BTS_OFF_OS (1UL << 9)
#define DEBUGCTLMSR_BTS_OFF_USR (1UL << 10)
#define DEBUGCTLMSR_FREEZE_LBRS_ON_PMI (1UL << 11)
#define DEBUGCTLMSR_FREEZE_PERFMON_ON_PMI (1UL << 12)
#define DEBUGCTLMSR_FREEZE_IN_SMM (1UL << 14)
#define DEBUGCTLMSR_ENLBR (DEBUGCTLMSR_LBR | DEBUGCTLMSR_FREEZE_LBRS_ON_PMI | DEBUGCTLMSR_FREEZE_PERFMON_ON_PMI)

/* Legacy version of LBR filtering */
#define LBRSELMSR_NO_CPL0 (1UL << 0) // set if not monitoring
#define LBRSELMSR_NO_CPL3 (1UL << 1)
#define LBRSELMSR_NO_JCC (1UL << 2)
#define LBRSELMSR_NO_NEAR_REL_CALL (1UL << 3)
#define LBRSELMSR_NO_NEAR_IND_CALL (1UL << 4)
#define LBRSELMSR_NO_NEAR_RET (1UL << 5)
#define LBRSELMSR_NO_NEAR_IND_JMP (1UL << 6)
#define LBRSELMSR_NO_NEAR_REL_JMP (1UL << 7)
#define LBRSELMSR_NO_FAR_BRANCH (1UL << 8)
#define LBRSELMSR_EN_CALLSTACK (1UL << 9)
#define LBRSELMSR_FILTERING (LBRSELMSR_NO_CPL3 | LBRSELMSR_NO_JCC | LBRSELMSR_NO_NEAR_REL_CALL | \
                             LBRSELMSR_NO_NEAR_REL_JMP | LBRSELMSR_NO_FAR_BRANCH)

/* Steamlined version of Branch filtering with IA32_LBR_CTL */
#define LBRCTLMSR_LBREN BIT(0)
#define LBRCTLMSR_OS (0x1UL << 1)
#define LBRCTLMSR_USR (0x1UL << 2)
#define LBRCTLMSR_INDJMP (0x1UL << 18)
#define LBRCTLMSR_INDCAL (0x1UL << 20)
#define LBRCTLMSR_NERRET (0x1UL << 21)
#define LBRCTLMSR_INDFWD (LBRCTLMSR_INDJMP | LBRCTLMSR_INDCAL | LBRCTLMSR_NERRET)
#define LBRCTLMSR_FILTERING (LBRCTLMSR_LBREN | LBRCTLMSR_OS | LBRCTLMSR_INDFWD)

//------------------------------------------------------------------------------
// See Table 18-3. Legacy and Streamlined Operation with Freeze_Perfmon_On_PMI = 1
#define PERFRESETMSR_CLEAR_PMC0 (1UL << 0)
#define PERFRESETMSR_CLEAR_FIXED_PMC (7UL << 32)
#define PERFRESETMSR_RESET_LBRFRZ (1UL << 58)
#define PERFRESETMSR_RESET_CTRFRZ (1UL << 59)
#define PERF_OVFCTRL_RESET_ALL (PERFRESETMSR_CLEAR_PMC0 | PERFRESETMSR_CLEAR_FIXED_PMC | \
                                PERFRESETMSR_RESET_LBRFRZ | PERFRESETMSR_RESET_CTRFRZ)

// https://perfmon-events.intel.com/index.html?pltfrm=snb.html&evnt=ROB_MISC_EVENTS.LBR_INSERTS
#define PMUEVTSELMSR_ROB_MISC_EVENTS 0xCCUL
#define PMUEVTSELMSR_LBR_INSERTS (0x20UL << 8)
#define PMUEVTSELMSR_USR (1ULL << 16)
#define PMUEVTSELMSR_OS (1ULL << 17)
#define PMUEVTSELMSR_INT (1ULL << 20)
#define PMUEVTSELMSR_EN (1ULL << 22)
#define PMUEVTSELMSR_ROB_MISC_EVENTS_LBR_INSERTS (PMUEVTSELMSR_ROB_MISC_EVENTS |       \
                                                  PMUEVTSELMSR_LBR_INSERTS |           \
                                                  PMUEVTSELMSR_OS | PMUEVTSELMSR_USR | \
                                                  PMUEVTSELMSR_INT | PMUEVTSELMSR_EN)

// Figure 20-26. IA32_PERF_GLOBAL_CTRL MSR in Sandy Bridge Microarchitecture
#define PERFCTRLMSR_ENABLE_PMC0 (1UL << 0)

// The width of counter reported by CPUID.0AH:EAX[23:16] is 48 bits
#define PMC0MSR_INIT_VALUE 0xffffffffffe0UL

// Related VM execution-control bits
#define VMENTRYCTL_LOAD_DEBUG_CONTROLS (1UL << 2)
#define VMENTRYCTL_LOAD_IA32_PERF_GLOBAL_CTRL (1UL << 13)
#define VMENTRYCTL_LOAD_IA32_LBR_CTRL (1UL << 21)
#define VMEXITCTL_SAVE_DEBUG_CONTROLS (1UL << 2)
#define VMEXITCTL_LOAD_IA32_PERF_GLOBAL_CTRL (1UL << 12)
#define VMEXITCTL_CLEAR_IA32_LBR_CTRL (1UL << 26)
#define VMEXITCTL_SAVE_IA32_PERF_GLOBAL_CTRL (1UL << 30)
#define VMPINCTL_NMI_EXITING_CTRL (1UL << 3)
#define VMEXECCTL_NMI_WINDOW_EXITING (1UL << 22)

// Check vmcs_msrcfg_exitstoremsrs_init() for consistency.
extern bool VMEXIT_DEBUGCTRL_NOSAVE;
extern bool VMEXIT_PERFGCTRL_LOAD0;
extern bool VMEXIT_PERFGCTRL_NOSAVE;
extern bool VMEXIT_LBRCTRL_CLEAR;
extern bool VMENTRY_DEBUGCTRL_LOADED;
extern bool VMENTRY_PERFGCTRL_LOADED;
extern bool VMENTRY_LBRCTRL_LOADED;
extern int VMEXIT_MSRSTORE_LBRTOS_INDEX;
extern int VMEXIT_MSRSTORE_PERFSTATUS_INDEX;
extern int VMEXIT_MSRSTORE_PMC0_INDEX;
extern int VMEXIT_MSRSTORE_LBRSTK_FMIP0_INDEX;
extern int VMEXIT_MSRSTORE_LBRSTK_TOIP0_INDEX;
extern int VMEXIT_MSRSTORE_LBRSTK_INFO0_INDEX;
extern int LBRSTACK_SIZE; // Updated in msrcfg_loadstoremsr_init()
extern u64 GUEST_DEBUG_CTRL;
extern u64 GUEST_PERF_GLOBAL_CTRL;
extern u64 GUEST_BRANCH_FILTERING;
extern u64 PMCMSR_INIT_VALUE;

/*-----------------------------------------------------------------------------
 * Data structure for storing metadata managing MSR configurations.
 *
 * --------------------------------
 * |page1: MSRCFGMD_Manager
 * |
 * |-------------------------------
 * |page2: MSRCFGMD_ModuVer
 * | |---MSRCFGMD_ImageSec: vm-entry MSR-load list
 * | |---MSRCFGMD_ImageSec: vm-exit MSR-load list
 * | |---MSRCFGMD_ImageSec: vm-exit MSR-store list
 * |--------------------------------
 * |page3: MSRCFGMD_ModuVer
 * | |---MSRCFGMD_ImageSec: vm-entry MSR-load list
 * | |---MSRCFGMD_ImageSec: vm-exit MSR-load list
 * | |---MSRCFGMD_ImageSec: vm-exit MSR-store list
 * |--------------------------------
 * |page-n:
 *
 ----------------------------------------------------------------------------*/

struct MSRCFGMD_Manager;
struct MSRCFGMD_ModuVer;
struct MSRCFGMD_ImageSec;
struct MSRCFGMD_ImageEle;
struct MSRCFGMD_KvmVer;

/*----------------------------------------------------------------------------
 * MSRCFGMD_ImageSec <--1:n--> MSRCFGMD_ImageEle
 */
struct MSRCFGMD_ImageEle
{
    u32 index; // MSR index determined by architecture
    u32 resrv; // Not used
    u64 value; // Load into MSR or Save into chipcache image
} __aligned(16);

struct MSRCFGMD_ImageSec // vmcs_msrcfg_cache_image_section
{
    struct MSRCFGMD_ModuVer *MD;
    int nr_total, nr_inuse;
    struct MSRCFGMD_ImageEle elems[0];
};

/**----------------------------------------------------------------------------
 * Each instance starting at the beginning of a memory page.
 * The tail of an instance is used for MSR_ENTER_LOAD & MSR_EXIT_STORE.
 * MSRCFGMD_ModuVer <--1:2--> MSRCFGMD_ImageSec
 */
struct LBRRcd_DumpBufMgr;
struct MSRCFGMD_ModuVer
{
    struct MSRCFGMD_KvmVer *kernver; // used as ID
    void *start_va;                  // virtual address of this piece of memory
    ulong start_pa;                  // physical address  of this piece of memory

    // Both pointing to tail of current instance
    struct MSRCFGMD_ImageSec *vmentry_load;
    struct MSRCFGMD_ImageSec *vmexit_store;
    struct MSRCFGMD_ImageSec *vmexit_load;

    // Original configuration
    u64 orig_guest_ia32_debug_ctrl;
    u64 orig_guest_ia32_perf_global_ctrl;
    u64 orig_guest_ia32_lbr_ctrl;
    u64 orig_host_ia32_perf_global_ctrl;
    u32 orig_vmentry_ctrl;
    u32 orig_vmexit_ctrl;
    u32 orig_pin_ctrl;
    u32 orig_primary_exec_ctrl;

    // MSR-load & MSR-store lists
    u64 orig_vmentry_msrload_addr;
    u64 orig_vmexit_msrload_addr;
    u64 orig_vmexit_msrstore_addr;
    u32 orig_vmentry_msrload_cnt;
    u32 orig_vmexit_msrload_cnt;
    u32 orig_vmexit_msrstore_cnt;

    struct LBRRcd_DumpBufMgr *LBRRcd_DumpMgr; // memory mapping to userland
    bool MDinuse;                             // This *MSRCFGMD_ModuVer* entry is used?
    bool mmapped;                             // Remapped to userland?

    // ImageSec[] contents
    struct MSRCFGMD_ImageSec image_secs[1] __aligned(64);
};

/**----------------------------------------------------------------------------
 * @brief Manager for MSRCFGMD_ModuVer.
 * MSRCFGMD_Manager <---1:n--> MSRCFGMD_ModuVer
 */
struct MSRCFGMD_Manager
{
    void *start_va; // virtual address
    ulong start_pa; // physical address
    ulong buf_size; // buffer size
    int pg_order;   // size in order of page-size

    int nr_ent_total; // Total number of entries
    int nr_ent_inuse; // Used entries
    struct MSRCFGMD_ModuVer *MDArr[1] __aligned(16);
};
extern struct MSRCFGMD_Manager *MSRCFGMDMgr;

/**----------------------------------------------------------------------------
 * The sub-structure embedded into kvm_vcpu.
 */
struct MSRCFGMD_KvmVer
{
    struct MSRCFGMD_ModuVer *moduver; // Entry for managing recording buffer;
    bool target, monitored;
    u32 entry_msrload_cnt;
    u32 exit_msrload_cnt;
    u32 exit_msrstore_cnt;
    u64 entry_msrload_pa;
    u64 exit_msrload_pa;
    u64 exit_msrstore_pa;
    void *vcpu;
};

/**-----------------------------------------------------------------------------
 * @brief define vmcs_read() and vmcs_write() functions
 */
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

register unsigned long current_stack_pointer asm(_ASM_SP);
#define ASM_CALL_CONSTRAINT "+r"(current_stack_pointer)
static __always_inline unsigned long __vmcs_readl(unsigned long field)
{
    unsigned long value;
    asm volatile("\tvmread %2, %1\n\t" : ASM_CALL_CONSTRAINT, "=r"(value) : "r"(field));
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

static __always_inline void vmcs_write16(unsigned long field, u16 value)
{
    __vmcs_writel(field, value);
}

/**----------------------------------------------------------------------------
 * Functions exported for external using.
 */
int vmcscfg__create_manager(void);
void vmcscfg_destroy_manager(void);
struct MSRCFGMD_ModuVer *vmcscfg__mdbuf_allocate(void);
void vmcscfg__mdbuf_release(struct MSRCFGMD_ModuVer *MD);
void msrcfg_loadstoremsr_init_legacy(struct MSRCFGMD_ModuVer *MD);
void msrcfg_loadstoremsr_init_newgen(struct MSRCFGMD_ModuVer *MD);

bool lbrstack_create__dumpping_buffer(struct MSRCFGMD_ModuVer *MD);
void lbrstack_destroy_dumpping_buffer(struct MSRCFGMD_ModuVer *MD);

bool kvmvcfi_misc_init(void);
void kvmcfi_misc_fini(void);

#endif // _LBR_PMU_CFI_H__
