# AGENTS.md

Bu dosya, BMT Hidrocar AKS (araç kontrol sistemi) monorepo'sunda çalışan ajan/insanlar için
hızlı başlangıç rehberidir. Ayrıntılı ve kanıta dayalı notlar `docs/` altındadır.

## Depo yapısı

| Yol | İçerik |
|---|---|
| `fw/` | STM32CubeIDE proje kökü. `.project`, `.cproject`, `.mxproject`, `*.ioc`, `Core/`, `Drivers/`, `FATFS/`, `Middlewares/`, linker script'ler, `.launch`. |
| `hw/` | KiCad 10 proje kökü: `BMT_Hidrocar_AKS.kicad_pro/.kicad_sch/.kicad_pcb`. `hw/exports/` üretilen PDF/CSV çıktıları. |
| `docs/` | `hardware/` (pinmap, bom, board-notes), `firmware/` (architecture, `drivers/`, `modules/`, `decisions/`, `plans/`, `lora-com-protocol.md`), `ref/` (datasheet, RM, modül manual). |
| `scripts/` | Yardımcı PowerShell betikleri (taşıma doğrulama, KiCad export, derleme). |
| `STM32_Docs` dışarıda | Referans PDF'ler `docs/ref/` altına kopyalandı. |

`fw/` **Eclipse/CubeIDE proje kökü olarak kalmalıdır**: `.cproject` içindeki `../Core/Inc`,
`../Drivers/...` yolları bu köke göre çözülür. `fw/` altına proje düzeyinde dosya koymadan önce
`.cproject`'i kontrol et.

## Donanım hedefi

- MCU: STM32F407VGT6 (LQFP100, Cortex-M4F), HSE 25 MHz → SYSCLK 168 MHz (PLLM=25, PLLN=336).
- HAL: STM32Cube FW_F4 V1.28.3; CubeMX 6.18.1; proje dosyası `fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc`.
- Pin/çevre birimi tek doğruluk kaynağı `.ioc`'tur. `.ioc`'ta **etkin olan** her şey hemen
  kullanılmıyor olabilir; bazı çevre birimleri (ADC1/2/3, SPI1, USART1/3/6, I2C3) planlanan
  kullanım için açık bırakılmıştır. Kullanım iddiası için koda ve KiCad şemasına bak.
- Donanım tarafı: KiCad 10.0, tek flat A2 şema, 2 katman (F.Cu/B.Cu), rev v2.0 (2026-10-09).

## Firmware katmanları

- **CubeMX üretimi (elle düzenlemeden):** `Core/Src/main.c` içindeki `MX_*_Init`, `SystemClock_Config`,
  `Core/Src/stm32f4xx_it.c`, `Core/Src/stm32f4xx_hal_msp.c`, `Drivers/STM32F4xx_HAL_Driver/`,
  `FATFS/`, `Middlewares/`. Elle eklemeler **yalnızca `/* USER CODE BEGIN ... END */`** bloklarında;
  aksi halde `.ioc`'tan yeniden üretimde silinir.
- **Alt katman sürücüleri (`fw/Drivers/User_Drivers/{Inc,Src}`):**
  `CAN_Driver.*`, `UART_Driver.*`, `SPI_Driver.*`, `I2C_Driver.*` — ham HAL üstüne kuyruk/ring,
  durum makinesi, callback ve zaman aşımı ekler.
- **Üst katman modüller (`fw/Core/{Inc,Src}`):**
  `HMI_Display.*`, `CAN_Router.*`, `EEPROM_AT24.*`, `LoRa_Com.*`, `SD_Tools.*`, `SD_Logger.*`.
- **`main.c` bir geliştirme/demo koşumudur**, nihai uygulama akışı değil: sürücülerin çağrı
  örneklerini içerir, bazı dönüş değerleri bilinçli olarak yok sayılır (`(void)...`).
  Geliştirme sürücüler ve üst katmanlarda devam etmektedir; `main.c`'deki çağrıları nihai
  tasarım varsayma.

### Dikkat edilecek teknik noktalar (koddan doğrulandı)

- `CAN_Driver.c` HAL CAN callback'lerini (`HAL_CAN_RxFifo0/1MsgPendingCallback`, `TxMailboxComplete`,
  `ErrorCallback`) kendi tanımlar. Başka yerde tekrar tanımlamayın.
- `HMI_Display` USART2'yi kullanır; `USART2_IRQHandler` `HMI_Display_IRQHandler()` çağırır
  (`stm32f4xx_it.c`).
- `UartRaw_Init()` `huart->hdmarx` bekler. `.ioc`'ta UART4 için DMA **tanımlı değil**; LoRa hattı
  (UART4) DMA olmadan `UartRaw_Init` başarısız olabilir → `[DOĞRULANMALI]` (bkz.
  `docs/firmware/modules/lora-com.md`).
- SD kart `SPI3` + `PA15` (CS, `SD_CS_Pin` `main.h`'de elle tanımlı, `.ioc`'ta yok) üzerinden
  `FATFS/Target/user_diskio.c` ile `SpiRaw`+`SD_Tools` kullanılarak bağlanır.
- `EEPROM_AT24` I2C2 üzerinde; `I2C_Drv` I2C1/2/3 örnekleriyle kurulur. I2C DMA blokları
  `#if I2C_DRV_USE_DMA` arkasında; `.ioc`'ta I2C DMA yok.
- KiCad tarafında iç içe git geçmişi (`hw/.history/`) ve FreeRouting geçici dosyaları depoya
  girmez (`.gitignore`).

## Derleme ve doğrulama

- Tek doğrulama: **STM32CubeIDE'de `fw/` projesinin Debug build'i**. Test paketi, CI ve host
  derlemesi yok.
- `make` bu makinede PATH'te değil; `arm-none-eabi-gcc` PATH'te var. CubeIDE'nin ürettiği
  `Debug/makefile` mutlak yol gömebilir; elle düzenlemeyin, IDE'den yeniden üretin.
- `fw/Debug/`, `fw/Release/` üretilen çıktıdır; commit edilmez (`.gitignore`).
- KiCad çıktıları: `kicad-cli` (KiCad 10.0) ile `scripts/export-docs.ps1` kullanılarak
  `hw/exports/` altına üretilir.

## Dokümantasyon kuralları

- **Kanıt öncelikli:** register, pin, DMA, kesme, durum makinesi iddiaları yalnızca kaynak
  dosyadan (satır referansıyla) veya `.ioc`/KiCad dosyasından yazılır.
- Emin olunmayan / kodda görülmeyen her nokta `[DOĞRULANMALI]` etiketiyle ve
  `docs/.../` içindeki "Açık Sorular" bölümüyle işaretlenir; uydurma yapılmaz.
- Modül notları `docs/firmware/drivers/*.md` ve `docs/firmware/modules/*.md` altında; her biri
  Sorumluluk/Kapsam, Donanım/Pinler, Arayüzler/Veri Akışı, Durum Makinesi/Zamanlama/Hata,
  Açık Sorular başlıklarını içerir.
- Mimari kararlar `docs/firmware/decisions/` altında ADR olarak tutulur.

## Git

- Tek depo (monorepo), varsayılan çalışma dalı `develop`, uzak `origin`
  `github.com/mertkaplandar/bmt-vehicle-control-system`.
- Commit mesajları Conventional Commits (`feat(scope): ...`, `docs(scope): ...`, `chore(repo): ...`).
- Büyük yeniden yapılandırmalardan önce `git bundle create <yedek>.bundle --all` alınır.
