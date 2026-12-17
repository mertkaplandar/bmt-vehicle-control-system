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

## Bilinen statik bulgular (özet) — **çoğu çözüldü**

Ayrıntılar ilgili modül notlarında ve `firmware/architecture.md` "Entegrasyon
Bulguları" bölümündedir. Hepsi statik kod incelemesi sonucudur ve hedefte
doğrulanmalıdır (`[DOĞRULANMALI]` = donanım/kullanıcı kararı gerektiren):

1. **LoRa / USART1 (çözüldü):** LoRa modülü **USART1** (PA9/PA10, J13.4/J13.5)
   üzerindedir; UART4 (PA0/PA1, J4) ayrı konnektördür. USART1 DMA yok → `UartRaw`
   IT modunda çalışır (`HAL_UART_Receive_IT`/`Transmit_IT`). `USART1_IRQHandler`
   `stm32f4xx_it.c:434-437`, NVIC `main.c:230` etkinleştirildi. Callback
   yönlendirmesi `main.c:1005-1020` hem `HMI_Display` hem `UartRaw`'a. Baud 9600
   `main.c:224-228` ayarlandı (E22 REG0=0x62 uyumu **donanımda onaylandı**).

2. **SPI3 / SD (çözüldü):** `main.c:1022-1040` `HAL_SPI_*Callback` →
   `SpiRaw_*Callback(&g_spi, hspi)`. `SD_Tools.c:38-42` dummy tamponlarla
   `tx=NULL`/`rx=NULL` düzeltildi. SPI3 prescaler /4 = **10.5 MHz** (eski yorum
   21 MHz düzeltildi).

3. **I2C (çözüldü):** `stm32f4xx_it.c` I2C1/2/3 EV/ER handler'ları **yalnız**
   `I2C_Drv_EV/ER_IRQHandler` çağırır (ikinci HAL çağrısı kaldırıldı). I2C2 için
   tek handle `eeprom_at24_handle.i2c_drv`; `i2c2_drv` kaldırıldı. NVIC
   `main.c:204-217` kodla etkinleştirildi. `I2C_DRV_USE_DMA=1` dalı callback
   çakışmaları nedeniyle **desteklenmiyor**; IT modu baz alınır.

4. **EEPROM_AT24 (çözüldü):** `verify_len` + `verify_phase` eklendi; `verify_buffer[0]`
   veri/uzunluk çakışması giderildi; doğrulama döngüsü `verify_phase` ile engellendi.
   Read WP kontrolü kaldırıldı (yalnız yazma/silme kilitlenir).

5. **FATFS zaman tabanı (çözüldü):** `FatFS_TimeTick()` `main.c:265` ana döngüde
   çağrılıyor; `get_fattime()` gerçek takvim (yıl/ay/gün, artık yıl) döndürüyor.

6. **Açık / Donanım onayı gerekenler (kullanıcı kararlarıyla çözüldü):**
   - PC13 INT_LED: Şu an bağlı değil, ileride LED eklenecek (bağsız kalabilir).
   - PD10 LORA_AUX: `GPIO_Input` olarak değiştirildi (E22 busy çıkışı okunacak).
   - ADC konnektörler: `.ioc` ile uyuşuyor (etiket farkı cosmetic).
   - EEPROM WP pini: GND'ye çekili — yazma koruması **yok**, `InitWithWP` kullanılmayacak.
   - SD kart: Klasik micro SD (SDHC) hedef; CSD çalışma anında teyit edilecek.
   - E22 9600 8N1: Donanımda onaylandı (`REG0=0x62`).
   - SPI3 10.5 MHz: SD kart ile çalışırken osiloskop ile doğrulanacak.
   - SD_Logger: Henüz entegre edilmedi; driver/katmanlar tamamlandıktan sonra `main.c`'ye eklenecek.