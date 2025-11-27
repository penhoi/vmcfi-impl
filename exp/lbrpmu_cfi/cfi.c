#include <asm/msr.h>
#include <asm/processor-flags.h>
#include <asm/processor.h>
#include <linux/cpu.h>
#include <linux/ctype.h>
#include <linux/dcache.h>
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

// LBR related MSRs
#define MSR_IA32_DEBUGCTL 0x1d9
#define MSR_LBR_TOS 0x1c9
#define MSR_LBR_SELECT 0x1c8
#define MSR_LASTBRANCH_0_FROM_IP 0x680
#define MSR_LASTBRANCH_0_TO_IP 0x6C0

/* The LBR_SELECT register has the following options:
#  *
#  * Bit Field     Bit Offset Access Description
#  * CPL_EQ_0      0          R/W    When set, do not capture branches occurring in ring 0
#  * CPL_NEQ_0     1          R/W    When set, do not capture branches occurring in ring >0
#  * JCC           2          R/W    When set, do not capture conditional branches
#  * NEAR_REL_CALL 3          R/W    When set, do not capture near relative calls
#  * NEAR_IND_CALL 4          R/W    When set, do not capture near indirect calls
#  * NEAR_RET      5          R/W    When set, do not capture near returns
#  * NEAR_IND_JMP  6          R/W    When set, do not capture near indirect jumps
#  * NEAR_REL_JMP  7          R/W    When set, do not capture near relative jumps
#  * FAR_BRANCH    8          R/W    When set, do not capture far branches
#  * EN_CALLSTACK  9                 Enable LBR stack to use LIFO filtering to capture
#  *                                 call stack profile
#  * Reserved      63:10             Must be zero
#  *
#  * This is currently set to:
#  * 0x185 = 0110000101   --> capture branches occuring in ring >0;
#  *                          capture near relative calls
#  *                          capture near indirect calls
#  *                          capture near returns
#  *                          capture near indirect jumps
#  */
// LBR_SELECT = 0001 1000 1110b
#define LBR_SELECT 0x18e
#define LBRSTACK_SIZE 32

#define MSR_IA32_PERF_GLOBAL_STATUS 0x38e
#define MSR_IA32_PERF_GLOBAL_OVF_CTRL 0x390
/**
# 38eH IA32_PERF_GLOBAL_STATUS:
# Global Performance Counter Status (RO)
# 0-3     Ovf_PMC0: Overflow status of IA32_PMC0...IA32_PMC3
# 58      BR_Frz: LBRs are frozen due to: 1) IA32_DEBUGCTL.FREEZE_LBR_ON_PMI=1; 2)The LBR stack overflowed

# 390H IA32_PERF_GLOBAL_OVF_CTRL:
# Global Performance Counter Overflow Control (R/W)
# 0-3     Clear_Ovf_PMC0: Set 1 to Clear Ovf_PMC0...Ovf_PMC3 bit.
# 55      Set 1 to Clear Trace_ToPA_PMI bit.

# 390H IA32_PERF_GLOBAL_STATUS_RESET ? Enhancement version of IA32_PERF_GLOBAL_OVF_CTRL?:
# Global Performance Counter Overflow Control (R/W)
# 0-3     Clear_Ovf_PMC0: Set 1 to Clear Ovf_PMC0...Ovf_PMC3 bit.
# 55      Set 1 to Clear Trace_ToPA_PMI bit.
# 58      Set 1 to Clear LBR_Frz bit. **/

#define MSR_IA32_VMX_EXIT_CTLS 0x00000483
#define MSR_IA32_VMX_ENTRY_CTLS 0x00000484

#define GUEST_IA32_DEBUGCTL 0x00002802
#define GUEST_IA32_DEBUGCTL_HIGH 0x00002803

register unsigned long current_stack_pointer asm(_ASM_SP);
#define ASM_CALL_CONSTRAINT "+r"(current_stack_pointer)

#define vmx_asm1(insn, op1, error_args...)            \
    do {                                              \
        asm volatile("\t" __stringify(insn) " %0\n\t" \
                     :                                \
                     : op1);                          \
        return;                                       \
    } while (0)

static inline void vmcs_clear(void* vmcs)
{
    u64 phys_addr = __pa(vmcs);

    vmx_asm1(vmclear, "m"(phys_addr), vmcs, phys_addr);
}

static inline void vmcs_load(void* vmcs)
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

static __always_inline u64 vmcs_read64(unsigned long field)
{
    return __vmcs_readl(field);
}

static __always_inline u32 vmcs_read32(unsigned long field)
{
    return __vmcs_readl(field);
}

