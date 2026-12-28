# Assignment 7 Report

## Oops Log
```
[    1.944450] Hello, world, from zhu30844's repo
Starting aesdsocket

Welcome to Buildroot
buildroot login: root
Password: 
# echo “hello_world”  > /dev/faulty
[   28.255699] Unable to handle kernel NULL pointer dereference at virtual address 0000000000000000
[   28.255869] Mem abort info:
[   28.255893]   ESR = 0x0000000096000045
[   28.255927]   EC = 0x25: DABT (current EL), IL = 32 bits
[   28.255961]   SET = 0, FnV = 0
[   28.255982]   EA = 0, S1PTW = 0
[   28.256005]   FSC = 0x05: level 1 translation fault
[   28.256037] Data abort info:
[   28.256057]   ISV = 0, ISS = 0x00000045
[   28.256081]   CM = 0, WnR = 1
[   28.256125] user pgtable: 4k pages, 39-bit VAs, pgdp=0000000041b5f000
[   28.256164] [0000000000000000] pgd=0000000000000000, p4d=0000000000000000, pud=0000000000000000
[   28.256309] Internal error: Oops: 0000000096000045 [#1] SMP
[   28.256405] Modules linked in: hello(O) faulty(O) scull(O)
[   28.256564] CPU: 0 PID: 151 Comm: sh Tainted: G           O       6.1.44 #1
[   28.256651] Hardware name: linux,dummy-virt (DT)
[   28.256758] pstate: 80000005 (Nzcv daif -PAN -UAO -TCO -DIT -SSBS BTYPE=--)
[   28.256815] pc : faulty_write+0x10/0x20 [faulty]
[   28.257028] lr : vfs_write+0xc8/0x390
[   28.257061] sp : ffffffc008e33d20
[   28.257086] x29: ffffffc008e33d80 x28: ffffff8001b3dcc0 x27: 0000000000000000
[   28.257157] x26: 0000000000000000 x25: 0000000000000000 x24: 0000000000000000
[   28.257197] x23: 0000000000000012 x22: 0000000000000012 x21: ffffffc008e33dc0
[   28.257241] x20: 00000055810a7aa0 x19: ffffff8001c23700 x18: 0000000000000000
[   28.257282] x17: 0000000000000000 x16: 0000000000000000 x15: 0000000000000000
[   28.257321] x14: 0000000000000000 x13: 0000000000000000 x12: 0000000000000000
[   28.257360] x11: 0000000000000000 x10: 0000000000000000 x9 : 0000000000000000
[   28.257409] x8 : 0000000000000000 x7 : 0000000000000000 x6 : 0000000000000000
[   28.257448] x5 : 0000000000000001 x4 : ffffffc0007a7000 x3 : ffffffc008e33dc0
[   28.257486] x2 : 0000000000000012 x1 : 0000000000000000 x0 : 0000000000000000
[   28.257573] Call trace:
[   28.257646]  faulty_write+0x10/0x20 [faulty]
[   28.257726]  ksys_write+0x74/0x110
[   28.257755]  __arm64_sys_write+0x1c/0x30
[   28.257784]  invoke_syscall+0x54/0x130
[   28.257809]  el0_svc_common.constprop.0+0x44/0xf0
[   28.257836]  do_el0_svc+0x2c/0xc0
[   28.257857]  el0_svc+0x2c/0x90
[   28.257879]  el0t_64_sync_handler+0xf4/0x120
[   28.257903]  el0t_64_sync+0x18c/0x190
[   28.258014] Code: d2800001 d2800000 d503233f d50323bf (b900003f) 
[   28.258126] ---[ end trace 0000000000000000 ]---

Welcome to Buildroot
buildroot login: 
```
## 2. Kernel Oops Analysis

"Unable to handle kernel NULL pointer dereference at virtual address 0000000000000000" indicates that the kernel attempted to access a memory address that is NULL (0x0000000000000000).

"Internal error: Oops: 0000000096000045 [#1] SMP" indicates that the kernel encountered an Oops error.

