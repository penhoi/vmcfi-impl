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
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/nodemask.h>
#include <linux/sched.h>
#include <linux/syscore_ops.h>
#include <linux/uaccess.h>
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
// LBR_SELECT = 0001 1110 1100b
#define LBR_SELECT 0x1ec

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

void readLBRStack(void)
{
    unsigned int top, idx, cpuid, i;
    u64 status, fm, to;

    rdmsrl(MSR_IA32_PERF_GLOBAL_STATUS, status);
    if (status) {
        pr_info("MSR_IA32_PERF_GLOBAL_STATUS = %llx\n", status, to);
        wrmsrl(MSR_IA32_PERF_GLOBAL_OVF_CTRL, 0);
    }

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
}

static int probe_ptcheck_ent(struct kretprobe_instance* ri, struct pt_regs* regs)
{
    pr_info("%s\n", "probe_ptcheck_ent");
    wrmsrl(MSR_IA32_DEBUGCTL, 0x1);
    wrmsrl(MSR_LBR_SELECT, LBR_SELECT);

    return 0;
}

static int probe_ptcheck_ret(struct kretprobe_instance* ri, struct pt_regs* regs)
{
    int retval;
    wrmsrl(MSR_IA32_DEBUGCTL, 0x0);
    readLBRStack();
    pr_info("%s\n", "probe_ptcheck_ret");
    return 0;
}

static struct kretprobe guest_ptcheck_kprobe = {
    .kp = {
        .symbol_name = "__vmx_vcpu_run",
    },
    .handler = probe_ptcheck_ret,
    .entry_handler = probe_ptcheck_ent,
    .maxactive = -1
};

static int probe_pt_init(void)
{
    /* Trace pt_can_write_msr */
    int err = register_kretprobe(&guest_ptcheck_kprobe);
    if (err < 0)
        pr_err("registering guest_ptcheck_kprobe kprobe failed: %d\n", err);

    unsigned long fty_pt;

    fty_pt = kallsyms_lookup_name("__vmx_vcpu_run");
    if (fty_pt == 0UL) {
        pr_info("Failed to find %s\n", "vmx_vmexit");
    } else {
        unsigned char* pcode = (unsigned char*)fty_pt;
        // unsigned long rip;
        // int offset;
        // unsigned long ptmode_addr;

        pr_info("fty_pt: @%lx\n", fty_pt);
        print_hex_dump_bytes("", DUMP_PREFIX_ADDRESS, pcode, 64);

        // if (pcode[0] == 0xe8 && pcode[5] == 0x83) {
        //     rip = fty_pt + 0xcul;
        //     offset = *(int*)(fty_pt + 0x7ul);

        //     pr_info("rip+offset: %lx + %x\n", rip, offset);
        //     if (offset < 0)
        //         ptmode_addr = rip - abs(offset);
        //     else
        //         ptmode_addr = rip + offset;
        //     pr_info("%s @%lx = %d\n", "pt_mode", ptmode_addr, *(int*)ptmode_addr);

        //     print_hex_dump_bytes("", DUMP_PREFIX_ADDRESS, (void*)ptmode_addr, 32);
        // }
    }

    pr_info("%s\n", "loaded");
    return 0;
}

static void probe_pt_exit(void)
{
    unregister_kretprobe(&guest_ptcheck_kprobe);
    pr_info("exited\n");
}

module_init(probe_pt_init);
module_exit(probe_pt_exit);
MODULE_LICENSE("Dual BSD/GPL");
MODULE_AUTHOR("Andi Kleen");
