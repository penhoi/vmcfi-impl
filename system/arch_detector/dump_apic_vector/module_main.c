#include "apicdef.h"
#include <asm/apic.h>
#include <asm/io.h>
#include <asm/msr.h>
#include <linux/kernel.h>
#include <linux/kvm_host.h>
#include <linux/module.h>

#define MSR_IA32_APIC_BASE 0x1B

static void dump_lvt(void)
{
    uint32_t lvt_timer, lvt_thermal, lvt_perf, lvt_lint0, lvt_lint1, lvt_error;
    u64 APIC_BASE_ADDRESS, msr_val;
    void *vapic_page;

    // Map virtual-APIC memory page
    rdmsrl(MSR_IA32_APIC_BASE, msr_val);
    APIC_BASE_ADDRESS = msr_val & ~0xFFF;
    vapic_page = ioremap(APIC_BASE_ADDRESS, PAGE_SIZE);
    // vapic_page = __va(APIC_BASE_ADDRESS);
    if (!vapic_page)
    {
        pr_err("Failed to map virtual APIC page\n");
        return;
    }
    else
    {
        pr_info("MSR_IA32_APIC_BASE = %llx\n", msr_val);
        pr_info("APIC_BASE_ADDRESS=%llx; APIC page mapped at: 0x%llx\n", APIC_BASE_ADDRESS, (u64)vapic_page);
    }

    // Read LVT registers
    if (msr_val & 0x400) // local APIC is enabled in x2APIC mode
    {
        rdmsrl(APIC_MSR_LVT_TIMER, lvt_timer);
        rdmsrl(APIC_MSR_LVT_THERMAL, lvt_thermal);
        rdmsrl(APIC_MSR_LVT_PMC, lvt_perf);
        rdmsrl(APIC_MSR_LVT_LINT0, lvt_lint0);
        rdmsrl(APIC_MSR_LVT_LINT1, lvt_lint1);
        rdmsrl(APIC_MSR_LVT_ERROR, lvt_error);
    }
    else
    {
        lvt_timer = readl(vapic_page + APIC_MMIO_LVT_TIMER);
        lvt_thermal = readl(vapic_page + APIC_MMIO_LVT_THERMAL);
        lvt_perf = readl(vapic_page + APIC_MMIO_LVT_PMC);
        lvt_lint0 = readl(vapic_page + APIC_MMIO_LVT_LINT0);
        lvt_lint1 = readl(vapic_page + APIC_MMIO_LVT_LINT1);
        lvt_error = readl(vapic_page + APIC_MMIO_LVT_ERROR);
    }

    // Dump LVT entries
    pr_info("Local Vector Table (LVT) Entries:\n");
    pr_info("LVT Timer:    0x%08x\n", lvt_timer);
    pr_info("LVT Thermal:  0x%08x\n", lvt_thermal);
    pr_info("LVT PerfMon:  0x%08x\n", lvt_perf);
    pr_info("LVT LINT0:    0x%08x\n", lvt_lint0);
    pr_info("LVT LINT1:    0x%08x\n", lvt_lint1);
    pr_info("LVT Error:    0x%08x\n", lvt_error);

    // Unmap virtual-APIC page
    iounmap(vapic_page);
}

static int __init lvt_dump_init(void)
{
    pr_info("Loading LVT Dump Module\n");

    dump_lvt();
    return 0;
}

static void __exit lvt_dump_exit(void)
{
    pr_info("Unloading LVT Dump Module\n");
}

module_init(lvt_dump_init);
module_exit(lvt_dump_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("YUAN");
MODULE_DESCRIPTION("Dump Local Vector Table from virtual-APIC");