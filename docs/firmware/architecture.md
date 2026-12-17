# Firmware Mimarisi

**Kapsam:** `fw/` altÄ±ndaki STM32F407VGT6 firmware'inin katmanlarÄ±, baÄŸÄ±mlÄ±lÄ±k
iliÅŸkileri, baÅŸlatma sÄ±rasÄ±, ana dÃ¶ngÃ¼ akÄ±ÅŸÄ±, kesme yÃ¶nlendirmesi ve entegrasyon
bulgularÄ±.

**KanÄ±t kaynaklarÄ±:** `fw/Core/Src/main.c`, `fw/Core/Src/stm32f4xx_it.c`,
`fw/Core/Src/stm32f4xx_hal_msp.c`, `fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc`,
`fw/Drivers/User_Drivers/{Inc,Src}/*`, `fw/Core/{Inc,Src}/*`, `fw/FATFS/*`.

> Bu kod tabanÄ± **geliÅŸtirme aÅŸamasÄ±ndadÄ±r**: `main.c` bir demo/entegrasyon
> koÅŸumudur, nihai uygulama akÄ±ÅŸÄ± deÄŸildir. BazÄ± Ã§aÄŸrÄ±larÄ±n dÃ¶nÃ¼ÅŸ deÄŸerleri bilinÃ§li
> olarak yok sayÄ±lÄ±r (`(void)...`, Ã¶r. `main.c:197,201-203,206`).

## 1. Katmanlar

| Katman | Konum | Ã–rnekler | Sorumluluk |
|---|---|---|---|
| CubeMX/HAL Ã¼retimi | `fw/Core/Src`, `fw/Drivers/STM32F4xx_HAL_Driver`, `fw/FATFS`, `fw/Middlewares` | `main.c` (MX init), `stm32f4xx_it.c`, `stm32f4xx_hal_msp.c` | Saat, GPIO, periferik init, kesme vektÃ¶rleri |
| Alt seviye sÃ¼rÃ¼cÃ¼ler | `fw/Drivers/User_Drivers/{Inc,Src}` | `CAN_Driver`, `UART_Driver`, `SPI_Driver`, `I2C_Driver` | HAL Ã¼zerine kuyruk/ring, durum makinesi, callback, hata kurtarma |
| Ãœst katman modÃ¼ller | `fw/Core/{Inc,Src}` | `HMI_Display`, `CAN_Router`, `EEPROM_AT24`, `LoRa_Com`, `SD_Tools`, `SD_Logger` | Uygulama protokolleri, cihaz yÃ¶netimi, dosya/log |
| FATFS kÃ¶prÃ¼sÃ¼ | `fw/FATFS/App/fatfs.c`, `fw/FATFS/Target/user_diskio.c` | `USER_Driver` | `SD_Tools` â†” FatFs diskio |
| Uygulama koÅŸumu | `fw/Core/Src/main.c:193-252` | demo init/loop | SÃ¼rÃ¼cÃ¼ ve modÃ¼lleri baÄŸlar |

## 2. BaÄŸÄ±mlÄ±lÄ±k grafiÄŸi (koddan)

```
main.c
 â”œâ”€ HMI_Display â”€â”€â–º UART_Driver (UartRaw) â”€â”€â–º HAL UART/DMA (USART2)
 â”œâ”€ CAN_Router  â”€â”€â–º CAN_Driver            â”€â”€â–º HAL CAN (CAN1)
 â”œâ”€ I2C_Drv Ã—2 (i2c1_drv, i2c3_drv) â”€â–º HAL I2C (I2C1, I2C3)
 â”œâ”€ EEPROM_AT24 â”€â”€â–º I2C_Drv (kendi i2c_drv handle'Ä±) â”€â–º HAL I2C2
 â”œâ”€ LoRa_Com    â”€â”€â–º UART_Driver (uart_raw) â”€â”€â–º HAL UART (USART1, IT modu)
 â””â”€ (FATFS) user_diskio â”€â”€â–º SPI_Driver (SpiRaw) + SD_Tools â”€â”€â–º HAL SPI3/DMA
        â–²
        â””â”€ fatfs.c (MX_FATFS_Init, USER_Driver)
```

