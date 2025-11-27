#ifndef _X_RING_DEF_H__
#define _X_RING_DEF_H__

#ifndef uint
typedef unsigned int uint;
#endif

#ifndef ulong
typedef unsigned long ulong;
#endif

// For simplicity, to use macro instead of kernel parameter
#define VMXMSR_CFGBUF_ORDER 3 // define the number of buffers in pool
#define LBR_BUFFER_ORDER 10   // define the size of each buffer
#define PAGE_SIZE 0x1000

#define LBRPMU_CFI_GET_VCPUCNT 9901
#define LBRPMU_CFI_GET_BUFSIZE 9902
#define LBRPMU_CFI_BIND_VCPU 9912
#define LBRPMU_CFI_FREE_VCPU 9913

struct LBRRecord
{
    ulong fm, to;
};

// the size should be even-mutiplies of ulong;
struct LBRBufHdr
{
    uint szFlag, rwlock;
    uint minCurVal, maxCurVal;
    uint prCurTip, csCurTip;
    uint prCycles, csCycles;
};

/* bool init_CFICFG(const char *cficfg); */
char init_CFICFG(const char *cficfg);
void fini_CFICFG(void);

/* bool do_checkCFICFG(uint64_t fm, uint64_t to); */
char do_checkCFICFG(ulong fm, ulong to);

#endif // _X_RING_DEF_H__