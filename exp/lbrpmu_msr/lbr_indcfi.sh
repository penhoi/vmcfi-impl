# Model Specific Registers
MSR_LASTBRANCH_0_FROM_IP=680
MSR_LASTBRANCH_0_TO_IP=6C0  # bc must use uppcase for hex values

MSR_IA32_DEBUGCTL=1d9
MSR_LBR_TOS=1c9
MSR_LBR_SELECT=1c8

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
""" > test_ind.c
gcc test_ind.c -O0 -o test_ind.exe
taskset -c ${CORE} ./test_ind.exe &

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
killall test_ind.exe
paste  from.txt to.txt