KanÄ±t: `HMI_Display.c:200-220,331-347`; `CAN_Router.c:44-63`; `EEPROM_AT24.c:12-24,47-51`;
`LoRa_Com.c:419-460`; `user_diskio.c:38-40,73-82`; `fatfs.c:31-39`.
`SD_Logger` (`SD_Logger.c:29-67`) tanÄ±mlÄ± olmasÄ±na raÄŸmen `main.c` iÃ§inde Ã§aÄŸrÄ±lmÄ±yor
(`grep` ile `SD_Logger_` yalnÄ±zca kendi dosyalarÄ±nda).

## 3. Sistem saati ve temel yapÄ±landÄ±rma

- **MCU:** STM32F407VGT6, LQFP100.
- **HSE 25 MHz â†’ SYSCLK 168 MHz:** `main.c:273-280` PLLM=25, PLLN=336, PLLP=2;
  `main.c:288-295` AHB /1, APB1 /4 (42 MHz), APB2 /2 (84 MHz), Flash latency 5.
- **HAL:** STM32Cube FW_F4 V1.28.3 (proje `.ioc` / `AGENTS.md`).
- **Temel init (`main.c:161-192`):** `HAL_Init` â†’ `SystemClock_Config` â†’ `MX_GPIO_Init`
  â†’ `MX_DMA_Init` â†’ ADC1/2/3 â†’ CAN1 â†’ I2C1 â†’ I2C3 â†’ SPI1 â†’ SPI3 â†’ UART4 â†’ UART5 â†’
  USART1 â†’ USART2 â†’ USART3 â†’ USART6 â†’ I2C2 â†’ `MX_FATFS_Init`.

## 4. BaÅŸlatma sÄ±rasÄ± â€” kullanÄ±cÄ± kodu (`main.c:193-248`)

| SÄ±ra | SatÄ±r | Ã‡aÄŸrÄ± | Not |
|---:|---|---|---|
| 1 | 197 | `HMI_Display_Init(&huart2)` | USART2 + DMA Stream5/6 |
| 2 | 200 | `(void)can_driver_init(&hcan1)` | CAN1 timing/filtre/baÅŸlatma |
| 3 | 201 | `CAN_Router_Init(router_devices, 1)` | Cihaz: "Motor", ID 0x201/0x202, hb_index=0, timeout=500 ms |
| 4 | 204-217 | I2C1/2/3 NVIC enable + `I2C_Drv_Init(&i2c1/3_drv, &hi2c1/3)` | 2 handle (I2C2 EEPROM kullanÄ±r) |
| 5 | 220 | `EEPROM_AT24_Init(&eeprom_at24_handle, &hi2c2, true)` | Kendi iÃ§ `i2c_drv` handle'Ä±nÄ± oluÅŸturur, `verify_after_write=true` |
| 6 | 222-240 | `huart1.Init.BaudRate=9600U` + `HAL_UART_Init(&huart1)`; NVIC USART1 etkinleÅŸtir; `UartRaw_Init(&uart_raw, &huart1)` | LoRa USART1 IT modu (9600 8N1) |
| 7 | 236-240 | `E22_Init(&lora, &uart_raw, M0, M1, &cbs)` | `E22_Init` `uart->huart==NULL` kontrolÃ¼yle tekrar init etmez |
| 8 | 241 | `E22_SetHeartbeatTiming(&lora, 1000, 3000)` | 1 s periyot / 3 s timeout |
| 9 | 242 | `E22_SetEncoding(&lora, E22_ENCODING_FIXED_POINT)` | VarsayÄ±lan sabit nokta |
| 10 | 245-247 | `E22_Configure(&lora, &cfg, E22_CONFIG_PERSISTENT)` | addh=0x00, addl=0x01, netid=0x12, reg0=0x62, reg1=0x17, reg2=0x17, reg3=0x00 |
| 11 | 248 | `E22_StartHandshake(&lora)` | PING paketi |