#define vmx_asm2(insn, op1, op2, error_args...) \
    do {                                        \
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

#define MAX_NR_LOADSTORE_MSRS 32
#define AUTOLOAD_LBRSTACK_MSRS

#define VM_EXIT_MSR_STORE_ADDR 0x00002006
#define VM_EXIT_MSR_STORE_ADDR_HIGH 0x00002007
#define VM_EXIT_MSR_LOAD_ADDR 0x00002008
#define VM_EXIT_MSR_LOAD_ADDR_HIGH 0x00002009
#define VM_ENTRY_MSR_LOAD_ADDR 0x0000200a
#define VM_ENTRY_MSR_LOAD_ADDR_HIGH 0x0000200b

#define VM_EXIT_MSR_STORE_COUNT 0x0000400e
#define VM_EXIT_MSR_LOAD_COUNT 0x00004010
#define VM_ENTRY_MSR_LOAD_COUNT 0x00004014

struct vmx_msr_entry {
    u32 index;
    u32 reserved;
    u64 value;
} __aligned(16);

struct vmx_msrs {
    unsigned int nr;
    struct vmx_msr_entry val[MAX_NR_LOADSTORE_MSRS];
};

static void dump_LBRStack(void)
{
    unsigned int top, idx, cpuid, i;
    u64 ctrl, status, fm, to;

    rdmsrl(MSR_IA32_DEBUGCTL, ctrl);
    rdmsrl(MSR_IA32_PERF_GLOBAL_STATUS, status);
    pr_info("MSR_IA32_DEBUGCTL = %llx; MSR_IA32_PERF_GLOBAL_STATUS = %llx\n", ctrl, status);

    cpuid = get_cpu();
    rdmsrl(MSR_LBR_TOS, to);
    rdmsrl(MSR_LBR_SELECT, fm);
    pr_info("cpu@%d: MSR_LBR_TOS = %llx, MSR_LBR_SELECT = %llx\n", cpuid, to, fm);

    top = (to & 0xff) + 1; // bottom?
    for (i = 0; i < LBRSTACK_SIZE; i++, top++) {
        idx = top % LBRSTACK_SIZE;
        rdmsrl(MSR_LASTBRANCH_0_FROM_IP + idx, fm);
        rdmsrl(MSR_LASTBRANCH_0_TO_IP + idx, to);
        pr_info("%llx -> %llx\n", fm, to);
    }
    // if (status) {
    //     wrmsrl(MSR_IA32_PERF_GLOBAL_OVF_CTRL, 0);
    // }
}

static void dump_MSRStack(struct vmx_msrs* stack)
{
    unsigned int top, idx, cpuid, i;
    u64 ctrl, status, fm, to;
    struct vmx_msr_entry* m;

    rdmsrl(MSR_IA32_DEBUGCTL, ctrl);
    rdmsrl(MSR_IA32_PERF_GLOBAL_STATUS, status);
    pr_info("MSR_IA32_DEBUGCTL = %llx; MSR_IA32_PERF_GLOBAL_STATUS = %llx\n", ctrl, status);

    cpuid = get_cpu();
    rdmsrl(MSR_LBR_TOS, to);
    rdmsrl(MSR_LBR_SELECT, fm);
    pr_info("cpu@%d: MSR_LBR_TOS = %llx, MSR_LBR_SELECT = %llx\n", cpuid, to, fm);

    top = (to & 0xff) + 1; // bottom?
    for (i = 0; i < LBRSTACK_SIZE; i++, top++) {
        idx = top % LBRSTACK_SIZE;
        m = &stack->val[idx];
        fm = m->value;
        to = m->value;
        // rdmsrl(MSR_LASTBRANCH_0_FROM_IP + idx, fm);
        // rdmsrl(MSR_LASTBRANCH_0_TO_IP + idx, to);
        pr_info("%llx -> %llx\n", fm, to);
    }
}

void lbrpmu_setter(struct vmx_msrs* load_guest)
{
#ifdef AUTOLOAD_LBRSTACK_MSRS
    struct vmx_msr_entry* m = NULL;
    static unsigned int idx = 0;
    unsigned int i;

    m = &load_guest->val[idx];
    if (m->index != MSR_IA32_DEBUGCTL) {
        pr_info("Old VM_EXIT_MSR_LOAD_COUNT is %ud\n", load_guest->nr);
        idx = load_guest->nr;
        m = &load_guest->val[idx];
        m->index = MSR_IA32_DEBUGCTL;
        m->value = 0x1;

        m = &load_guest->val[idx + 1];
        m->index = MSR_LBR_SELECT;
        m->value = LBR_SELECT;
        load_guest->nr++;
        vmcs_write32(VM_ENTRY_MSR_LOAD_COUNT, load_guest->nr);
    }

    struct vmx_msrs* store_guest = (load_guest + 2);
    static long tick = 0;
    // pr_info("%s: store_guest = 0x%016llx\n", __FUNCTION__, (u64)store_guest);
    if (store_guest->nr != LBRSTACK_SIZE) {
        // pr_info("Old VM_EXIT_MSR_STORE_COUNT is %ud\n", store_guest->nr);
        m = store_guest->val;
        for (i = 0; i < LBRSTACK_SIZE; i++, m++) {
            m->index = MSR_LASTBRANCH_0_FROM_IP + i;
            // m->index = MSR_LASTBRANCH_0_TO_IP;
        }
        store_guest->nr = LBRSTACK_SIZE;
        vmcs_write32(VM_EXIT_MSR_STORE_COUNT, store_guest->nr);
        vmcs_write64(VM_EXIT_MSR_STORE_ADDR, __pa(store_guest->val));
        wrmsrl(MSR_LBR_SELECT, LBR_SELECT);
        xxx;

        if (tick % 100 == 0)
            pr_info("updated VM_EXIT_MSR_STORE_COUNT\n");
    }
    if (tick % 100 == 0) {
        u64 addr;
        u32 cnt;
        addr = vmcs_read64(VM_EXIT_MSR_STORE_ADDR);
        cnt = vmcs_read32(VM_EXIT_MSR_STORE_COUNT);
        pr_info("EXIT_MSR_STORE_COUNT 0x@%016llx is %lx\n", addr, cnt);
        pr_info("store_guest va:0x%016llx, pa:0x%016llx\n", (u64)store_guest->val, __pa(store_guest->val));

        addr = vmcs_read64(VM_ENTRY_MSR_LOAD_ADDR);
        cnt = vmcs_read32(VM_ENTRY_MSR_LOAD_COUNT);
        pr_info("ENTRY_MSR_LOAD_COUNT 0x@%016llx is %lx\n", addr, cnt);

        pr_info("load_guest va:0x%016llx, pa:0x%016llx\n", (u64)load_guest->val, __pa(load_guest->val));
    }
    tick++;
#else
    vmcs_write64(GUEST_IA32_DEBUGCTL, 0x1);
    wrmsrl(MSR_LBR_SELECT, LBR_SELECT);
#endif
}

void lbrpmu_getter(struct vmx_msrs* store_guest)
{
    static int tick = 0;
    if (tick % 100 == 0) {
#ifdef AUTOLOAD_LBRSTACK_MSRS
        dump_MSRStack(store_guest);
#else
        dump_LBRStack();
#endif // DEBUG
    }
    tick++;
}

typedef void (*fty_vt)(struct vmx_msrs* msrs);
fty_vt* lbrpmu_setter_ptr;
fty_vt* lbrpmu_getter_ptr;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 7, 0)
#define KPROBE_LOOKUP 1
#include <linux/kprobes.h>
static struct kprobe kp = {
    .symbol_name = "kallsyms_lookup_name"
};
#endif

