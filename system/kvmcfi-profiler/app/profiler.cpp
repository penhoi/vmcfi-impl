

#include "../com/rcdbuf.h"
#include "xringdef.h"
#include <algorithm>
#include <cstdint> // include this header for uint64_t
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <iostream>
#include <map>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

struct BranchTo_Info
{
    uint32_t InstTy; // instruction type
    uint32_t Appear; // Appearance of the branch flow
};

struct BranchTo_Addrs
{
    // std::map<uint64_t, BranchTo_Info> ToAddrs;
    std::map<uint64_t, uint64_t> ToAddrs;
    BranchTo_Addrs() : ToAddrs()
    {
    }
    ~BranchTo_Addrs()
    {
        ToAddrs.clear();
    }

    void add_ToAddr(uint64_t to, uint32_t type_info)
    {
        auto it = ToAddrs.find(to);
        if (it == ToAddrs.end())
        {
            uint64_t val = (uint64_t)type_info;
            val = val << 32 + 1ul; // Plus instruction type
            ToAddrs.insert({to, val});
        }
        else
            ToAddrs[to]++;
    }
};

/**----------------------------------------------------------------
 * @brief
 * BranchFm_Addrs <---1:m---->BranchTo_Addrs
 */
typedef struct BranchFlow_DataBase
{
    std::map<uint64_t, BranchTo_Addrs *> FlowAddrs;
    BranchFlow_DataBase() : FlowAddrs()
    {
    }
    ~BranchFlow_DataBase()
    {
        struct BranchTo_Addrs *tos;
        for (auto it : FlowAddrs)
        {
            tos = it.second;
            delete tos;
        }
        FlowAddrs.clear();
    }

    void add_flow(uint64_t fm, uint64_t to, uint64_t nf)
    {
        struct BranchTo_Addrs *tos;
        auto it = FlowAddrs.find(fm);

        if (it == FlowAddrs.end())
        {
            tos = new BranchTo_Addrs();
            FlowAddrs.insert({fm, tos});
        }
        else
        {
            tos = it->second;
        }

        // Register Address: 1200H−121FH IA32_LBR_x_INFO
        // The branch type recorded by this LBR.Encodings: 59:56
        // 0000B: COND
        // 0001B: JMP Indirect
        // 0010B: JMP Direct
        // 0011B: CALL Indirect
        // 0100B: CALL Direct
        // 0101B: RET
        // 011xB: Reserved
        // 1xxxB: Other Branch
        uint32_t ty = (nf >> 56) & 0x0ful;
        tos->add_ToAddr(to, ty);
    }

    // Print information of all branch flows
    void print_flows(void)
    {
        for (auto itFmAddr : FlowAddrs)
        {
            struct BranchTo_Addrs *tos = itFmAddr.second;
            uint64_t fm = itFmAddr.first;

            for (auto itToAddr : tos->ToAddrs)
            {
                uint64_t to = itToAddr.first;
                uint64_t nf = itToAddr.second;
                uint32_t ty = (nf >> 32) & 0xffffffff;
                uint32_t cn = nf & 0xffffffff;

                printf("Type %2d: 0x%lx -> 0x%lx: %d\n", ty, fm, to, cn);
            }
        }
    }
} BranchFlow_DB;

struct ThreadMetaData
{
    /* Used as argument to thread_start() */
    pthread_t thread_id; /* ID returned by pthread_create() */
    void *LBRRcd_bufptr; // LBR record buffer
    long LBRRcd_bufsiz;  // LBR record buffer
    int fd, vcpu_id;     // file descriptor
    int csCurTip, csCycles;
    struct BranchFlow_DataBase *DB;
};
struct ThreadMetaData gWorkerThread = {0};
struct ThreadMetaData gExitThread = {0};

// Global flags for synchronizing worker threads.
bool process_exit_flag = false;
bool kickup_work__flag = false;

static void *call2exit_thread_main(void *arg)
{
    int flag;

    printf("Press any key to exit!\n");
    scanf("%d", &flag); // press any key to exit
    process_exit_flag = 1;

    return NULL;
}

/* ------------------------------------------------------------------
 * @brief Algorithm for allocating buffer to dump LBR records
 * if (!gCurReadingLBRBuf) or (!gCurReadingLBRBuf->k_filled) or (gCurReadingL->u_consumed)
 *     alloc_usersp_readable_buffer();
 *     return;
 * endif
 * if (buffer is almost drained)
 *     gCurReadingLBRBuf->k_filled = 1;
 *     alloc_usersp_readable_buffer();
 * endif
 */
