

#include "xringdef.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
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
#include <sys/wait.h>
#include <unistd.h>

#define MAX_VCPU_CNT 16

struct thread_info
{
    /* Used as argument to thread_start() */
    pthread_t thread_id; /* ID returned by pthread_create() */
    int thread_num;      /* Application-defined thread # */
    void *LBRRcd_buf;    // LBR record buffer
    ulong vcpu_id;
    int fd; // file descriptor
    uint csCurTip, csCycles;
};

struct thread_info gThreadInfo[MAX_VCPU_CNT] = {0};

// bool exit_flag = false
int exit_flag = 0;
static void *thread_interactive(void *arg)
{
    int flag;

    scanf("%d", &flag); // press anykey to exit
    exit_flag = 1;
}

static void do_cficheck(struct LBRBufHdr *hdr, uint start, uint end)
{
    struct LBRRecord *pLBRRcd;
    pLBRRcd = &((struct LBRRecord *)hdr)[start];

    for (int i = start; i < end; i++, pLBRRcd++)
    {
        // printf("%lx -> %lx\n", pLBRRcd->fm, pLBRRcd->to);
        do_checkCFICFG(pLBRRcd->fm, pLBRRcd->to);
    }
}

static void *thread_main(void *arg)
{
    printf("%s\n", __FUNCTION__);

    struct thread_info *ti = (struct thread_info *)arg;
    struct LBRBufHdr *hdr = (struct LBRBufHdr *)ti->LBRRcd_buf;
    printf("0x%x -> 0x%x\n", hdr->minCurVal, hdr->maxCurVal);
    printf("0x%x -> 0x%x\n", hdr->prCurTip, hdr->csCurTip);
    printf("0x%x -> 0x%x\n", hdr->prCycles, hdr->csCycles);
    ti->csCurTip = hdr->csCurTip;
    ti->csCycles = hdr->csCycles;

    uint csCurCyc, prCurCyc;
    uint csCurTip, prCurTip;
    // static long temp;
    long temp;

    while (!exit_flag)
    {

        while (hdr->rwlock)
            temp++; // wait for lock

        // assert(hdr->csCycles >= ti->csCycles);
        csCurCyc = ti->csCycles;
        csCurTip = ti->csCurTip;
        prCurCyc = hdr->prCycles;
        prCurTip = hdr->prCurTip;

        if ((prCurCyc > 1) && csCurCyc < (prCurCyc - 1))
        {
            printf("warning, missed data!\n");
            // fix-up to suppress more warnings
            ti->csCycles = csCurCyc = prCurCyc - 1;
        }

        if (csCurCyc > prCurCyc || (csCurCyc == prCurCyc && csCurTip >= prCurTip))
        {
            usleep(0); // Yes, sleep 0 usecond!
        }
        else if (csCurTip < prCurTip)
        {
            do_cficheck(hdr, csCurTip, prCurTip);
            ti->csCurTip = prCurTip;
        }
        else
        {
            do_cficheck(hdr, csCurTip, hdr->maxCurVal);
            do_cficheck(hdr, hdr->minCurVal, prCurTip);
            ti->csCycles++;
            ti->csCurTip = prCurTip;
        }
    }
    return NULL;
}

