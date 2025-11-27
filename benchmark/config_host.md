# Manual for benchmarking



## 1. Configure host machine

1. Disable efficient cores if the host machine has

   Latest Intel CPU adopt hybrid architecture design, mixing  performance cores (P-cores) and Efficient cores (E-cores) into a single die to increases core efficiency. P-cores and E-cores have different micro-architectures and complexity. E-cores are physically smaller than performance cores, multiple E-cores can fit into the physical space of one P-core. [Hybrid Design](https://www.intel.com/content/www/us/en/gaming/resources/how-hybrid-design-works.html)

   To avoid inconsistency caused by heterogeneous executing units,  i.e. shifting a task from (to) P-cores to (from) E-cores, we need to disable E-cores. Moreover, as E-core is a new design pattern of latest Intel-CPU, current Linux kernel may not aware this new pattern thus cannot schedule tasks by utilizing core features.  This lagging behind may amplify the effect of heterogeneous cores. 

   ```shell
   # To do disable E-core in BIOS
   ```

   

2. Disable idle state

   We also know that modern Intel CPUs are very complex and optimized for energy efficiency. Besides traditional full-speed execution state, each core has several different idle states.  To run a task on an idle core needs to activate the core first, which may cause a short time delay. To avoid these delays added by scheduling tasks on idle cores, we need to disable core idle status.
   
   ```shell
   # To disalbe CPU idel states
   $ cpupower idle-set -D 1
   ```
   
   
   
   

## 2. Compile the CPUPOWER tool

The tool **CPUPOWER** is specified to kernel version, so we need to compile this tool for our customized kernel.

```shell
$ cd ${KERNEL_SRC_ROOT}/
$ make -C tools/ cpupower  prefix=/usr/

# copy generated binaries to ::Guest/usr
$ cd ${KERNEL_SRC_ROOT}/tools/power/cpupower
$ cp cpupower ::Guest/usr/
$ cp libcpupower.so ::Guest/lib/
```