static void *worker_thread_main(void *arg)
{
    while (!kickup_work__flag) // wait for kicking up
        usleep(1);

    struct ThreadMetaData *ti = (struct ThreadMetaData *)arg;
    struct LBRRcd_DumpBufMgr *BM = (struct LBRRcd_DumpBufMgr *)ti->LBRRcd_bufptr;
    BranchFlow_DB *DB = ti->DB;

    while (!process_exit_flag)
    {
        // Retrieve a LBR buffer for reading
        if (!gRcdDumpBuf || !gRcdDumpBuf->k_filled || gRcdDumpBuf->u_consumed)
        {
            alloc_usersp_readable_buffer(BM);
            if (!gRcdDumpBuf) // wait kernel for filling buffer
                usleep(0);    // Yes, sleep 0 usecond!
            continue;
        }

        struct LBRRcd_Data *rcd_ptr = gRcdDumpBuf->rcd_ptr;
        for (int i = gRcdDumpBuf->u_read_cursor; i < gRcdDumpBuf->rcd_num; i++, rcd_ptr++)
        {
            DB->add_flow(rcd_ptr->fm, rcd_ptr->to, rcd_ptr->nf);
        }

        // This buffer is already consumed
        if (gRcdDumpBuf->u_read_cursor >= gRcdDumpBuf->max_capacity)
        {
            gRcdDumpBuf->u_consumed = 1;
            alloc_usersp_readable_buffer(BM);
        }
    }

    DB->print_flows();
    return NULL;
}

static void dispatch_work(int stack_size)
{
    pthread_attr_t attr;
    int res;

    /* Initialize thread creation attributes */
    res = pthread_attr_init(&attr);
    if (res != 0)
        perror("pthread_attr_init");

    if (stack_size > 0)
    {
        res = pthread_attr_setstacksize(&attr, stack_size);
        if (res != 0)
            perror("pthread_attr_setstacksize");
    }

    /* Create one thread for each command-line argument */
    void *retval;
    // The pthread_create() stores the thread ID into gThreadInfo[]
    res = pthread_create(&gWorkerThread.thread_id, &attr, &worker_thread_main, &gWorkerThread);
    if (res != 0)
        perror("pthread_create() for gThreadInfo[tnum].thread_num\n");
    // Make worker thread running
    kickup_work__flag = true;

    // create an interactive thread for inputting exit signal.
    res = pthread_create(&gExitThread.thread_id, &attr, &call2exit_thread_main, &gExitThread);
    if (res != 0)
        perror("pthread_create for gThreadInfo[tnum].thread_num\n");
    else
    {
        res = pthread_join(gExitThread.thread_id, &retval);
        if (res != 0)
            perror("pthread_join");
    }

    /* Now join with worker thread, and display its returned value */
    if (gWorkerThread.thread_id != 0)
    {
        res = pthread_join(gWorkerThread.thread_id, &retval);
        if (res != 0)
            perror("pthread_join");
    }

    /* Destroy the thread attributes object, since it is no longer needed */
    res = pthread_attr_destroy(&attr);
    if (res != 0)
        perror("pthread_attr_destroy");
}

int main(int ac, char **av)
{
    void *rcdbuf_ptr;
    long rcdbuf_siz;
    int fd;

    // open device file
    fd = open("/dev/cfg-profiler", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
    {
        perror("open /dev/cfg-profiler");
        exit(EXIT_FAILURE);
    }

    // Get buffer size
    if (ioctl(fd, LBRPMU_CFI_GET_BUFSIZE, &rcdbuf_siz) < 0)
    {
        perror("LBRPMU_CFI_GET_BUFSIZE");
        exit(EXIT_FAILURE);
    }
    else
    {
        printf("Buffer size is: 0x%lx\n", rcdbuf_siz);
    }

    // Remap kernel pages to user space
    rcdbuf_ptr = mmap(NULL, rcdbuf_siz, PROT_READ, MAP_PRIVATE, fd, 0);
    if (rcdbuf_ptr == (void *)-1)
    {
        perror("mmap on cfg-profiler");
        return EXIT_FAILURE;
    }

    printf("mmaped @%p\n", rcdbuf_ptr);
    gWorkerThread.LBRRcd_bufptr = rcdbuf_ptr;
    gWorkerThread.LBRRcd_bufsiz = rcdbuf_siz;
    gWorkerThread.DB = new BranchFlow_DataBase;

    // create thread and make them working
    dispatch_work(0);

    // Worker thread are terminated
    if (gWorkerThread.DB != NULL)
        delete gWorkerThread.DB;

    // unmap() the dumping buffer
    if (gWorkerThread.LBRRcd_bufptr != NULL)
        munmap(gWorkerThread.LBRRcd_bufptr, gWorkerThread.LBRRcd_bufsiz);
    // end if()

    // To do close() ?
    close(fd);

    return 0;
}