Ä°lgili callback'ler: `hb_lost` â†’ `E22_StartHandshake` (`main.c:113-116`); `hb_restored`
boÅŸ (`main.c:117-119`); router callback'leri `main.c:986-1003`.

## 5. Ana dÃ¶ngÃ¼ (`main.c:253-281`)

```text
while (1) {
  HMI_Display_Process();           // USART2 RX parse + 500 ms TX
  CAN_Router_Process();            // CAN RX kuyruÄŸu + heartbeat

  I2C_Drv_Process(&i2c1_drv);      // I2C1 master kuyruÄŸu
  I2C_Drv_Process(&i2c3_drv);      // I2C3 master kuyruÄŸu

  FatFS_TimeTick();                // g_boot_seconds sayacÄ± (fatfs.c:100-106)
  EEPROM_AT24_Process(&eeprom_at24_handle);  // kendi iÃ§ i2c_drv'sini process eder

  UartRaw_Process(&uart_raw);      // LoRa USART1 IT TX kuyruÄŸu (E22_Process iÃ§inde de var)
  E22_Process(&lora);              // RX state machine + heartbeat + UartRaw_Process

  her >100 ms: E22_SendTelemetry(sabit demo verisi)  // main.c:274-279
}
```

## 6. Kesme (IRQ) haritasÄ±