Our virtual machine is arm64. So the length of the virtual address is 64 bits, one instruction is 32 bits(0x20).
PC is program counter, which points to the current instruction being executed.
Each code in Code section is a 32-bit instruction.
pc : faulty_write+0x10/0x20 [faulty] means that the instruction at offset 0x10 in the faulty_write function of the faulty module caused the Oops.
b900003f is the instruction that caused the Oops. To know what this instruction does, we can use the `objdump` command to disassemble the faulty module.
```
FAULTY=$(find buildroot/output/build -name faulty.ko -print -quit)
OBJDUMP=$(find buildroot/output/host/bin -name 'aarch64*-objdump' -print -quit)
# Disassemble the faulty_write function in the faulty module
$OBJDUMP --disassemble=faulty_write "$FAULTY"
# Disassembly the faulty module
$OBJDUMP -d "$FAULTY"
# We can also use -Sl if we enabled DWARF debugging information to get more details about the faulty_write function
$OBJDUMP -Sl --disassemble=faulty_write "$FAULTY"
```


```
$OBJDUMP --disassemble=faulty_write "$FAULTY"

buildroot/output/build/ldd-c6049dc1a9e76d9a84f9b2b5c9fa704c531d6945/misc-modules/faulty.ko:     file format elf64-littleaarch64


Disassembly of section .text:

0000000000000000 <faulty_write>:
   0:   d2800001        mov     x1, #0x0                        // #0
   4:   d2800000        mov     x0, #0x0                        // #0
   8:   d503233f        paciasp
   c:   d50323bf        autiasp
  10:   b900003f        str     wzr, [x1]
  14:   d65f03c0        ret

Disassembly of section .plt:

Disassembly of section .text.ftrace_trampoline:
```
We can see that the instruction `b900003f` corresponds to `str xzr, [x1]`, which means it is trying to store the value of register xzr into the memory address pointed to by register x1 stroing 0.


```
$OBJDUMP -Sl --disassemble=faulty_write "$FAULTY"

buildroot/output/build/ldd-c6049dc1a9e76d9a84f9b2b5c9fa704c531d6945/misc-modules/faulty.ko:     file format elf64-littleaarch64


Disassembly of section .text:

0000000000000000 <faulty_write>:
faulty_write():
/buildroot/output/build/ldd-c6049dc1a9e76d9a84f9b2b5c9fa704c531d6945/misc-modules/faulty.c:53

ssize_t faulty_write (struct file *filp, const char __user *buf, size_t count,
                loff_t *pos)
{
        /* make a simple fault by dereferencing a NULL pointer */
        *(int *)0 = 0;
   0:   d2800001        mov     x1, #0x0                        // #0
/buildroot/output/build/ldd-c6049dc1a9e76d9a84f9b2b5c9fa704c531d6945/misc-modules/faulty.c:55
        return 0;
}
   4:   d2800000        mov     x0, #0x0                        // #0
/buildroot/output/build/ldd-c6049dc1a9e76d9a84f9b2b5c9fa704c531d6945/misc-modules/faulty.c:51
{
   8:   d503233f        paciasp
/buildroot/output/build/ldd-c6049dc1a9e76d9a84f9b2b5c9fa704c531d6945/misc-modules/faulty.c:55
}
   c:   d50323bf        autiasp
/buildroot/output/build/ldd-c6049dc1a9e76d9a84f9b2b5c9fa704c531d6945/misc-modules/faulty.c:53
        *(int *)0 = 0;
  10:   b900003f        str     wzr, [x1]
/buildroot/output/build/ldd-c6049dc1a9e76d9a84f9b2b5c9fa704c531d6945/misc-modules/faulty.c:55
}
  14:   d65f03c0        ret

Disassembly of section .plt:

Disassembly of section .text.ftrace_trampoline:
```

Then we can find the line in the faulty.c file that caused the Oops error is `*(int *)0 = 0;`. It is trying to write to the memory address 0.


