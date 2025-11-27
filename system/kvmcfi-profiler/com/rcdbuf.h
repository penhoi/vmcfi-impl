#ifndef _RECORD_BUFFER_HEADER__
#define _RECORD_BUFFER_HEADER__

/*ioctl() sub-commands*/
#define LBRPMU_CFI_GET_VCPUCNT 9901
#define LBRPMU_CFI_GET_BUFSIZE 9902
#define LBRPMU_CFI_BIND_VCPU 9912
#define LBRPMU_CFI_FREE_VCPU 9913

#define TOTAL_LBRBUF_NUM 10 // Define the number of buffers for record dumping.
#define MAX_BUFFER_ORDER 8  // Size (orders of pages) of each buffer

struct LBRRcd_Data
{
    // define unsigned long long u64
    unsigned long long fm, to, nf;
};

struct LBRRcd_DumpBuf
{
    struct LBRRcd_DumpBuf *next;
    struct LBRRcd_Data *rcd_ptr;
    unsigned long rcd_siz;
    int k_filled, u_consumed;          // Flags show fully filled and completely consumed status.
    int max_capacity, rcd_num;         // Capacity of this buffer, and number of dumped records
    int k_write_cursor, u_read_cursor; // Cursors for writes and reads
};
extern struct LBRRcd_DumpBuf *gRcdDumpBuf;

// the size should be even-mutiplies of ulong;
struct LBRRcd_DumpBufMgr
{
    struct LBRRcd_DumpBuf buffers[TOTAL_LBRBUF_NUM];
    struct LBRRcd_DumpBuf *k_header;
    struct LBRRcd_DumpBuf *u_header;
    long total_buflen;

    int LBRRcd_remapbuf_szorder;

    int szFlag, mutex_lock;
    int minCurVal, maxCurVal;
    int prCurTip, csCurTip;
    int prCycles, csCycles;
};

#ifdef __cplusplus
extern "C"
{
#endif

    void alloc_kernel_fillable_buffer(struct LBRRcd_DumpBufMgr *M);
    void alloc_usersp_readable_buffer(struct LBRRcd_DumpBufMgr *M);

#ifdef __cplusplus
}
#endif

#endif // !_RECORD_BUFFER_HEADER__