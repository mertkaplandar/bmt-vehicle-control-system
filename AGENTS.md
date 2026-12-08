# AGENTS.md

## Project shape
- STM32CubeIDE/CubeMX bare-metal C firmware for STM32F407VGT6 (Cortex-M4, HSE 25 MHz -> 168 MHz), HAL FW_F4 V1.28.3, GNU Tools for STM32 14.3.rel1. There is no README, host build, test suite, or CI.
- `BMT_Hidrocar_AKS_STM32F407VGT6.ioc` defines pins/peripherals. `Core/` and `Drivers/STM32F4xx_HAL_Driver/` are CubeMX-generated: keep hand-written code inside `USER CODE ...` blocks or regeneration will erase it.
- Entry point is `Core/Src/main.c`; `main()` initializes all peripherals and currently has an empty `while(1)`. `Core/Src/stm32f4xx_it.c` has only the USART2 peripheral IRQ; `Core/Src/stm32f4xx_hal_msp.c` owns pin/IRQ/DMA setup.

## Custom code that is not wired up yet
- `Drivers/User_Drivers/{Inc,Src}/CAN_Driver.*` and `UART_Driver.*` are compiled by the project but are not called from `main()`.
- `CAN_Driver.c` defines the HAL CAN callbacks itself (FIFO0/1, TX mailbox 0/1/2, error). Do not add duplicate `HAL_CAN_*Callback` definitions elsewhere. `can_driver_init()` reinitializes CAN1 to 875 kbps and activates notifications, overriding generated `MX_CAN1_Init()` timing. `can_send_frame()` is nonblocking: call `can_process_tx()` (or rely on the TX interrupt) to drain queued frames; `can_receive_frame()` drains the RX ring.
- The `.ioc`/MSP setup enables only the USART2 IRQ and no USART DMA. `UartRaw_Init()` requires `huart->hdmarx`, so it fails until DMA RX (circular) is enabled in CubeMX for the chosen UART. To use it, call `UartRaw_Process()` from the main loop, route the UART IRQ to `UartRaw_IRQHandler()`, and forward TX-complete/error callbacks.

## Build, flash, and git
- Build the Debug configuration in STM32CubeIDE and flash/debug with `BMT_Hidrocar_AKS_STM32F407VGT6 Debug.launch` (ST-LINK, SWD, connect-under-reset, flash verify). A clean Debug build is the only verification step.
- `Debug/makefile` and its `subdir.mk` files are generated and embed absolute `C:\Users\mertk\...` paths; do not hand-edit them or expect them to work on another machine. Regenerate from the IDE after configuration changes.
- `.gitignore` only ignores `/.settings/`; `Debug/*.o`, `.d`, `.elf`, `.map`, and `.list` artifacts are tracked. Builds dirty the tree, so keep generated artifacts out of unrelated source diffs.