`.ioc` NVIC etkin kesmeleri (`fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc:166-187`):
SysTick, CAN1_TX/RX0/RX1/SCE, DMA1_Stream0/5/6/7, SPI3, USART2. (I2C EV/ER ve USART1
kesmeleri `.ioc` NVIC satÄ±rlarÄ±nda listelenmemiÅŸ; `stm32f4xx_it.c`'de handler'larÄ±
vardÄ±r; **NVIC enable `main.c:204-217,229-231` USER CODE 2'de kodla aÃ§Ä±lÄ±r**.)

| IRQ | `stm32f4xx_it.c` satÄ±rÄ± | Handler davranÄ±ÅŸÄ± |
|---|---|---|
| DMA1_Stream0 | 216-225 | `HAL_DMA_IRQHandler(&hdma_spi3_rx)` |
| DMA1_Stream5 | 230-239 | `HAL_DMA_IRQHandler(&hdma_usart2_rx)` |
| DMA1_Stream6 | 244-253 | `HAL_DMA_IRQHandler(&hdma_usart2_tx)` |
| DMA1_Stream7 | 328-337 | `HAL_DMA_IRQHandler(&hdma_spi3_tx)` |
| CAN1_TX / RX0 / RX1 / SCE | 258-309 | `HAL_CAN_IRQHandler(&hcan1)` |
| USART2 | 314-323 | `HMI_Display_IRQHandler()` (IDLEâ†’`UartRaw_IRQHandler`) **ve** `HAL_UART_IRQHandler(&huart2)` |
| USART1 | 434-437 | `HAL_UART_IRQHandler(&huart1)` (LoRa IT modu) |
| SPI3 | 342-351 | `HAL_SPI_IRQHandler(&hspi3)` |
| I2C1/2/3 EV | 356-416 | `I2C_Drv_EV_IRQHandler(drv)` (yalnÄ±z; ikinci HAL Ã§aÄŸrÄ±sÄ± kaldÄ±rÄ±ldÄ±) |
| I2C1/2/3 ER | 370-429 | `I2C_Drv_ER_IRQHandler(drv)` (yalnÄ±z; ikinci HAL Ã§aÄŸrÄ±sÄ± kaldÄ±rÄ±ldÄ±) |
| DMA1_Stream0/6/2/3/4/7 (DMA I2C dalÄ±) | â€” | `#if I2C_DRV_USE_DMA` (varsayÄ±lan 0) â€” `I2C_Driver.c` iÃ§inde; `stm32f4xx_it.c`'de yok |
| SysTick | 195-204 | `HAL_IncTick()` |

> **Not:** `UART4_IRQHandler`, `USART3/6_IRQHandler`, `UART5_IRQHandler`
> handler'larÄ± `stm32f4xx_it.c`'de yoktur; `.ioc`'ta da NVIC'leri kapalÄ±dÄ±r.

## 7. HAL callback tanÄ±mlarÄ± (Ã§akÄ±ÅŸma analizi)

| Callback | TanÄ±m yeri | YÃ¶nlendirme |
|---|---|---|
| `HAL_CAN_RxFifo0/1MsgPending`, `HAL_CAN_TxMailboxComplete`, `HAL_CAN_Error` | `CAN_Driver.c:435-463` (weak override) | `hcan == &hcan1` kontrolÃ¼ ile `can_driver_*` |
| `HAL_UART_TxCpltCallback`, `HAL_UART_RxCpltCallback`, `HAL_UART_ErrorCallback` | `main.c:1005-1020` (USER CODE 4) | `HMI_Display_*Callback` + `UartRaw_*Callback` (`huart` karÅŸÄ±laÅŸtÄ±rmasÄ±yla doÄŸru handle) |
| `HAL_SPI_TxRxCplt/TxCplt/RxCplt/ErrorCallback` | `main.c:1022-1040` (USER CODE 4) | `SpiRaw_*Callback(&g_spi, hspi)` (`drv==NULL || hspi!=drv->hspi` guard) |
| `HAL_I2C_MasterTx/Rx`, `MemTx/Rx`, `ErrorCallback` | `I2C_Driver.c` (IT modu: `#if !I2C_DRV_USE_DMA` blokta) | `s_drv_registry` Ã¼zerinden `prv_FindDrv(hi2c)` |
| `HAL_I2C_SlaveTx/Rx`, Addr, Listen | `I2C_Driver.c` (IT modu: `#if !I2C_DRV_USE_DMA` blokta) | registry Ã¼zerinden slave handle |

## 8. Entegrasyon bulgularÄ± (statik inceleme + uygulanan dÃ¼zeltmeler)

AÅŸaÄŸÄ±daki maddeler **kodun mevcut hali** Ã¼zerinden Ã§Ä±karÄ±lmÄ±ÅŸtÄ±r; dÃ¼zeltmeler
uygulanmÄ±ÅŸ, kalan riskler `[DOÄRULANMALI]` ile iÅŸaretlenmiÅŸtir.

1. **LoRa / USART1 IT modu Ã§alÄ±ÅŸÄ±yor (Ã§Ã¶zÃ¼ldÃ¼):**
   - LoRa modÃ¼lÃ¼ **USART1** (PA9 TX / PA10 RX, J13.4/J13.5) Ã¼zerindedir; UART4 (PA0/PA1,
     J4) ayrÄ± bir konnektÃ¶rdÃ¼r ve LoRa iÃ§in kullanÄ±lmÄ±yor.
   - `.ioc`'ta USART1 DMA yok â†’ `UartRaw_Init` `prv_StartRxIt()` ile
     `HAL_UART_Receive_IT` baÅŸlatÄ±r (`UART_Driver.c:92-100`). Her RX byte callback'te
     ring'e push + yeniden arm.
   - `stm32f4xx_it.c:434-437` `USART1_IRQHandler` â†’ `HAL_UART_IRQHandler(&huart1)`;
     NVIC `main.c:230` etkinleÅŸtirildi.
   - Callback yÃ¶nlendirmesi `main.c:1005-1020`: `HAL_UART_TxCpltCallback`,
     `HAL_UART_RxCpltCallback`, `HAL_UART_ErrorCallback` hem `HMI_Display` hem
     `UartRaw` callback'lerine; `huart` karÅŸÄ±laÅŸtÄ±rmasÄ±yla doÄŸru handle.
   - Baud 9600: `main.c:224-228` `huart1.Init.BaudRate=9600U` + `HAL_UART_Init(&huart1)`
     (CubeMX default 115200 ezildi); E22 `E22_Configure` REG0 = 0x62 (9600 8N1).
     GerÃ§ek E22 config uyumu donanÄ±mda `[DOÄRULANMALI]`.

2. **SPI3 / SD hattÄ± callback yÃ¶nlendirmesi + dummy tampon (Ã§Ã¶zÃ¼ldÃ¼):**
   - `main.c:1022-1040` `HAL_SPI_TxRxCplt/TxCplt/RxCplt/ErrorCallback` â†’
     `SpiRaw_*Callback(&g_spi, hspi)`. `g_spi` `user_diskio.c:40` global (extern).
   - `SD_Tools.c:38-42` static dummy tamponlar `s_spi_dummy_tx[514]`,
     `s_spi_dummy_rx[514]`. `prv_SpiXferBlocking` iÃ§inde `tx=NULL` â†’ 0xFF dummy TX,
     `rx=NULL` â†’ dummy RX yÃ¶nlendirilir; `len > 514` kontrolÃ¼.

3. **I2C Ã§ift HAL IRQ Ã§aÄŸrÄ±sÄ± + tek I2C2 handle + NVIC enable (Ã§Ã¶zÃ¼ldÃ¼):**
   - `stm32f4xx_it.c:356-429` I2C1/2/3 EV/ER handler'larÄ± **yalnÄ±z**
     `I2C_Drv_EV/ER_IRQHandler(drv)` Ã§aÄŸÄ±rÄ±r; ikinci `HAL_I2C_EV/ER_IRQHandler`
     Ã§aÄŸrÄ±larÄ± kaldÄ±rÄ±ldÄ±.
   - `i2c2_drv` kaldÄ±rÄ±ldÄ±; I2C2'nin tek handle'Ä± `eeprom_at24_handle.i2c_drv`.
     `main.c` ana dÃ¶ngÃ¼sÃ¼nde `EEPROM_AT24_Process` Ã§aÄŸrÄ±lÄ±r.
   - `main.c:204-217` I2C1/2/3 EVENT+ERROR IRQ'larÄ± `HAL_NVIC_SetPriority` +
     `HAL_NVIC_EnableIRQ` ile etkinleÅŸtirildi (`.ioc`'ta yok; kodda aÃ§Ä±lÄ±r).

4. **EEPROM_AT24 doÄŸrulama akÄ±ÅŸÄ± + WP okuma (Ã§Ã¶zÃ¼ldÃ¼):**
   - `EEPROM_AT24.h:44-45` `verify_len` + `verify_phase` eklendi; `verify_buffer[0]`
     artÄ±k veri tamponu, parÃ§a uzunluÄŸu `verify_len`'de ayrÄ±.
   - `write_page_complete`/`erase_page_complete` `verify_phase=true` iken doÄŸrulama
     dalÄ±na girmez (dÃ¶ngÃ¼ korumasÄ±). `verify_complete` callback'i `verify_phase=false`
     yapÄ±p zinciri devam ettirir.
   - `EEPROM_AT24_Read` WP kontrolÃ¼ kaldÄ±rÄ±ldÄ± (`EEPROM_AT24.c:80`); "Read WP'den
     baÄŸÄ±msÄ±zdÄ±r" yorumu ile uyumlu.

5. **USART2 Ã§ift handler:** `USART2_IRQHandler` Ã¶nce `HMI_Display_IRQHandler` â†’
   `UartRaw_IRQHandler` (IDLE temizle + pull), sonra `HAL_UART_IRQHandler(&huart2)`
   (`stm32f4xx_it.c:314-323`). Her iki callback da `UartRaw_*Callback` Ã§aÄŸÄ±rÄ±r;
   `HMI_Display` kendi `s_uart` handle'Ä±nÄ±, `LoRa` kendi `uart_raw` handle'Ä±nÄ±
   kullanÄ±r; `huart` karÅŸÄ±laÅŸtÄ±rmasÄ± ile doÄŸru handle iÅŸlenir.

6. **FATFS zaman tabanÄ± (Ã§Ã¶zÃ¼ldÃ¼):**
   - `FatFS_TimeTick()` `main.c:265` ana dÃ¶ngÃ¼sÃ¼ne eklendi; `g_boot_seconds`
     `HAL_GetTick()`'ten 1 saniyede bir artar (`fatfs.c:100-106`).
   - `get_fattime()` gerÃ§ek takvim (yÄ±l/ay/gÃ¼n/saat/dakika/saniye, artÄ±k yÄ±l
     destekli) dÃ¶ndÃ¼rÃ¼r (`fatfs.c:48-96`).

7. **SD_Logger baÄŸlÄ± deÄŸil (aÃ§Ä±k durum):** `SD_Logger_Init/Write/Close`
   `main.c`'den Ã§aÄŸrÄ±lmÄ±yor; `MX_FATFS_Init` sadece `USER_Driver`'Ä± baÄŸlar.
   Entegrasyon kararÄ± henÃ¼z verilmedi; dokÃ¼mantasyonda aÃ§Ä±k durum olarak iÅŸaretli.

8. **Demolar:** `main.c:274-279` her 100 ms sabit telemetri yollar; gerÃ§ek Ã¶lÃ§Ã¼m
   kaynaÄŸÄ± yoktur. ADC/LED/buton/rÃ¶le kullanÄ±mÄ± yoktur.

9. **DMA/I2C `.ioc` uyumu:** `.ioc`'ta I2C DMA yok ve `I2C_DRV_USE_DMA=0`
   (`I2C_Driver.h:12-14`); IT modu kullanÄ±lÄ±r. DMA derleme dalÄ± (`#if
   I2C_DRV_USE_DMA` bloklarÄ±) callback Ã§akÄ±ÅŸmalarÄ± ve tanÄ±msÄ±z DMA handle'larÄ±
   nedeniyle **desteklenmiyor**; belgelerde IT modu baz alÄ±nÄ±r.

## 9. AÃ§Ä±k Sorular (KullanÄ±cÄ± kararlarÄ±yla Ã§Ã¶zÃ¼ldÃ¼ â€” 2026-12-17)

1. **PC13 INT_LED** netlist'te baÄŸsÄ±z; ileride LED eklenecek, ÅŸu an boÅŸ bÄ±rakÄ±ldÄ±.
2. **PD10 LORA_AUX** `GPIO_Input` olarak deÄŸiÅŸtirildi (E22 busy Ã§Ä±kÄ±ÅŸÄ± okunacak);
   `.ioc` + `main.c` gÃ¼ncellenecek (CubeMX regenerasyonunda).
3. **ADC konnektÃ¶r etiketleri** (J14/J16/J18) `.ioc` kanallarÄ± (IN10/IN11/IN12)
   ile pinmap uyuÅŸuyor; BOM etiketi farkÄ± cosmetic.
4. **EEPROM WP pini** GND'ye Ã§ekili â€” yazma korumasÄ± **pasif**; `InitWithWP`
   kullanÄ±lmayacak, `EEPROM_AT24_IsWriteProtected` her zaman `false` dÃ¶necek.
5. **SD kart** hedef: klasik micro SD (SDHC); CSD `SD_Init` sÄ±rasÄ±nda parse
   edilip `SD_GetInfo()` ile teyit edilecek.
6. **E22 9600 8N1 config** (`REG0=0x62`) donanÄ±mda onaylandÄ±.
7. **SPI3 10.5 MHz** veri hÄ±zÄ± SD kart ile Ã§alÄ±ÅŸÄ±rken osiloskop ile doÄŸrulanacak.
8. `SD_Logger` entegrasyonu ertelendi; driver/katmanlar tamamlandÄ±ktan sonra
   `main.c`'ye eklenecek (log stratejisi: boot/periyodik/hata).
