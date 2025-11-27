# VMCFI Implementation

**Transparent Kernel Control-Flow Integrity for Cloud VM Kernels**
 *(Prototype Implementation for KVM Hypervisor)*

## Overview

VMCFI (Virtual Machine Control-Flow Integrity) is a hypervisor-based security system that enforces **transparent, non-intrusive CFI** on guest VM kernels. By synergizing Intel **Last Branch Record (LBR)** and **Performance Monitoring Unit (PMU)** hardware features, VMCFI captures and validates all **indirect branch transfers** executed inside guest kernels—**without requiring any kernel modifications**.

This repository contains the prototype implementation for Linux/KVM, including profiling tools, CFG generation utilities, CFI enforcement modules, and system integration scripts.

For detailed design, algorithms, and evaluation results, refer to the accompanying VMCFI paper. vmcfi

------

## Key Features

- **Transparent to Guest VMs**
   No kernel patching, instrumentation, or agent installation. All monitoring occurs in the hypervisor.
- **Hardware-Assisted Monitoring**
  - LBR captures branch source/targets using on-CPU MSRs.
  - PMU triggers interrupts on buffer saturation to ensure continuous monitoring.
- **Two Operating Modes**
  - **Profile Mode**: Capture ground-truth traces for CFG refinement.
  - **Enforcement Mode**: Perform real-time CFI enforcement inside the host kernel.
- **OS Agnostic**
   Works for Linux and Windows VMs, as validated by the evaluation section of the paper.
- **Low Overhead**
   ~3.8% overhead on CPU benchmarks; ~1% or negligible overhead on server workloads. vmcfi



# Components in system/

Core system utilities and KVM integration.

### **arch_detector/**

Detects underlying CPU microarchitecture and verifies availability of:

- LBR stack depth
- PMU event selectors
- VMX capabilities
   (as referenced in the background section of the paper vmcfi)

### **build-hostOS/**

Scripts and patches to build the **host kernel** with KVM hooks required by VMCFI (modifying `vmx_vcpu_enter_exit()` to register pre/post VM-entry hooks, see Listing 1 in the paper). vmcfi

### **build-guestOS/**

Environment for preparing clean guest OS images for profiling and testing.

### **cfi-unfold/**

Responsible for **post-processing the CFG**, combining:

- static CFG extracted via disassembly
- dynamic traces captured in Profile Mode
   (enabling the augmented CFG used for enforcement) vmcfi

### **elf-rewritter/**

Tooling for analyzing or rewriting ELF binaries when extracting CFGs from Linux kernels/modules.

### **extract-kcorecfg/**

Extracts module code from `/proc/kcore` to reconstruct runtime kernel layout. This is essential because Linux kernel modules are dynamically relocated — as noted in the evaluation section. vmcfi

### **kvmcfi-profiler/**

Implements **Profile Mode**, providing:

- dual-mapped buffers
- LBR record collection
- userspace export (via `mmap()`)

Related to the architecture diagram on page 4 of the paper. vmcfi

### **kvmtool-patch/**

Patches for KVM to:

- register LBR/PMU handlers
- install VM-entry/exit hooks
- virtualize LBR/PMU MSRs correctly

### **lbrpmu_cfi/**

Enforcement Mode module:

- loads CFG into kernel memory
- verifies each `(from, to)` branch pair
- raises alerts on violations
   (as described in Algorithm 1 of the paper)