static void launch_check(int num_threads, int stack_size);
int main(int ac, char **av)
{
    long ID, bufsize = 0;
    int fd, nvcpu = 0;
    void *pbuf;

    fd = open("/dev/lbrpmu-cfi", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
    {
        perror("open /dev/lbrpmu-cfi");
        exit(EXIT_FAILURE);
    }

    if (ioctl(fd, LBRPMU_CFI_GET_VCPUCNT, &nvcpu) < 0)
    {
        perror("LBRPMU_CFI_GET_VCPUCNT");
        exit(EXIT_FAILURE);
    }
    else
    {
        printf("Total vcpus: %d\n", nvcpu);
        if (nvcpu <= 0)
        {
            printf("VM doesn't startup?\n");
            exit(EXIT_SUCCESS);
        }
    }

    if (ioctl(fd, LBRPMU_CFI_GET_BUFSIZE, &bufsize) < 0)
    {
        perror("LBRPMU_CFI_GET_BUFSIZE");
        exit(EXIT_FAILURE);
    }
    else
    {
        printf("Buffer size is: 0x%lx\n", bufsize);
    }

    // To do close() ?
    close(fd);

    // set buffers
    int bind_successful = 1;
    for (int i = 0; i < nvcpu; i++)
    {
        fd = gThreadInfo[i].fd = open("/dev/lbrpmu-cfi", O_RDONLY | O_CLOEXEC);
        // assert (fds[i] > 0);

        if (ioctl(fd, LBRPMU_CFI_BIND_VCPU, &ID) < 0)
        {
            perror("LBRPMU_CFI_BIND_VCPU");
            bind_successful = 0;
            break;
        }
        else
        {
            printf("VCPU ID is: 0x%lx\n", ID);
            gThreadInfo[i].vcpu_id = ID;
        }

        pbuf = mmap(NULL, bufsize, PROT_READ, MAP_PRIVATE, fd, 0);
        if (pbuf == (void *)-1)
        {
            perror("mmap on lbrpmu-cfi");
            bind_successful = 0;
            break;
        }
        else
        {
            printf("mmaped @%p\n", pbuf);
            gThreadInfo[i].LBRRcd_buf = pbuf;
        }
    }

    // create nvpu-thread
    if (bind_successful)
    {
        init_CFICFG("cficfg.bin");
        launch_check(nvcpu, 0);
        fini_CFICFG();
    }

    // terminate
    for (int i = 0; i < nvcpu; i++)
    {
        if (gThreadInfo[i].vcpu_id == 0)
            continue;

        if (ioctl(gThreadInfo[i].fd, LBRPMU_CFI_FREE_VCPU, gThreadInfo[i].vcpu_id) < 0)
        {
            perror("LBRPMU_CFI_FREE_VCPU");
            continue;
        }
        // To do unmap() ?
        if (gThreadInfo[i].LBRRcd_buf != NULL)
        {
            munmap(gThreadInfo[i].LBRRcd_buf, bufsize);
        }
        // To do close() ?
    }

    return 0;
}

struct LBRBufDesc
{
    const unsigned char *pLBRRcd;
    int filed;
    ulong ID;
};

static void launch_check(int num_threads, int stack_size)
{
    pthread_attr_t attr;
    int s, tnum;
    void *res;

    /* Initialize thread creation attributes */
    s = pthread_attr_init(&attr);
    if (s != 0)
        perror("pthread_attr_init");

    if (stack_size > 0)
    {
        s = pthread_attr_setstacksize(&attr, stack_size);
        if (s != 0)
            perror("pthread_attr_setstacksize");
    }

    /* Create one thread for each command-line argument */
    for (tnum = 0; tnum < num_threads; tnum++)
    {
        gThreadInfo[tnum].thread_num = tnum + 1;

        /* The pthread_create() call stores the thread ID into corresponding element of gThreadInfo[]
         */
        s = pthread_create(&gThreadInfo[tnum].thread_id, &attr, &thread_main, &gThreadInfo[tnum]);
        if (s != 0)
            perror("pthread_create for gThreadInfo[tnum].thread_num\n");
    }

    { // create interactive thread
        s = pthread_create(
            &gThreadInfo[tnum].thread_id, &attr, &thread_interactive, &gThreadInfo[tnum]);
        if (s != 0)
            perror("pthread_create for gThreadInfo[tnum].thread_num\n");
        s = pthread_join(gThreadInfo[tnum].thread_id, &res);
        if (s != 0)
            perror("pthread_join");
    }

    /* Destroy the thread attributes object, since it is no longer needed */
    s = pthread_attr_destroy(&attr);
    if (s != 0)
        perror("pthread_attr_destroy");

    /* Now join with each thread, and display its returned value */
    for (tnum = 0; tnum < num_threads; tnum++)
    {
        if (gThreadInfo[tnum].thread_id == 0)
            continue;

        s = pthread_join(gThreadInfo[tnum].thread_id, &res);
        if (s != 0)
            perror("pthread_join");

        printf("Joined with thread %d\n", gThreadInfo[tnum].thread_num);
    }
}
