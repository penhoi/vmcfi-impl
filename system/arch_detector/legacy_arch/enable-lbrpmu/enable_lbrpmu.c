#include "msr-index.h"
#include <asm/msr.h>
#include <asm/nmi.h>
#include <asm/processor.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>

/**----------------------------------------------------------------------------
 * @brief Algorithm to startup LBR recording: for CPUs have architectural MSRs.
 * 1. Get the CPU family and model with CPUID();
 * 2. Configure and enable LBR recording;
 * 3. Dump the LBR recording results.
 ----------------------------------------------------------------------------*/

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
// #define LBRSELMSR_FILTERING (LBRSELMSR_NO_CPL3 | LBRSELMSR_NO_JCC | LBRSELMSR_NO_NEAR_REL_CALL | \
//                              LBRSELMSR_NO_NEAR_RET | LBRSELMSR_NO_NEAR_REL_JMP | LBRSELMSR_NO_FAR_BRANCH)
#define LBRSELMSR_FILTERING (LBRSELMSR_NO_CPL3 | LBRSELMSR_NO_JCC | LBRSELMSR_NO_NEAR_REL_CALL | \
                             LBRSELMSR_NO_NEAR_REL_JMP | LBRSELMSR_NO_FAR_BRANCH)

// https://perfmon-events.intel.com/index.html?pltfrm=snb.html&evnt=ROB_MISC_EVENTS.LBR_INSERTS
#define PMUEVTSELMSR_ROB_MISC_EVENTS 0xCCUL
#define PMUEVTSELMSR_LBR_INSERTS (0x20UL << 8)
#define PMUEVTSELMSR_USR (1ULL << 16)
#define PMUEVTSELMSR_OS (1ULL << 17)
#define PMUEVTSELMSR_INT (1ULL << 20)
#define PMUEVTSELMSR_EN (1ULL << 22)
#define PMUEVTSELMSR_ROB_MISC_EVENTS_LBR_INSERTS (PMUEVTSELMSR_ROB_MISC_EVENTS | PMUEVTSELMSR_LBR_INSERTS | \
                                                  PMUEVTSELMSR_OS | PMUEVTSELMSR_INT | PMUEVTSELMSR_EN)

// Figure 20-26. IA32_PERF_GLOBAL_CTRL MSR in Sandy Bridge Microarchitecture
#define PERFCTRLMSR_ENABLE_PMC0 (1UL << 0)

/* Maximum LBR entries on modern Intel CPUs */
int MAX_LBR_ENTRIES = 32;
int cpu_core_id = -1;

/* Function to read and dump LBR records */
static void dump_lbrpmu_records(void)
{
    int cpu_id = smp_processor_id();
    u64 dbgctl, lbrctl, status, pmc0, lbrtos;

    rdmsrl(MSR_IA32_DEBUGCTLMSR, dbgctl);
    rdmsrl(MSR_CORE_PERF_GLOBAL_STATUS, status);
    rdmsrl(MSR_LBR_SELECT, lbrctl);
    rdmsrl(MSR_IA32_PMC0, pmc0);
    rdmsrl(MSR_LBR_TOS, lbrtos);
    pr_info("Core %2d: DEBUG_CTL=0x%llx, LBR_CTL=0x%llx, PERF_STATUS=0x%llx, PMC=0x%llx, TOS=0x%llx\n",
            cpu_id, dbgctl, lbrctl, status, pmc0, lbrtos);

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

#define MSR_IA32_PERFEVTSEL0 0x186

static void start_lbrpmu_recording(void *info)
{
    int cpu_id = smp_processor_id();
    if (cpu_id != cpu_core_id)
        return;

    // Select ROB_MISC_EVENTS.LBR_INSERTS
    wrmsrl(MSR_IA32_PERFEVTSEL0, PMUEVTSELMSR_ROB_MISC_EVENTS_LBR_INSERTS);
    wrmsrl(MSR_CORE_PERF_GLOBAL_CTRL, PERFCTRLMSR_ENABLE_PMC0);

    // recording userland transfers
    wrmsrl(MSR_LBR_SELECT, LBRSELMSR_FILTERING);
    /* Write the updated value back to the MSR_IA32_DEBUGCTLMSR MSR */
    wrmsrl(MSR_IA32_DEBUGCTLMSR, DEBUGCTLMSR_ENLBR);

    dump_lbrpmu_records();
}

static void stop_lbrpmu_recording(void *info)
{
    int cpu_id = smp_processor_id();
    if (cpu_id != cpu_core_id)
        return;

    dump_lbrpmu_records();

    /* Write the updated value back to the MSR_IA32_DEBUGCTLMSR MSR */
    wrmsrl(MSR_IA32_DEBUGCTLMSR, 0ULL);

    // Disable PMU0
    wrmsrl(MSR_CORE_PERF_GLOBAL_CTRL, 0ULL);

    pr_info("Core %2d: LBRPMU recording disabled.\n", cpu_id);
}

static int __init module_main_init(void)
{
    cpu_core_id = smp_processor_id();
    pr_info("module_main_init in Core %2d\n", cpu_core_id);
    // Call my_function on all other CPUs
    // smp_call_function(start_lbrpmu_recording, NULL, 0);
    on_each_cpu(start_lbrpmu_recording, NULL, 0);
    return 0;
}

static void __exit module_main_exit(void)
{
    // Call my_function on all other CPUs
    // smp_call_function(stop_lbrpmu_recording, NULL, 0);
    on_each_cpu(stop_lbrpmu_recording, NULL, 0);
    msleep(1000);
}

module_init(module_main_init);
module_exit(module_main_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("YUAN");

MODULE_DESCRIPTION("A kernel module to enable LBRPMU recording and dump LBR records");
