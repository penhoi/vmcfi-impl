#ifndef _LBR_PMU_CFI_H__
#define _LBR_PMU_CFI_H__

#include "xringdef.h"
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

struct vmx_msrs_orig;
struct vmx_msrs;

// Manager for recording buffer; Each buffer is associated with one instance;
// The tail of an instance is also used for MSR_ENTER_LOAD & MSR_EXIT_STORE.
struct vmxmsr_config_ent
{
    void *vmx_cfi; // used as ID

    void *start_va;
    ulong start_pa;

    // Both pointing to tail of current instance
    // See vmxmsr_config_buffer__create() & _vmxmsr_config_buffer__init()
    struct vmx_msrs *this_entry_load_guest;
    struct vmx_msrs *this_exit_store_guest;

    void *LBRRcd_mmapping_buffer;
    ulong LBRRcd_mmapping_order;
    bool occupied; // This entry is used?
    bool mapped;   // LBRRcd_mmapping_buffer is mapped to userland?
    struct vmx_msr_entry *pmc_msr;
    ulong pmc_val;
};

struct vmxmsr_config_all
{
    void *start_va;
    ulong start_pa;
    ulong buf_size;
    uint pg_order;
    // manage vmxmsr_config_ent entries
    uint nr_ent_total;
    atomic_t nr_ent_used;
    struct vmxmsr_config_ent ents[];
};
extern struct vmxmsr_config_all *vmxmsr_cfgs;

bool extra_misc_init(void);
void extra_misc_fini(void);
int count_exist_vcpu(void);

#endif // _LBR_PMU_CFI_H__
