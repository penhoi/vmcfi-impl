// #include "/home/yph/Projects/giants/linux-kernel/linux-5.12.10/linux-5.12.10.orig/arch/x86/kvm/vmx/vmcs.h"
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
// LBR_SELECT = 0001 1110 1110b
#define LBR_SELECT 0x1ee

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

static __always_inline u64 vmcs_read64(unsigned long field)
{
    unsigned long value;

    asm volatile("\tvmread %2, %1\n\t"
                 : ASM_CALL_CONSTRAINT, "=r"(value)
                 : "r"(field));
    return value;
}

#define vmx_asm2(insn, op1, op2, error_args...) \
    do {                                        \
        asm volatile("\tvmwrite %1, %0\n\t"     \
                     :                          \
                     : op1, op2);               \
        return;                                 \
    } while (0)

static __always_inline void vmcs_write64(unsigned long field, u64 value)
{
    vmx_asm2(vmwrite, "r"(field), "rm"(value), field, value);
}

static int __read_mostly dump_timer = 100;
module_param(dump_timer, int, S_IRUGO);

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
    for (i = 0; i < 16; i++, top++) {
        idx = top % 16;
        rdmsrl(MSR_LASTBRANCH_0_FROM_IP + idx, fm);
        rdmsrl(MSR_LASTBRANCH_0_TO_IP + idx, to);
        pr_info("%llx -> %llx\n", fm, to);
    }

    if (status) {
        wrmsrl(MSR_IA32_PERF_GLOBAL_OVF_CTRL, 0);
    }
    if (!ctrl) {
        wrmsrl(MSR_IA32_DEBUGCTL, 0x1);
    }
}

struct vmcs_config {
    int size;
    int order;
    u32 basic_cap;
    u32 revision_id;
    u32 pin_based_exec_ctrl;
    u32 cpu_based_exec_ctrl;
    u32 cpu_based_2nd_exec_ctrl;
    u32 vmexit_ctrl;
    u32 vmentry_ctrl;
} * vmcsconf_ptr;

void dump_vmcsconfig(void)
{
    if (vmcsconf_ptr == NULL)
        return;
    pr_info("vmcs_config: vmentry_ctrl = 0x%08x, vmexit_ctrl = 0x%08x\n",
        vmcsconf_ptr->vmentry_ctrl, vmcsconf_ptr->vmexit_ctrl);
}

// struct vcpu_vmx {
//     struct kvm_vcpu vcpu;
//     /**more**/
//     struct loaded_vmcs vmcs01;
//     struct loaded_vmcs* loaded_vmcs;
//     /**more**/
// };

// struct loaded_vmcs {
//     struct vmcs* vmcs;
//     struct vmcs* shadow_vmcs;
//     int cpu;
//     bool launched;
//     /**more**/
// };
struct vmcs_host_state {
    unsigned long cr3; /* May not match real cr3 */
    unsigned long cr4; /* May not match real cr4 */
    unsigned long gs_base;
    unsigned long fs_base;
    unsigned long rsp;

    u16 fs_sel, gs_sel, ldt_sel;
    u16 ds_sel, es_sel;
};

struct vmcs_controls_shadow {
    u32 vm_entry;
    u32 vm_exit;
    u32 pin;
    u32 exec;
    u32 secondary_exec;
};

struct loaded_vmcs {
    struct vmcs* vmcs;
    struct vmcs* shadow_vmcs;
    int cpu;
    bool launched;
    bool nmi_known_unmasked;
    bool hv_timer_soft_disabled;
    /* Support for vnmi-less CPUs */
    int soft_vnmi_blocked;
    ktime_t entry_time;
    s64 vnmi_blocked_time;
    unsigned long* msr_bitmap;
    struct list_head loaded_vmcss_on_cpu_link;
    struct vmcs_host_state host_state;
    struct vmcs_controls_shadow controls_shadow;
};

