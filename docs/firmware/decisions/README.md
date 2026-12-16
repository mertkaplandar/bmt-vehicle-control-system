# Mimari Karar Kayıtları (ADR) Dizini

Bu dizin, mevcut plan dosyalarından ve kapalı (integrated) kod tabanından
türetilmiş karar kayıtlarını içerir. Format: Bağlam → Karar → Sonuçlar →
Alternatifler → Doğrulama/Açık Sorular.

| ADR | Konu | Kaynak |
|---|---|---|
| [ADR-0001](ADR-0001-sd-spi-driver.md) | SD kart için `SpiRaw` üzerinde ham sektör sürücüsü (`SD_Tools`) | `docs/firmware/plans/2026-12-11-sd-spi-driver.md` |
| [ADR-0002](ADR-0002-sd-spi-fatfs.md) | SD kart üzerinde FATFS (exFAT/LFN) + yazılımsal zaman damgası (`SD_Logger`) | `docs/firmware/plans/2026-12-11-sd-spi-fatfs.md` |
| [ADR-0003](ADR-0003-i2c-driver.md) | Handle tabanlı, IT/DMA seçilebilir I2C sürücüsü | `docs/firmware/plans/2026-12-12-i2c-driver.md` |
| [ADR-0004](ADR-0004-lora-e22-upper-layer.md) | LoRa E22 için `UartRaw` üzerinde paket katmanı (`LoRa_Com`) | `docs/firmware/plans/2026-12-13-lora-e22-upper-layer.md` |
| [ADR-0005](ADR-0005-can-driver-router.md) | CAN ring tamponlu alt sürücü + cihaz tabanlı yönlendirici | `CAN_Driver.c`/`CAN_Router.c` + entegrasyon belgeleri |
| [ADR-0006](ADR-0006-hmi-display-uart-layer.md) | HMI ekranı için ASCII çerçeve tabanlı katman | `HMI_Display.c` + entegrasyon belgesi |

> **Not:** Plan dosyalarında `docs/superpowers/specs/...` yollarına atıf yapan
> tasarım belgeleri (ör. `2026-12-12-i2c-driver-design.md`,
> `2026-12-13-lora-e22-upper-layer-design.md`) bu depoda bulunmamaktadır;
> içerikleri `[DOĞRULANMALI]` olarak işaretlenmiştir.

> **Statü kuralı:** Tüm ADR'ler "Kabul edildi" statüsündedir ancak yalnızca
> statik kod incelemesi ve plan belgelerine dayanır; hedef donanımda STM32CubeIDE
> Debug build + çalışma testi ile doğrulanana kadar `[DOĞRULANMALI]` maddeleri
> geçerlidir (`AGENTS.md`).
