#include "rcdbuf.h"

struct LBRRcd_DumpBuf *gRcdDumpBuf;

/*
 * Atomically exchange the val with *ptr.
 * Return the value previously stored in *ptr before the exchange
 */
int atomic_xchg(int *ptr, int val)
{
    int tmp = val;
    __asm__(
        "xchgl %0, %1;\n"
        : "=r"(tmp), "+m"(*ptr)
        : "0"(tmp)
        : "memory");
    return tmp;
}

void xchg_spinlock(int *lock)
{
    // Atomically exchange `lock` with `1` and check the previous value.
    while (!atomic_xchg(lock, 1))
        ;
}

void xchg_unlock(int *lock)
{
    // Release the lock by setting it back to 0
    atomic_xchg(lock, 0);
};

void alloc_kernel_fillable_buffer(struct LBRRcd_DumpBufMgr *M)
{
    struct LBRRcd_DumpBuf *k_header = M->k_header;
    struct LBRRcd_DumpBuf *nextbuf = M->k_header;

    xchg_spinlock(&M->mutex_lock);
    do
    {
        if (nextbuf->k_filled)
            nextbuf = nextbuf->next;
        else
        {
            gRcdDumpBuf = nextbuf;
            M->k_header = nextbuf->next;
            break;
        }
    } while (nextbuf != k_header);
    xchg_unlock(&M->mutex_lock);
}

void alloc_usersp_readable_buffer(struct LBRRcd_DumpBufMgr *M)
{
    struct LBRRcd_DumpBuf *u_header = M->u_header;
    struct LBRRcd_DumpBuf *nextbuf = M->u_header;

    xchg_spinlock(&M->mutex_lock);
    do
    {
        if (!nextbuf->k_filled)
            nextbuf = nextbuf->next;
        else
        {
            if (nextbuf->u_consumed)
                nextbuf = nextbuf->next;
            else
            {
                gRcdDumpBuf = nextbuf;
                M->u_header = nextbuf->next;
                break;
            }
        }
    } while (nextbuf != u_header);
    xchg_unlock(&M->mutex_lock);
}
