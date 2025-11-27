#include "../com/rcdbuf.h"
#include <algorithm>
#include <cstdint> // include this header for uint64_t
#include <fcntl.h>
#include <iostream>
#include <map>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

struct BranchTo_Info
{
    uint32_t InstTy; // instruction type
    uint32_t Appear; // Appearance of the flow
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
            uint64_t val = type_info << 32 + 1ul;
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
struct BranchFlow_DataBase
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
        tos->add_ToAddr(to, nf);
    }
    void print_flows(void)
    {
        for (auto itFmAddr : FlowAddrs)
        {
            uint64_t fm = itFmAddr.first;
            struct BranchTo_Addrs *tos = itFmAddr.second;

            for (auto itToAddr : tos->ToAddrs)
            {
                uint64_t to = itToAddr.first;
                ulong cnt = itToAddr.second;

                printf("0x%lx -> 0x%lx: %ld\n", fm, to, cnt);
            }
        }
    }
};

enum IndirectBranchTy
{
    IND_CALL = 0,
    IND_JUMP,
    NEAR_RET,
};

struct CFGHeader
{
    char flag[16];
    ulong oft_indcall, len_indcall;
    ulong oft_indjump, len_indjump;
    ulong oft_nearret, len_nearret;
    ulong oft_fentry, len_fentry;
    ulong oft_nxtcall, len_nxtcall;
};

struct KVMCFI_CFG
{
    // redefined instructions
    std::map<uint64_t, int> redefInst;

    // std::vector<uint64_t> indtCalls;
    std::map<uint64_t, ulong> nextCalls;
    std::map<uint64_t, ulong> funcEntry;
    // std::vector<uint64_t> nearRets;
    // std::vector<uint64_t> indtJmps;
    std::map<uint64_t, IndirectBranchTy> allIndtBrs;
    // used as cache
    struct BranchFlow_DataBase FlowStat;

    KVMCFI_CFG(const char *config_file)
    {
        int fd = open(config_file, O_RDONLY);
        if (fd < 0)
        {
            perror("open");
            exit(EXIT_FAILURE);
        }
        struct stat s;
        fstat(fd, &s);

        void *p = mmap(NULL, s.st_size, PROT_READ, MAP_PRIVATE | MAP_SHARED, fd, 0);
        if (p == MAP_FAILED)
        {
            perror("mmap");
            exit(EXIT_FAILURE);
        }

        read_redefInst();

        CFGHeader *hdr = (CFGHeader *)p;
        parse_CFG(hdr);

        close(fd);
        munmap(p, s.st_size);
    }

    ~KVMCFI_CFG()
    {
        nextCalls.clear();
        funcEntry.clear();
        allIndtBrs.clear();
    }

    void read_redefInst(void)
    {
        const char *szFile = "redefinst.txt";
        FILE *f = fopen(szFile, "r");
        if (f == NULL)
            return;

        char *line = (char *)malloc(1024);
        size_t n = 1024;
        uint64_t addr;
        int ty;
        char *p;
        while (getline(&line, &n, f) > 0)
        {
            if (strlen(line) < 8 || line[0] == '#')
                continue;

            addr = strtoull(line, &p, 16);

            p = strchr(line, ' ');
            if (p == NULL)
                continue;
            ty = atoi(p);

            redefInst[addr] = ty;
            printf("refdef instr: 0x%lx, %d\n", addr, ty);
        }
        fclose(f);
    }

