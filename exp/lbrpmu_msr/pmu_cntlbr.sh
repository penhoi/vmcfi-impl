# Model Specific Registers
MSR_LASTBRANCH_0_FROM_IP=680
MSR_LASTBRANCH_0_TO_IP=6C0  # bc must use uppcase for hex values

MSR_IA32_DEBUGCTL=1d9
MSR_LBR_TOS=1c9
MSR_LBR_SELECT=1c8

MSR_CORE_PERF_GLOBAL_STATUS=38e
MSR_CORE_PERF_GLOBAL_CTRL=38f
MSR_CORE_PERF_GLOBAL_OVF_CTRL=390
MSR_IA32_PMC0=4c1
MSR_IA32_PERFEVTSEL0=186

# /* The LBR_SELECT register has the following options:
#  *
#  * Bit Field     Bit Offset Access Description
#  * CPL_EQ_0      0          R/W    When set, do not capture branches occurring in ring 0
#  * CPL_NEQ_0     1          R/W    When set, do not capture branches occurring in ring >0
#  * JCC           2          R/W    When set, do not capture conditional branches
#  * NEAR_REL_CALL 3          R/W    When set, do not capture near relative calls
#  * NEAR_IND_CALL 4          R/W    When set, do not capture near indirect calls
#  * NEAR_RET      5          R/W    When set, do not capture near returns
#  * NEAR_IND_JMP  6          R/W    When set, do not capture near indirect jumps
#  * NEAR_REL_JMP  7          R/W    When set, do not capture near relative jumps
#  * FAR_BRANCH    8          R/W    When set, do not capture far branches
#  * EN_CALLSTACK  9                 Enable LBR stack to use LIFO filtering to capture
#  *                                 call stack profile
#  * Reserved      63:10             Must be zero
#  *
#  * This is currently set to:
#  * 0x185 = 0110000101   --> capture branches occuring in ring >0;
#  *                          capture near relative calls
#  *                          capture near indirect calls
#  *                          capture near returns
#  *                          capture near indirect jumps
#  */
# define LBR_SELECT 0x185

# 38fH IA32_PERF_GLOBAL_CTRL: 
# Global Performance Counter Control (R/W)
# 0-3     EN_PMC0: enable IA32_PMC0...IA32_PMC3

# 38eH IA32_PERF_GLOBAL_STATUS:
# Global Performance Counter Status (RO)
# 0-3     Ovf_PMC0: Overflow status of IA32_PMC0...IA32_PMC3
# 58      BR_Frz: LBRs are frozen due to: 1) IA32_DEBUGCTL.FREEZE_LBR_ON_PMI=1; 2)The LBR stack overflowed

# 390H IA32_PERF_GLOBAL_OVF_CTRL:
# Global Performance Counter Overflow Control (R/W)
# 0-3     Clear_Ovf_PMC0: Set 1 to Clear Ovf_PMC0...Ovf_PMC3 bit.
# 55      Set 1 to Clear Trace_ToPA_PMI bit.

# 390H IA32_PERF_GLOBAL_STATUS_RESET ? Enhancement version of IA32_PERF_GLOBAL_OVF_CTRL?:
# Global Performance Counter Overflow Control (R/W)
# 0-3     Clear_Ovf_PMC0: Set 1 to Clear Ovf_PMC0...Ovf_PMC3 bit.
# 55      Set 1 to Clear Trace_ToPA_PMI bit.
# 58      Set 1 to Clear LBR_Frz bit.

# 391H IA32_PERF_GLOBAL_STATUS_SET:
# Global Performance Counter Overflow Set Control (R/W)
# 0-3     Set_Ovf_PMC0: Set 1 to cause Ovf_PMC0 = 1,..., Ovf_PMC3 =1

# 186H IA32_PERFEVTSEL0:
# Performance Event Select Register 0 (R/W)
# 7:0   Event Select: Selects a performance event logic unit.
# 15:8  UMask: Qualifies the microarchitectural condition 
# 16    USR: Counts while in privilege level is not ring 0.
# 17    OS: Counts while in privilege level is ring 0.
# 20 INT: enables interrupt on counter overflow
# 22 EN: enables the corresponding performance counter to commence counting
# 31:24 CMASK: When CMASK is not zero, xxx.

# EventNum. UmaskValue  Mnemonic Description
# CCH 20H ROB_MISC_EVENTS.LBR_INSERTS Count cases of saving new LBR records by hardware.


# /* The lowest bit in the MSR_IA32_DEBUG register enables the LBR feature */
# define IA32_DEBUGCTL 0x1

# Do not modify this
ADDRFM=$MSR_LASTBRANCH_0_FROM_IP
ADDRTO=$MSR_LASTBRANCH_0_TO_IP

# Configuration
CORE=1   # Run the target workload on core 1 (taskset -c 1 workload)
N_LBR=32 # Number of LBR records (32 in skylake, 16 in broadwell or haswell)

# enable MSR kernel module
sudo modprobe msr



echo """
long sum(int i) {
  long ret;
  if (i % 2)
    return i;
  else
    return i * i;
}

typedef long (*fty)(int i);
int main(int argc, char *argv[]) {
  long s = 0;
  fty fp = sum;

  for (int i = 0; ; i++)
    s += fp(i);
  return s;
}
""" > test_pmu.c
gcc test_pmu.c -O0 -o test_pmu.exe
taskset -c ${CORE} ./test_pmu.exe &

# Initialize to 0
sudo wrmsr -a 0x${MSR_IA32_PMC0} 0x0

# select ROB_MISC_EVENTS.LBR_INSERTS
sudo wrmsr -a 0x${MSR_IA32_PERFEVTSEL0} 0x5320CC

# Clear overflow status
sudo wrmsr -a 0x${MSR_CORE_PERF_GLOBAL_OVF_CTRL} 0x0

# enable IA32_PMC0: fire!
sudo wrmsr -a 0x${MSR_CORE_PERF_GLOBAL_CTRL} 0x1

# enable LBR
sudo wrmsr -a 0x${MSR_IA32_DEBUGCTL} 0x1

# do not capture branches in ring 0
sudo wrmsr -a 0x${MSR_LBR_SELECT} 0x18c

# wait a bit for the workload to issue enough branches
sleep 0.1

# disable LBR
sudo wrmsr -a 0x${MSR_IA32_DEBUGCTL} 0x0

# read TOS
sudo rdmsr -p ${CORE} 0x${MSR_LBR_TOS}

# read PMC
sudo rdmsr -p ${CORE} 0x${MSR_IA32_PMC0}

# read all LBR records
echo "from" > from.txt
echo "      to" > to.txt
for i in `seq 1 ${N_LBR}`; do
    sudo rdmsr -p ${CORE} 0x${ADDRFM} >> from.txt
    sudo rdmsr -p ${CORE} 0x${ADDRTO} >> to.txt

    # increament ADDRFR (in hex) by 1 
    ADDRFM=`echo "obase=16; ibase=16; ${ADDRFM} + 1;" | bc`
    ADDRTO=`echo "obase=16; ibase=16; ${ADDRTO} + 1;" | bc`
done

# echo $FM -> $TO
killall test_pmu.exe
paste  from.txt to.txt

