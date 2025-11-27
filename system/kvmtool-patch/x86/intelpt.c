#include "kvm/kvm-cpu.h"
#include "kvm/kvm.h"
#include "kvm/symbol.h"
#include "kvm/util.h"

#include <asm/apicdef.h>
#include <cpuid.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/err.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define BIT(x) (1U << (x))
#define BIT_ULL(nr) (1ULL << (nr))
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
#define MSR_LASTBRANCH_0_FROM_IP 0x680
#define MSR_LASTBRANCH_0_TO_IP 0x6C0
#define MSR_IA32_DEBUGCTL 0x1d9
#define MSR_LBR_TOS 0x1c9
#define MSR_LBR_SELECT 0x1c8
#define MSR_CORE_PERF_GLOBAL_STATUS 0x38e
#define MSR_CORE_PERF_GLOBAL_CTRL 0x38f
#define MSR_CORE_PERF_GLOBAL_OVF_CTRL 0x390
#define MSR_IA32_PMC0 0x4c1
#define MSR_IA32_PERFEVTSEL0 0x186

/****************************************************Intel PT
 * buffer****************************************/
// |----topa0 ---------- | //aligned to page boundary
// |   entry 1 -> buf0,0 |
// |   entry 2 -> buf0,1 |
// |    end    -> topa0  |
// |----topa1 --------|
// |   entry 1 -> buf1,0 |
// |   entry 2 -> buf1,1 |
// |    end    -> topa1  |

// |-----buf0,0  -aligned| //aligned to 16M boundary
// |-----buf0,1  -aligned|
// |-----buf1,0  -aligned|
// |-----buf1,1  -aligned|

#define PTBUFFER_GPA_START (PAGE_SIZE * PAGE_SIZE * 0x100) // 4G
#define PTBUFFER_PAGES_ODR 4
#define PAGE_SHIFT 12
#define RTIT_ADDR_RANGE 4

struct intelpt_buf {
    u64 topa_hva, buf0_hva, buf1_hva;
    u64 topa_gha, buf0_gha, buf1_gha;
};

/**********for each vcpu*************/
struct intelpt_cfg {
    u64 ctl;
    u64 status;
    u64 output_base;
    u64 output_mask;
    u64 cr3_match;
    u64 addr_a[RTIT_ADDR_RANGE];
    u64 addr_b[RTIT_ADDR_RANGE];
    struct intelpt_buf buf;
};

/**********for each VM*************/
struct intelpt_buf_mgr {
    // gpa_start is aligned to 16M
    u64 hva_start, gpa_start;
    u64 size_total;
    int nr_bufs, buf_order;
    struct intelpt_cfg cfgs[];
};

