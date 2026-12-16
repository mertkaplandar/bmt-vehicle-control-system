# BMT Hidrocar AKS — Dokümantasyon Dizini

Bu dizin, `fw/` (STM32CubeIDE firmware) ve `hw/` (KiCad 10 donanım) projelerinin
kanıta dayalı Türkçe dokümantasyonudur.

> **Kanıt kuralı:** Tüm pin/periferik/register/zamanlama ifadeleri kaynak dosyaya
> satır numarasıyla, `.ioc` dosyasına veya KiCad dosyasına dayandırılır.
> Doğrulanamayan noktalar `[DOĞRULANMALI]` etiketiyle işaretlenir.

## İçerik

| Yol | Kapsam |
|---|---|
| [`hardware/pinmap.md`](hardware/pinmap.md) | MCU pinleri, netler, konnektörler (KiCad netlist + `.ioc` + `main.h`) |
| [`hardware/bom.md`](hardware/bom.md) | `hw/exports/bom.csv` özeti (77 satır / 136 parça) |
| [`hardware/board-notes.md`](hardware/board-notes.md) | Kart katmanları, besleme, arayüzler, donanım-yazılım uyumsuzlukları |
| [`firmware/architecture.md`](firmware/architecture.md) | Katmanlar, bağımlılıklar, init sırası, ana döngü, kesme haritası |
| [`firmware/drivers/can-driver.md`](firmware/drivers/can-driver.md) | `CAN_Driver` düşük seviye sürücü |
| [`firmware/drivers/uart-driver.md`](firmware/drivers/uart-driver.md) | `UART_Driver` (`UartRaw`) düşük seviye sürücü |
| [`firmware/drivers/spi-driver.md`](firmware/drivers/spi-driver.md) | `SPI_Driver` (`SpiRaw`) düşük seviye sürücü |
| [`firmware/drivers/i2c-driver.md`](firmware/drivers/i2c-driver.md) | `I2C_Driver` (`I2C_Drv`) düşük seviye sürücü |
| [`firmware/modules/hmi-display.md`](firmware/modules/hmi-display.md) | `HMI_Display` üst katman |
| [`firmware/modules/can-router.md`](firmware/modules/can-router.md) | `CAN_Router` üst katman |
| [`firmware/modules/eeprom-at24.md`](firmware/modules/eeprom-at24.md) | `EEPROM_AT24` üst katman |
| [`firmware/modules/lora-com.md`](firmware/modules/lora-com.md) | `LoRa_Com` (E22) üst katman |
| [`firmware/modules/sd-tools.md`](firmware/modules/sd-tools.md) | `SD_Tools` + `user_diskio` FATFS köprüsü |
| [`firmware/modules/sd-logger.md`](firmware/modules/sd-logger.md) | `SD_Logger` ve `fatfs.c` zaman tabanı |
| [`firmware/decisions/`](firmware/decisions/) | ADR-0001 … ADR-0006 mimari karar kayıtları |
| [`firmware/lora-com-protocol.md`](firmware/lora-com-protocol.md) | E22 LoRa paket protokolü (mevcut spesifikasyon) |
| [`ref/`](ref/) | Datasheet / kullanım kılavuzu / RM PDF'leri |

## Yardımcı betikler (`scripts/`)

| Betik | Kullanım |
|---|---|
| `scripts/export-docs.ps1` | `kicad-cli sch export bom/pdf` ile `hw/exports/bom.csv` ve `hw/exports/schematic.pdf` üretir |
| `scripts/verify-move.ps1` | `fw/` dosyalarını karantinadaki orijinal proje kopyasıyla SHA256 karşılaştırır |
| `scripts/build-fw.ps1` | IDE'nin ürettiği `fw/Debug/makefile`'ı hazırsa komut satırından derler (resmi doğrulama yine CubeIDE Debug build'dir) |

## Hızlı başlangıç

- **Hedef MCU:** STM32F407VGT6 (LQFP100), HSE 25 MHz → SYSCLK 168 MHz
  (`fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc`, `fw/Core/Src/main.c:260-299`).
- **Firmware kökü:** `fw/` doğrudan STM32CubeIDE proje köküdür; `.cproject` yolları
  bu köke göredir. CubeMX üretimi dosyalarda el değişikliği yalnız
  `/* USER CODE BEGIN/END */` bloklarında yapılır.
- **Doğrulama:** Tek gerçek doğrulama STM32CubeIDE içinde `fw/` **Debug build** ve
  hedef donanım testidir; host testi / CI yoktur (`AGENTS.md`).
- **Yeniden üretilen çıktılar:** `hw/exports/bom.csv` ve `hw/exports/schematic.pdf`
  `scripts/export-docs.ps1` ile `kicad-cli` kullanılarak üretilir.

## Bilinen statik bulgular (özet)

Ayrıntılar ilgili modül notlarında ve `firmware/architecture.md` "Entegrasyon
Bulguları" bölümündedir. Hepsi statik kod incelemesi sonucudur ve hedefte
doğrulanmalıdır (`[DOĞRULANMALI]`):

1. **UART4 / LoRa hattı:** `.ioc`'ta UART4 için DMA ve NVIC UART4 kesmesi yok;
   `stm32f4xx_it.c` içinde `UART4_IRQHandler` yok; HAL UART TX/Error callback'leri
   yalnız `HMI_Display` (USART2) hattına yönlendirilmiş (`main.c:976-984`).
2. **SPI3 / SD:** `SpiRaw_*Callback` fonksiyonları hiçbir `HAL_SPI_*` callback'inden
   çağrılmıyor; `SD_Tools` zaman aşımına kadar bekliyor olabilir.
3. **I2C:** `stm32f4xx_it.c` EV/ER kesmeleri `HAL_I2C_*_IRQHandler`'ı iki kez çağırıyor;
   `I2C_DRV_USE_DMA=1` dalında sembol çakışmaları var; I2C2 için iki ayrı handle aynı
   registry'yi paylaşıyor.
4. **EEPROM_AT24:** `verify_after_write=true` (main.c:206) ile doğrulama akışında
   `verify_buffer[0]`'ın okunan veriyle ezilmesi ve döngüye girme riski.
