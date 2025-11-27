#ifndef KVM__KVM_CPU_H
#define KVM__KVM_CPU_H

#include "kvm/kvm-cpu-arch.h"
#include <stdbool.h>

#define PG_PRESENT_BIT 0
#define PG_RW_BIT 1
#define PG_USER_BIT 2
#define PG_PWT_BIT 3
#define PG_PCD_BIT 4
#define PG_ACCESSED_BIT 5
#define PG_DIRTY_BIT 6
#define PG_PSE_BIT 7
#define PG_GLOBAL_BIT 8
#define PG_PSE_PAT_BIT 12
#define PG_PKRU_BIT 59
#define PG_NX_BIT 63

#define PG_PRESENT_MASK (1 << PG_PRESENT_BIT)
#define PG_RW_MASK (1 << PG_RW_BIT)
#define PG_USER_MASK (1 << PG_USER_BIT)
#define PG_PWT_MASK (1 << PG_PWT_BIT)
#define PG_PCD_MASK (1 << PG_PCD_BIT)
#define PG_ACCESSED_MASK (1 << PG_ACCESSED_BIT)
#define PG_DIRTY_MASK (1 << PG_DIRTY_BIT)
#define PG_PSE_MASK (1 << PG_PSE_BIT)
#define PG_GLOBAL_MASK (1 << PG_GLOBAL_BIT)
#define PG_PSE_PAT_MASK (1 << PG_PSE_PAT_BIT)
#define PG_ADDRESS_MASK 0x000ffffffffff000LL
#define PG_HI_USER_MASK 0x7ff0000000000000LL
#define PG_PKRU_MASK (15ULL << PG_PKRU_BIT)
#define PG_NX_MASK (1ULL << PG_NX_BIT)

struct kvm_cpu_task {
    void (*func)(struct kvm_cpu* vcpu, void* data);
    void* data;
};

int kvm_cpu__init(struct kvm* kvm);
int kvm_cpu__exit(struct kvm* kvm);
struct kvm_cpu* kvm_cpu__arch_init(struct kvm* kvm, unsigned long cpu_id);
void kvm_cpu__delete(struct kvm_cpu* vcpu);
void kvm_cpu__reset_vcpu(struct kvm_cpu* vcpu);
void kvm_cpu__setup_cpuid(struct kvm_cpu* vcpu);
void kvm_cpu__enable_singlestep(struct kvm_cpu* vcpu);
void kvm_cpu__run(struct kvm_cpu* vcpu);
int kvm_cpu__start(struct kvm_cpu* cpu);
bool kvm_cpu__handle_exit(struct kvm_cpu* vcpu);
int kvm_cpu__get_endianness(struct kvm_cpu* vcpu);

int kvm_cpu__get_debug_fd(void);
void kvm_cpu__set_debug_fd(int fd);
void kvm_cpu__show_code(struct kvm_cpu* vcpu);
void kvm_cpu__show_registers(struct kvm_cpu* vcpu);
void kvm_cpu__show_page_tables(struct kvm_cpu* vcpu);
void kvm_cpu__arch_nmi(struct kvm_cpu* cpu);
void kvm_cpu__run_on_all_cpus(struct kvm* kvm, struct kvm_cpu_task* task);

int IntelPT_guest_setup(struct kvm* vm);
void IntelPT_guest_teardown(struct kvm* vm);
u64 kvm_cpu__gva2hva(struct kvm_cpu* vcpu, u64 gva);

void open_msr_dev(void);
void close_msr_dev(void);
int enable_LBRPMU(struct kvm_cpu* cpu);

extern FILE* gLogFile;
extern int debug_fd;
#endif /* KVM__KVM_CPU_H */