static int
kvm_alloc_ptbuffer(struct kvm* vm, u64 page_order)
{
    int nr_vcpu = vm->nrcpus;
    u64 abuff_size = 0x1UL << (page_order + PAGE_SHIFT);
    u64 total_size = (abuff_size * 2 + PAGE_SIZE) * nr_vcpu;

    // mmap (NULL, alloc_size, xxx)
    void* start_va = mmap(NULL, total_size, PROT_READ | PROT_WRITE,
        MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    if (start_va == MAP_FAILED)
        return 1;

    u64 hva_start = (u64)start_va;

    // set user region
    u64 gha_start = PTBUFFER_GPA_START - PAGE_SIZE * nr_vcpu;
    kvm__register_ram(vm, gha_start, total_size, start_va);

    //
    u64 mgr_size = sizeof(struct intelpt_buf_mgr)
        + sizeof(struct intelpt_cfg) * nr_vcpu;
    struct intelpt_buf_mgr* mgr = (struct intelpt_buf_mgr*)malloc(mgr_size);
    mgr->hva_start = hva_start;
    mgr->gpa_start = gha_start;
    mgr->size_total = total_size;
    mgr->nr_bufs = nr_vcpu;
    mgr->buf_order = page_order;

    // setup buffers
    struct intelpt_cfg* ptcfgs = mgr->cfgs;
    u64 topa_hva = hva_start;
    u64 buff_hva = hva_start + PAGE_SIZE * nr_vcpu;
    u64 topa_gha = gha_start;
    u64 buff_gha = gha_start + PAGE_SIZE * nr_vcpu;
    for (int i = 0; i < nr_vcpu; i++, ptcfgs++) {
        struct intelpt_buf* ptbuf = &ptcfgs->buf;

        ptbuf->topa_hva = topa_hva;
        ptbuf->buf0_hva = buff_hva + abuff_size * 0;
        ptbuf->buf1_hva = buff_hva + abuff_size * 1;
        topa_hva += PAGE_SIZE;
        buff_hva += abuff_size * 2;

        ptbuf->topa_gha = topa_gha;
        ptbuf->buf0_gha = buff_gha + abuff_size * 0;
        ptbuf->buf1_gha = buff_gha + abuff_size * 1;
        topa_gha += PAGE_SIZE;
        buff_gha += abuff_size * 2;

        vm->cpus[i]->intelpt_cfg = ptcfgs;
    }

    vm->ptbuf_mgr = mgr;

    return 0;
}

static void
kvm_free_ptbuffer(struct kvm* vm)
{
    int nr_vcpu = vm->nrcpus;
    for (int i = 0; i < nr_vcpu; i++)
        vm->cpus[i]->intelpt_cfg = NULL;

    struct intelpt_buf_mgr* mgr = vm->ptbuf_mgr;
    void* ptbuf_va = (void*)mgr->hva_start;
    u64 ptbuf_size = mgr->size_total;

    munmap(ptbuf_va, ptbuf_size);
    kvm__destroy_mem(vm, mgr->gpa_start, mgr->size_total,
        (void*)mgr->hva_start);

    free(vm->ptbuf_mgr);
    vm->ptbuf_mgr = NULL;
}

/****************************************************Intel PT
 * MSRs****************************************/
int PT_GUEST_TRACEEN = 1;
int PT_GUEST_KERNEL = 1;
int PT_GUEST_USER = 1;
int PT_GUEST_TOPA = 1;
int PT_GUEST_DisRETC = 1;
int PT_GUEST_BRANCH_EN = 1;

#define KVM_MSR_ENTRY(_index, _data) \
    (struct kvm_msr_entry) { .index = _index, .data = _data }

static int
kvmcpu_ptmsrs_cfg(struct intelpt_cfg* cfg)
{
    static u64 val = 0; // control register value
    if (val != 0) // calculated ?
        return val;

    val &= ~(TSC_EN | CTL_OS | CTL_USER | CR3_FILTER | DIS_RETC | TO_PA
        | CYC_EN | TRACE_EN | BRANCH_EN | CYC_EN | MTC_EN | MTC_EN
        | MTC_MASK | CYC_MASK | PSB_MASK | ADDR0_MASK | ADDR1_MASK);

    if (PT_GUEST_TRACEEN)
        val |= TRACE_EN;
    if (PT_GUEST_KERNEL)
        val |= CTL_OS;
    if (PT_GUEST_USER)
        val |= CTL_USER;

    if (PT_GUEST_TOPA)
        val |= TO_PA;
    if (PT_GUEST_DisRETC)
        val |= DIS_RETC;

    if (PT_GUEST_BRANCH_EN)
        val |= BRANCH_EN;

    cfg->ctl = val;
    cfg->status = 0ULL;
    cfg->output_base = cfg->buf.topa_gha;
    cfg->output_mask = 0ULL;
    cfg->cr3_match = 0ULL;

    return 0;
}

static int
kvcpu_ptmsrs_init(struct kvm_cpu* vcpu)
{
    struct intelpt_cfg* ptcfg = (struct intelpt_cfg*)vcpu->intelpt_cfg;
    kvmcpu_ptmsrs_cfg(ptcfg);

    struct intelpt_buf* ptbuf = &ptcfg->buf;
    u64* topa = (u64*)ptbuf->topa_hva;
    topa[0] = ptbuf->buf0_gha | (PTBUFFER_PAGES_ODR << TOPA_SIZE_SHIFT) | TOPA_STOP;
    // topa[1] = ptbuf->buf1_gha | (PTBUFFER_PAGES_ODR << TOPA_SIZE_SHIFT) |
    // TOPA_INT; topa[2] = ptbuf->topa_gha | TOPA_END;
    topa[1] = ptbuf->topa_gha | TOPA_END;

    unsigned long ndx = vcpu->msrs->nmsrs;
    // vcpu->msrs->entries[ndx++] = KVM_MSR_ENTRY(MSR_IA32_RTIT_CTL, ptcfg->ctl);
    // vcpu->msrs->entries[ndx++] = KVM_MSR_ENTRY(MSR_IA32_RTIT_OUTPUT_BASE, ptcfg->output_base);
    // vcpu->msrs->entries[ndx++] = KVM_MSR_ENTRY(MSR_IA32_RTIT_OUTPUT_MASK_PTRS, ptcfg->output_mask);
    // vcpu->msrs->entries[ndx++] = KVM_MSR_ENTRY(MSR_IA32_RTIT_STATUS, ptcfg->status);
    // vcpu->msrs->entries[ndx++] = KVM_MSR_ENTRY(MSR_IA32_DEBUGCTL, 0x1);

    vcpu->msrs->nmsrs = ndx;

    return 0;
}

static void
kvcpu_ptmsrs_fini(struct kvm_cpu* cpu)
{
}

static int
cpuid_check_intelpt(void)
{
    // unsigned a, b, c, d;
    // unsigned a1, b1, c1, d1;

    // cpuid(0, &a, &b, &c, &d);
    // if (a < 0x14)
    // {
    //     pr_info("Not enough CPUID support for PT\n");
    //     return -EIO;
    // }
    // cpuid_count(0x07, 0, &a, &b, &c, &d);
    // if ((b & BIT(25)) == 0)
    // {
    //     pr_info("No PT support\n");
    //     return -EIO;
    // }
    // cpuid_count(0x14, 0, &a, &b, &c, &d);
    // if (!(c & BIT(0)))
    // {
    //     pr_info("No ToPA support\n");
    //     return -EIO;
    // }
    return 0;
}

int IntelPT_guest_setup(struct kvm* vm)
{
    cpuid_check_intelpt();

    kvm_alloc_ptbuffer(vm, PTBUFFER_PAGES_ODR);

    for (int i = 0; i < vm->nrcpus; i++)
        kvcpu_ptmsrs_init(vm->cpus[i]);

    return 0;
}

void IntelPT_guest_teardown(struct kvm* vm)
{
    for (int i = 0; i < vm->nrcpus; i++)
        kvcpu_ptmsrs_fini(vm->cpus[i]);

    kvm_free_ptbuffer(vm);
}

// File handler to /dev/msr
int msr_fd;

enum MSR_CMD {
    RD_CMD = 0,
    WR_CMD = 1,
    NO_CMD = 2,
};

static u64 read_msr(u64 idx)
{
    u64 ret;
    int oft = lseek(msr_fd, idx, SEEK_SET);
    if (oft < 0) {
        perror("Failed to lseek /dev/cpu/0/msr\n");
    }

    size_t n = read(msr_fd, &ret, 8);
    if (n != 8) {
        perror("Unable to read /dev/cpu/0/msr\n");
    }
    return ret;
}

static void write_msr(u64 idx, u64 val)
{
    int oft = lseek(msr_fd, idx, SEEK_SET);
    if (oft < 0) {
        perror("Failed to lseek /dev/cpu/0/msr\n");
    }

    size_t n = write(msr_fd, &val, 8);
    if (n != 8) {
        perror("Unable to read /dev/cpu/0/msr\n");
    }
}

void open_msr_dev(void)
{
    // msr_fd = open("/dev/cpu/0/msr", O_RDWR);
    // if (msr_fd < 0) {
    //     fprintf(stderr, "Unable to open /dev/cpu/0/msr\n");
    //     exit(1);
    // }
}

void close_msr_dev(void)
{
    // close(msr_fd);
}

int enable_LBRPMU(struct kvm_cpu* cpu)
{
    // Enable LBR: MSR_IA32_DEBUGCTL = 0x1
    unsigned long ndx = 0;
    cpu->tmps->entries[ndx++] = KVM_MSR_ENTRY(MSR_IA32_DEBUGCTL, 0x1);
    cpu->tmps->nmsrs = ndx;

    if (ioctl(cpu->vcpu_fd, KVM_SET_MSRS, cpu->tmps) < 0)
        die_perror("KVM_ failed");

    u64 val = read_msr(MSR_LASTBRANCH_0_FROM_IP);
    printf("val is %llx\n", val);

    val = read_msr(MSR_LBR_TOS);
    printf("TOS is %llx\n", val);

    return 0;
}
