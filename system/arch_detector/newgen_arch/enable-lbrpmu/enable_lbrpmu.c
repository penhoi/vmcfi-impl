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
// #define DEBUGCTLMSR_ENLBR (DEBUGCTLMSR_LBR | DEBUGCTLMSR_FREEZE_LBRS_ON_PMI | DEBUGCTLMSR_FREEZE_PERFMON_ON_PMI)
#define DEBUGCTLMSR_ENLBR (DEBUGCTLMSR_LBR)

/* Branch filtering with IA32_LBR_CTL */
#define ARCH_LBR_CTL_LBREN BIT(0)
#define ARCH_LBR_CTL_OS (0x1ull << 1)
#define ARCH_LBR_CTL_USR (0x1ull << 2)
#define ARCH_LBR_CTL_INDJMP (0x1ull << 18)
#define ARCH_LBR_CTL_INDCAL (0x1ull << 20)
#define ARCH_LBR_CTL_NERRET (0x1ull << 21)
#define ARCH_LBR_CTL_INDFWD (ARCH_LBR_CTL_INDJMP | ARCH_LBR_CTL_INDCAL | ARCH_LBR_CTL_NERRET)
// #define LBRSELMSR_FILTERING (ARCH_LBR_CTL_LBREN | ARCH_LBR_CTL_OS | ARCH_LBR_CTL_INDFWD)
#define LBRSELMSR_FILTERING (ARCH_LBR_CTL_LBREN | ARCH_LBR_CTL_USR | ARCH_LBR_CTL_INDFWD)

// https://perfmon-events.intel.com/index.html?pltfrm=snb.html&evnt=ROB_MISC_EVENTS.LBR_INSERTS
#define PMUEVTSELMSR_ROB_MISC_EVENTS 0xCCUL
#define PMUEVTSELMSR_LBR_INSERTS (0x20UL << 8)
#define PMUEVTSELMSR_USR (1ULL << 16)
#define PMUEVTSELMSR_OS (1ULL << 17)
#define PMUEVTSELMSR_INT (1ULL << 20)
#define PMUEVTSELMSR_EN (1ULL << 22)
// #define PMUEVTSELMSR_ROB_MISC_EVENTS_LBR_INSERTS (PMUEVTSELMSR_ROB_MISC_EVENTS | PMUEVTSELMSR_LBR_INSERTS | \
//                                                   PMUEVTSELMSR_OS | PMUEVTSELMSR_INT | PMUEVTSELMSR_EN)
#define PMUEVTSELMSR_ROB_MISC_EVENTS_LBR_INSERTS (PMUEVTSELMSR_ROB_MISC_EVENTS | PMUEVTSELMSR_LBR_INSERTS | \
                                                  PMUEVTSELMSR_USR | PMUEVTSELMSR_INT | PMUEVTSELMSR_EN)

// Figure 20-26. IA32_PERF_GLOBAL_CTRL MSR in Sandy Bridge Microarchitecture
#define PERFCTRLMSR_ENABLE_PMC0 (1UL << 0)

/* Maximum LBR entries on modern Intel CPUs */
int MAX_LBR_ENTRIES = 32;
int cpu_core_id = -1;

/* Function to read and dump LBR records */
static void dump_lbrpmu_records(void)
{
    int cpu_id = smp_processor_id();
    u64 dbgctl, lbrctl, status, pmc0;

    rdmsrl(MSR_IA32_DEBUGCTLMSR, dbgctl);
    rdmsrl(MSR_CORE_PERF_GLOBAL_STATUS, status);
    rdmsrl(MSR_ARCH_LBR_CTL, lbrctl);
    rdmsrl(MSR_IA32_PMC0, pmc0);
    pr_info("Core %2d: DEBUG_CTL=0x%llx, LBR_CTL=0x%llx, PERF_STATUS=0x%llx, PMC=0x%llx\n",
            cpu_id, dbgctl, lbrctl, status, pmc0);

    for (int i = 0; i < MAX_LBR_ENTRIES; i++)
    {
        /* Read FROM_IP, TO_IP, and INFO MSRs */
        u64 fm_ip, to_ip, info;
        rdmsrl(MSR_ARCH_LBR_FROM_0 + i, fm_ip);
        rdmsrl(MSR_ARCH_LBR_TO_0 + i, to_ip);
        rdmsrl(MSR_ARCH_LBR_INFO_0 + i, info);
        // Stack is drained
        if (fm_ip == 0ull)
            break;

        pr_info("Core %2d: LBR[%2d]: FM_IP=0x%llx, TO_IP=0x%llx, INFO=0x%llx\n",
                cpu_id, i, fm_ip, to_ip, info);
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
    wrmsrl(MSR_CORE_PERF_GLOBAL_OVF_CTRL, PERFCTRLMSR_ENABLE_PMC0);
    // Enable LBR recording
    wrmsrl(MSR_ARCH_LBR_CTL, LBRSELMSR_FILTERING);
    dump_lbrpmu_records();
}

static void stop_lbrpmu_recording(void *info)
{
    int cpu_id = smp_processor_id();
    if (cpu_id != cpu_core_id)
        return;

    dump_lbrpmu_records();

    /* Stop LBR recording */
    wrmsrl(MSR_ARCH_LBR_CTL, 0ull);

    // Disable PMU0
    wrmsrl(MSR_CORE_PERF_GLOBAL_CTRL, 0ull);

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