```
example debug configuration to build the kernel with debug information:
CONFIG_SYSVIPC=y
CONFIG_POSIX_MQUEUE=y
CONFIG_NO_HZ_IDLE=y
CONFIG_HIGH_RES_TIMERS=y
CONFIG_TASKSTATS=y
CONFIG_MEMCG=y
CONFIG_BLK_CGROUP=y
CONFIG_CPUSETS=y
CONFIG_CGROUP_DEVICE=y
CONFIG_CGROUP_CPUACCT=y
CONFIG_SCHED_AUTOGROUP=y
CONFIG_PROFILING=y
CONFIG_ARCH_VEXPRESS=y
CONFIG_COMPAT=y
CONFIG_ACPI=y
# CONFIG_GCC_PLUGINS is not set
CONFIG_MODULES=y
CONFIG_MODULE_UNLOAD=y
CONFIG_BLK_DEV_BSGLIB=y
CONFIG_BINFMT_MISC=y
CONFIG_TRANSPARENT_HUGEPAGE=y
CONFIG_NET=y
CONFIG_PACKET=y
CONFIG_PACKET_DIAG=y
CONFIG_UNIX=y
CONFIG_NET_KEY=y
CONFIG_INET=y
CONFIG_IP_MULTICAST=y
CONFIG_IP_ADVANCED_ROUTER=y
CONFIG_BRIDGE=m
CONFIG_NET_SCHED=y
CONFIG_VSOCKETS=y
CONFIG_PCI=y
CONFIG_PCI_HOST_GENERIC=y
CONFIG_DEVTMPFS=y
CONFIG_DEVTMPFS_MOUNT=y
CONFIG_FW_CFG_SYSFS=y
CONFIG_FW_CFG_SYSFS_CMDLINE=y
CONFIG_VIRTIO_BLK=y
CONFIG_BLK_DEV_SD=y
CONFIG_CHR_DEV_SG=y
CONFIG_SCSI_CONSTANTS=y
CONFIG_SCSI_LOGGING=y
CONFIG_SCSI_SCAN_ASYNC=y
CONFIG_SCSI_VIRTIO=y
CONFIG_ATA=y
CONFIG_NETDEVICES=y
CONFIG_DUMMY=y
CONFIG_MACVLAN=y
CONFIG_VIRTIO_NET=y
CONFIG_NLMON=y
CONFIG_INPUT_EVDEV=y
CONFIG_SERIAL_AMBA_PL011=y
CONFIG_SERIAL_AMBA_PL011_CONSOLE=y
CONFIG_VIRTIO_CONSOLE=y
CONFIG_HW_RANDOM=y
CONFIG_HW_RANDOM_VIRTIO=y
CONFIG_TCG_TPM=y
CONFIG_TCG_TIS=y
CONFIG_DRM=y
CONFIG_DRM_VIRTIO_GPU=y
CONFIG_FB=y
CONFIG_RTC_CLASS=y
CONFIG_RTC_DRV_PL031=y
CONFIG_VIRTIO_PCI=y
CONFIG_VIRTIO_INPUT=y
CONFIG_VIRTIO_MMIO=y
CONFIG_VIRTIO_MMIO_CMDLINE_DEVICES=y
CONFIG_MAILBOX=y
CONFIG_PL320_MBOX=y
CONFIG_ARM_SMMU_V3=y
CONFIG_EXT4_FS=y
CONFIG_FUSE_FS=y
CONFIG_VIRTIO_FS=y
CONFIG_OVERLAY_FS=y
CONFIG_TMPFS=y
CONFIG_TMPFS_POSIX_ACL=y
CONFIG_PRINTK_TIME=y
CONFIG_DYNAMIC_DEBUG=y
CONFIG_DEBUG_KERNEL=y
CONFIG_DEBUG_INFO_DWARF_TOOLCHAIN_DEFAULT=y
CONFIG_DEBUG_FS=y
# CONFIG_FTRACE is not set
```