    bool parse_CFG(CFGHeader *hdr)
    {
        ulong *pe, len, m = 0xfffffffffffful;

        pe = (ulong *)((char *)hdr + hdr->oft_indcall);
        len = hdr->len_indcall;
        for (int i = 0; i < len; i++, pe++)
            allIndtBrs.insert({*pe & m, IND_CALL});
        pe = (ulong *)((char *)hdr + hdr->oft_indjump);
        len = hdr->len_indjump;
        for (int i = 0; i < len; i++, pe++)
            allIndtBrs.insert({*pe & m, IND_JUMP});
        pe = (ulong *)((char *)hdr + hdr->oft_nearret);
        len = hdr->len_nearret;
        for (int i = 0; i < len; i++, pe++)
            allIndtBrs.insert({*pe & m, NEAR_RET});

        pe = (ulong *)((char *)hdr + hdr->oft_fentry);
        len = hdr->len_fentry;
        for (int i = 0; i < len; i++, pe++)
        {
            // printf("Function Entry: 0x%lx\n", *pe);
            funcEntry.insert({*pe & m, 1});
        }

        pe = (ulong *)((char *)hdr + hdr->oft_nxtcall);
        len = hdr->len_nxtcall;
        for (int i = 0; i < len; i++, pe++)
        {
            // printf("Next call: 0x%lx\n", *pe);
            nextCalls.insert({*pe & m, 1});
        }

        for (auto e : redefInst)
        {
            auto ito = allIndtBrs.find(e.first & m);
            if (ito != allIndtBrs.end())
            {
                printf("refdef instr: 0x%lx, %d\n", ito->first, ito->second);
            }
            allIndtBrs[e.first & m] = (IndirectBranchTy)e.second;

            ito = allIndtBrs.find(e.first & m);
            if (ito != allIndtBrs.end())
            {
                printf("refdef instr: 0x%lx, %d\n", ito->first, ito->second);
            }
        }

        return true;
    }

    bool is_valid(uint64_t fm, uint64_t to)
    {
        auto it = allIndtBrs.find(fm);
        if (it == allIndtBrs.end())
            return false;

        switch (it->second)
        {
        case IND_CALL:
        {
            return funcEntry.find(to) != funcEntry.end();
        }
        case IND_JUMP:
        {
            return true;
        }
        case NEAR_RET:
        {
            return nextCalls.find(to) != nextCalls.end();
        }
        default:
            return false;
        }
    }

    bool is_checked(uint64_t fm, uint64_t to)
    {
        auto itfm = FlowStat.FlowAddrs.find(fm);
        if (itfm == FlowStat.FlowAddrs.end())
            return false;

        BranchTo_Addrs *tos = itfm->second;
        auto itto = tos->ToAddrs.find(to);
        if (itto == tos->ToAddrs.end())
            return false;

        return true;
    }
};

#ifndef SELF_UNITTEST

KVMCFI_CFG *gCFICFG = NULL;

extern "C" bool init_CFICFG(const char *cficfg)
{
    gCFICFG = new KVMCFI_CFG(cficfg);
    return true;
}

extern "C" void fini_CFICFG(void)
{
    if (gCFICFG != NULL)
        delete gCFICFG;
}

extern "C" bool do_checkCFICFG(uint64_t fm, uint64_t to)
{
    fm = fm & 0xfffffffffffful;
    to = to & 0xfffffffffffful;

    if (gCFICFG->is_checked(fm, to))
        return true;

    if (gCFICFG->is_valid(fm, to))
        return true;

    printf("invalid: 0x%lx -> 0x%lx\n", fm, to);
    return false;
}

#else

struct BranchFlow
{
    uint64_t fm, to;
};

struct BranchFlow flows[] = {
    {0x9fffffff8113b784, 0xffffffff810d2f04},
    {0x1fffffff8189956a, 0xffffffff810d2f18},
    {0x1fffffff81898b78, 0xffffffff810d2f3a},
};

int main(int argc, char *argv[])
{
    char *cfg_file = argv[1];

    KVMCFI_CFG *cfg = new KVMCFI_CFG(cfg_file);

    // for (auto f : flows)
    // {
    //     // stat.addFm(0, 0);
    //     uint64_t fm = f.fm & 0xfffffffffffful;
    //     uint64_t to = f.to & 0xfffffffffffful;
    //     // printf("0x%lx -> 0x%lx\n", fm, to);
    //     if (cfg->is_checked(fm, to))
    //         continue;

    //     if (!cfg->is_valid(fm, to))
    //         printf("invalid: 0x%lx -> 0x%lx\n", fm, to);
    // }

    uint64_t fm, to;
    char *dummy;

    fm = strtoul(argv[2], &dummy, 16);
    to = strtoul(argv[3], &dummy, 16);

    fm = fm & 0xfffffffffffful;
    to = to & 0xfffffffffffful;
    if (!cfg->is_valid(fm, to))
        printf("invalid: 0x%lx -> 0x%lx\n", fm, to);
    else
        printf("Valid: 0x%lx -> 0x%lx\n", fm, to);

    return 0;
}
#endif