struct psudo_ldvmcs {
    void* vmcs;
    void* shadow_vmcs;
    int cpu;
    bool launched;
    bool nmi_known_unmasked;
    bool hv_timer_soft_disabled;
    /* Support for vnmi-less CPUs */
    int soft_vnmi_blocked;
    ktime_t entry_time;
    s64 vnmi_blocked_time;
    unsigned long* msr_bitmap;
    struct list_head loaded_vmcss_on_cpu_link;
    struct vmcs_host_state host_state;
    struct vmcs_controls_shadow controls_shadow;
};

struct psudo_ldvmcs* retrieve_vmcs_ptr(u64 arg0, u64 arg2)
{
    /**
     * reloaded_VMCS: clear and re-launch vmcs.
     * How too find VMCS: __vmx_vcpu_run(vmx, &vcpu->arch.regs, vmx->loaded_vmcs->launched);
     */
    struct psudo_ldvmcs* sudoldcs;
    u64 offt, ldcs, *ptr;
    bool bfind;

    bfind = 0;
    ptr = (u64*)(arg0 + sizeof(struct kvm_vcpu));
    for (offt = 0; offt < 0x600; offt += 8, ptr++) {
        ldcs = *ptr;
        if ((ldcs > arg0) && (ldcs < (u64)ptr)) {
            pr_info("ptr = 0x%016llx, ldcs = 0x%016llx", ptr, ldcs);
            sudoldcs = (struct psudo_ldvmcs*)ldcs;
            if (sudoldcs->launched == arg2) {
                bfind = 1;
                break;
            }
        }
    }
    if (bfind)
        return sudoldcs;
    else
        return NULL;
}

typedef void (*fty_vv)(void);
fty_vv dumpvmcs_ptr = NULL;
bool* dumpflag_ptr = NULL;

// void loaded_vmcs_clear(struct loaded_vmcs *loaded_vmcs)
static int probe_vcpurun_ent(struct kretprobe_instance* ri, struct pt_regs* regs)
{
    static int reloaded_VMCS = 0;
    if (reloaded_VMCS == 0) {
        struct psudo_ldvmcs* sldvs;
        u64 arg0, arg1, arg2;

        arg0 = regs_get_kernel_argument(regs, 0);
        arg2 = regs_get_kernel_argument(regs, 2);
        // pr_info("Arg0 = 0x%016llx, Arg2 = 0x%016llx", regs->di, regs->bx);
        pr_info("Arg0 = 0x%016llx, Arg2 = 0x%016llx", arg0, arg2);

        sldvs = retrieve_vmcs_ptr(arg0, arg2);
        if (sldvs != 0) {
            pr_info("vmcs = 0x%016llx, shadow_vmcs = 0x%016llx", sldvs->vmcs, sldvs->shadow_vmcs);

            struct vmcs_controls_shadow* shadow = &sldvs->controls_shadow;
            pr_info("vmcs_controls_shadow: vmentry_ctrl = 0x%08x, vmexit_ctrl = 0x%08x\n",
                shadow->vm_entry, shadow->vm_exit);

            // *dumpflag_ptr = 1;
            // sldvs->launched = 0;
            // vmcs_clear(sldvs->vmcs);
            // dumpvmcs_ptr();
            // vmcs_load(sldvs->vmcs);
            // *dumpflag_ptr = 0;
            // regs->bx = 0;
        }

        vmcs_write64(GUEST_IA32_DEBUGCTL, 0x1);

        dump_vmcsconfig();

        reloaded_VMCS++;
    }

    static int tick = 0;
    u64 val, sel;

    rdmsrl(MSR_LBR_SELECT, sel);
    if ((tick > dump_timer) && (tick < dump_timer + 4)) {
        val = vmcs_read64(GUEST_IA32_DEBUGCTL);

        pr_info("GUEST_IA32_DEBUGCTL = 0x%016llx, MSR_LBR_SELECT = 0x%016llx\n", val, sel);
        dump_LBRStack();

        *dumpflag_ptr = 1;
        dumpvmcs_ptr();
        *dumpflag_ptr = 0;
    }

    if (sel != LBR_SELECT)
        wrmsrl(MSR_LBR_SELECT, LBR_SELECT);

    tick++;
    return 0;
}

static int probe_vcpurun_ret(struct kretprobe_instance* ri, struct pt_regs* regs)
{
    return 0;
}

