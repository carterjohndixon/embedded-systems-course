# LAB 1: Know your Target

Purpose: Measing the constraints of an ESP32-S3 (Making Embedded Systems, ch.1).

## Part A: Cross-compiling
- `file` output for the .elf:
``` 
build/week01_constraints.elf: ELF 32-bit LSB executable, Tensilica Xtensa, version 1 (SYSV), statically linked, with debug_info, not stripped
```

This is the onboard processor of the ESP32-S3
- `file` output for /usr/bin/ls:
```
/usr/bin/ls: ELF 64-bit LSB pie executable, x86-64, version 1 (SYSV), dynamically linked, interpreter /lib64/ld-linux-x86-64.so.2, BuildID[sha1]=81b5d6f5a31252fcf5d81891d1cb248635833569, for GNU/Linux 3.2.0, stripped
```

This is the processor of my Laptop
- Running ```./build/week01_constraints.elf``` on my computer results in a format error. This is because the compiled code for the esp32 creates an executable that only the targeted process can understand. Using ```idf.py build``` compiles the code for the Xtensa LX7 CPU, not my x86-64 CPU

## Part B: Where things live
| Thing | Address | Region | Bus |
|---|---|---|---|
| const string | 0x3c028798 | External: flash | Data |
| global | 0x3fc91178 | Internal SRAM | Data |
| local | 0x3fc97500 | Internal SRAM | Data |
| heap (malloc) | 0x3fceaaec | Internal SRAM | Data |
| PSRAM | 0x3c030974 | External: PSRAM | Data |
| function | 0x42008ea4 | External: Flash | Instruction |

## Part C: Flash vs. RAM

A 50,000-byte array, `table[50000]`, declared outside `app_main`, with its
address printed so the compiler keeps it. Sizes from `idf.py size`, in bytes.

| Version             | Flash Data | Flash Code | DIRAM   | Change from baseline       |
|---------------------|-----------:|-----------:|--------:|----------------------------|
| Baseline (no table) | 39,536     | 68,850     | 51,714  |                            |
| `const {1}`         | 89,568     | 68,870     | 51,714  | +50,032 flash data, +0 RAM |
| non-const `{1}`     | 39,568     | 68,870     | 101,714 | +50,000 RAM                |
| non-const `{0}`     | 39,568     | 68,870     | 101,714 | +50,000 RAM                |

The extra +32 bytes of flash data is the printf format string, and the +20
bytes of flash code is the printf call.

`{1}` and `{0}` look the same in this table, but they aren't: `{1}` also
stores its 50,000 starting values in flash, which are copied into RAM at boot
(`.data`). `{0}` doesn't need that, because the startup code just zeroes its    
RAM (`.bss`).

What it shows:

- **const:** Doesn't affect RAM but increases the FLASH to allocate more data for that variable
- **non-const:** Allocates more RAM because those 50,000 bytes can be changed and since it can be changed this doens't change flash at all.

## Part D: Stack overflow

A task with a 4096-byte stack and a local `volatile uint8_t buf[...]`.

### 2000-byte buffer
```
start:          2552 bytes unused
after buffer: 1104 bytes unused
```
What happened: Allocated the buffer fine with plent of bytes remaining, no issues.

### 5000-byte buffer, writing only `buf[0]`
```
start:          3552 bytes unused
after buffer: 3552 bytes unused
I (819) main_task: Returned from app_main()
```
What happened: A stack overflow happens, but isn't giving an error. No error given because it allocates the 5000 bytes which causes an overflow and sets stack back to 0 where then the first index is set to 1 and continues on without being caught.

### 5000-byte buffer, filling every byte
```
start:          3552 bytes unused
after buffer: 0 bytes unused

***ERROR*** A stack overflow in task stack_test has been detected.

Backtrace: 0x4037b0e9:0x3fcea7d0 0x4037b0b1:0x3fcea7f0 0x4200ec2e:0x3fcea810 0x4037c2bb:0x3fcea890 0x4037b960:0x3fcea8b0 0x4037b956:0x00000000 |<-CORRUPTED
--- 0x4037b0e9: panic_abort at .../esp_system/panic.c:500
--- 0x4037b0b1: esp_system_abort at .../esp_system/port/esp_system_chip.c:87
--- 0x4200ec2e: vApplicationStackOverflowHook at .../freertos/FreeRTOS-Kernel/portable/xtensa/port.c:577
--- 0x4037c2bb: vTaskSwitchContext at .../freertos/FreeRTOS-Kernel/tasks.c:3698
--- 0x4037b960: _frxt_dispatch at .../freertos/FreeRTOS-Kernel/portable/xtensa/portasm.S:451
--- 0x4037b956: _frxt_int_exit at .../freertos/FreeRTOS-Kernel/portable/xtensa/portasm.S:246

Rebooting...
```
What happened: Stack over flow that is caught and produces error

Why only one of the two 5000-byte runs was caught: Because the first overflow still uses all available bytes but because it only assings the first index of the buffer to an array, it is never officially caught. This happens because while the buffer is allocated space and reaches the end of the 5000 bytes, the stack resets to 0 (overflows) and keeps happening over and over (no error).

## What I learned

1. Just because the program doesn't give an explicit error, an error/bug could still be going on. It's worth doing the extra work to analyze the code and be explicit with the intentions of your code.
2. The Flash data stores more with const than without because the flash represents data not changing where as RAM represents dating chaging during the program's duration.
3. The ESP has two busses for the program: data bus & instruction bus. The data bus is used for simply "storing data" where as instruction is also simply "a set of instructions."
