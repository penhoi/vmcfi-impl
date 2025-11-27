#include "msr-index.h"
#include <asm/msr.h>
#include <asm/nmi.h>
#include <asm/processor.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>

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
// #define DEBUGCTLMSR_ENLBR (DEBUGCTLMSR_LBR | DEBUGCTLMSR_FREEZE_LBRS_ON_PMI | DEBUGCTLMSR_FREEZE_PERFMON_ON_PMI)
#define DEBUGCTLMSR_ENLBR (DEBUGCTLMSR_LBR)

/* The MSR_LBR_SELECT register has the following options:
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
#  * This register is currently set to:
#  * 0x185 = 01,1000,0101 --> capture branches occuring in ring >0;
#  *                          capture near relative calls
#  *                          capture near indirect calls
#  *                          capture near returns
#  *                          capture near indirect jumps
#  */
// LBR_CFI_SELECT = 0001 1000 1110b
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
// #define LBRSELMSR_FILTERING (LBRSELMSR_NO_CPL3 | LBRSELMSR_NO_JCC | LBRSELMSR_NO_NEAR_REL_CALL | \
//                              LBRSELMSR_NO_NEAR_RET | LBRSELMSR_NO_NEAR_REL_JMP | LBRSELMSR_NO_FAR_BRANCH)
#define LBRSELMSR_FILTERING (LBRSELMSR_NO_JCC | LBRSELMSR_NO_NEAR_REL_CALL | \
                             LBRSELMSR_NO_NEAR_REL_JMP | LBRSELMSR_NO_FAR_BRANCH)

// Figure 20-26. IA32_PERF_GLOBAL_CTRL MSR in Sandy Bridge Microarchitecture
#define PERFCTRLMSR_ENABLE_PMC0 (1UL << 0)

/* Maximum LBR entries on modern Intel CPUs */
int MAX_LBR_ENTRIES =32;
int cpu_core_id = -1;

/* Function to read and dump LBR records */
static void dump_lbr_records(void)
{
    int cpu_id = smp_processor_id();
    u64 dbgctl, lbrctl, status, lbrtos;

    rdmsrl(MSR_IA32_DEBUGCTLMSR, dbgctl);
    rdmsrl(MSR_CORE_PERF_GLOBAL_STATUS, status);
    rdmsrl(MSR_LBR_SELECT, lbrctl);
    rdmsrl(MSR_LBR_TOS, lbrtos);
    pr_info("Core %2d: DEBUG_CTL=0x%llx, LBR_CTL=0x%llx, PERF_STATUS=0x%llx, TOS=0x%llx\n",
            cpu_id, dbgctl, lbrctl, status, lbrtos);

    int tos = lbrtos & 0xff;
    for (int i = 0; i < MAX_LBR_ENTRIES; i++)
    {
        /* Read FROM_IP, TO_IP, and INFO MSRs */
        int tick = (tos + i) % MAX_LBR_ENTRIES;
        u64 fm_ip, to_ip;

        rdmsrl(MSR_LBR_NHM_FROM + tick, fm_ip);
        rdmsrl(MSR_LBR_NHM_TO + tick, to_ip);

        pr_info("Core %2d: LBR[%2d]: FM_IP=0x%llx, TO_IP=0x%llx\n",
                cpu_id, tick, fm_ip, to_ip);
    }
}

static void start_lbr_recording(void *info)
{
    int cpu_id = smp_processor_id();
    if (cpu_id != cpu_core_id)
        return;

    // recording userland transfers
    wrmsrl(MSR_LBR_SELECT, LBRSELMSR_FILTERING);
    /* Write the updated value back to the MSR_IA32_DEBUGCTLMSR MSR */
    wrmsrl(MSR_IA32_DEBUGCTLMSR, DEBUGCTLMSR_ENLBR);

    dump_lbr_records();
}

static void stop_lbr_recording(void *info)
{
    int cpu_id = smp_processor_id();
    if (cpu_id != cpu_core_id)
        return;

    dump_lbr_records();

    /* Write the updated value back to the MSR_IA32_DEBUGCTLMSR MSR */
    wrmsrl(MSR_IA32_DEBUGCTLMSR, 0ULL);

    // Disable PMU0
    wrmsrl(MSR_CORE_PERF_GLOBAL_CTRL, 0ULL);

    pr_info("Core %2d: LBR recording disabled.\n", cpu_id);
}

static int __init module_main_init(void)
{
    cpu_core_id = smp_processor_id();
    pr_info("module_main_init in Core %2d\n", cpu_core_id);
    // Call my_function on all other CPUs
    // smp_call_function(start_lbr_recording, NULL, 0);
    on_each_cpu(start_lbr_recording, NULL, 0);
    return 0;
}

static void __exit module_main_exit(void)
{
    // Call my_function on all other CPUs
    // smp_call_function(stop_lbr_recording, NULL, 0);
    on_each_cpu(stop_lbr_recording, NULL, 0);
    msleep(1000);
}

module_init(module_main_init);
module_exit(module_main_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("YUAN");

MODULE_DESCRIPTION("A kernel module to enable LBR recording and dump LBR records");