static struct kretprobe guest_vcpurun_kprobe = {
    .kp = {
        .symbol_name = "__vmx_vcpu_run",
    },
    .handler = probe_vcpurun_ret,
    .entry_handler = probe_vcpurun_ent,
    .maxactive = -1
};

static int probe_vcpurest_ent(struct kretprobe_instance* ri, struct pt_regs* regs)
{
    u64 val = vmcs_read64(GUEST_IA32_DEBUGCTL);
    pr_info("%s: GUEST_IA32_DEBUGCTL = 0x%016llx\n", __FUNCTION__, val);
    return 0;
}

static int probe_vcpurest_ret(struct kretprobe_instance* ri, struct pt_regs* regs)
{
    vmcs_write64(GUEST_IA32_DEBUGCTL, 0x1);
    pr_info("%s: GUEST_IA32_DEBUGCTL -> 0x1\n", __FUNCTION__);

    return 0;
}

static struct kretprobe guest_vcpurest_kprobe = {
    .kp = {
        .symbol_name = "kvm_vcpu_reset",
    },
    .handler = probe_vcpurest_ret,
    .entry_handler = probe_vcpurest_ent,
    .maxactive = -1
};

// void vmx_vcpu_reset(struct kvm_vcpu* vcpu, bool init_event)

// probe_pt_init runs as expected
int flag_vcpurun_hooked = 0;
int flag_vcpures_hooked = 0;

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 7, 0)
#define KPROBE_LOOKUP 1
#include <linux/kprobes.h>
static struct kprobe kp = {
    .symbol_name = "kallsyms_lookup_name"
};
#endif

static int probe_pt_init(void)
{
#ifdef KPROBE_LOOKUP
    typedef unsigned long (*kallsyms_lookup_name_t)(const char* name);
    kallsyms_lookup_name_t kallsyms_lookup_name;
    register_kprobe(&kp);
    kallsyms_lookup_name = (kallsyms_lookup_name_t)kp.addr;
    unregister_kprobe(&kp);
#endif

    unsigned long symaddr;
    int err;

    pr_info("%s %s\n", "loaded", __FUNCTION__);

    symaddr = kallsyms_lookup_name("dump_vmcs");
    if (symaddr == 0UL) {
        pr_info("Failed to find %s\n", "dump_vmcs");
    } else {
        dumpvmcs_ptr = (fty_vv)symaddr;
    }

    // set kvm_intel.dump_invalid_vmcs=1 to dump internal KVM state
    symaddr = kallsyms_lookup_name("dump_invalid_vmcs");
    if (symaddr == 0UL) {
        pr_info("Failed to find %s\n", "dump_invalid_vmcs");
    } else {
        dumpflag_ptr = (bool*)symaddr;
    }

    // set kvm_intel.dump_invalid_vmcs=1 to dump internal KVM state
    symaddr = kallsyms_lookup_name("vmcs_config");
    if (symaddr == 0UL) {
        pr_info("Failed to find %s\n", "vmcs_config");
    } else {
        vmcsconf_ptr = (struct vmcs_config*)symaddr;
    }



    err = register_kretprobe(&guest_vcpurest_kprobe);
    if (err < 0) {
        pr_err("registering guest_vcpurest_kprobe kprobe failed: %d\n", err);
    } else {
        flag_vcpures_hooked = 1;
    }

    /* Trace pt_can_write_msr */
    err = register_kretprobe(&guest_vcpurun_kprobe);
    if (err < 0) {
        pr_err("registering guest_ptcheck_kprobe kprobe failed: %d\n", err);
    } else {
        flag_vcpurun_hooked = 1;
    }
    
    return 0;
}

static void probe_pt_exit(void)
{
    if (flag_vcpurun_hooked)
        unregister_kretprobe(&guest_vcpurun_kprobe);

    if (flag_vcpures_hooked)
        unregister_kretprobe(&guest_vcpurest_kprobe);

    pr_info("%s %s\n", "exited", __FUNCTION__);
}

module_init(probe_pt_init);
module_exit(probe_pt_exit);
MODULE_LICENSE("Dual BSD/GPL");
MODULE_AUTHOR("Andi Kleen");