static int lbrpmu_cfi_init(void)
{
#ifdef KPROBE_LOOKUP
    typedef unsigned long (*kallsyms_lookup_name_t)(const char* name);
    kallsyms_lookup_name_t kallsyms_lookup_name;
    register_kprobe(&kp);
    kallsyms_lookup_name = (kallsyms_lookup_name_t)kp.addr;
    unregister_kprobe(&kp);
#endif
    unsigned long symaddr;

    pr_info("loaded %s\n", __FUNCTION__);

    symaddr = kallsyms_lookup_name("kvm_lbrpmu_setter");
    if (symaddr == 0UL) {
        pr_info("Failed to find %s\n", "lbrpmu_setter");
    } else {
        lbrpmu_setter_ptr = (fty_vt*)symaddr;
        // pr_info("setter: @0x%016llx, #0x%016llx\n",
        //     (u64)symaddr, (u64)*lbrpmu_setter_ptr);
        *lbrpmu_setter_ptr = lbrpmu_setter;
    }

    // set kvm_intel.dump_invalid_vmcs=1 to dump internal KVM state
    symaddr = kallsyms_lookup_name("kvm_lbrpmu_getter");
    if (symaddr == 0UL) {
        pr_info("Failed to find %s\n", "lbrpmu_getter");
    } else {
        lbrpmu_getter_ptr = (fty_vt*)symaddr;
        // pr_info("getter: @0x%016llx, #0x%016llx\n",
        //     (u64)symaddr, (u64)*lbrpmu_getter_ptr);
        *lbrpmu_getter_ptr = lbrpmu_getter;
    }

    return 0;
}

static void lbrpmu_cfi_exit(void)
{
    if (lbrpmu_setter_ptr && *lbrpmu_setter_ptr)
        *lbrpmu_setter_ptr = NULL;

    if (lbrpmu_getter_ptr && *lbrpmu_getter_ptr)
        *lbrpmu_getter_ptr = NULL;

    wrmsrl(MSR_IA32_DEBUGCTL, 0x0);

    pr_info("%s exited\n", __FUNCTION__);
}

module_init(lbrpmu_cfi_init);
module_exit(lbrpmu_cfi_exit);
MODULE_LICENSE("Dual BSD/GPL");
