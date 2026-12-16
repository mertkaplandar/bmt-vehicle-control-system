# ADR-0003 — Handle Tabanlı, Kesme/DMA Seçilebilir I2C Sürücüsü (`I2C_Driver`)

| Alan | Değer |
|---|---|
| Durum | Kabul edildi, **kısmen riskli** (DMA dalı derlenmiyor; çift IRQ bulgusu) `[DOĞRULANMALI]` |
| Tarih | 2026-12-12 (plan) / 2026-12-16 (ADR'ye dönüştürme) |
| Kaynak plan | `docs/firmware/plans/2026-12-12-i2c-driver.md` |
| İlgili | `docs/firmware/drivers/i2c-driver.md`, `docs/firmware/modules/eeprom-at24.md` |

## Bağlam

STM32F407VGT6 üzerinde üç I2C çevre birimi (I2C1/2/3) ve farklı hız ihtiyaçları
(100 kHz standart, 400 kHz fast, 1 MHz fast-plus) bulunur. I2C1/I2C3 harici
başlıklara (J10/J11), I2C2 ise AT24CS64 EEPROM'a (U3) bağlıdır
(`docs/hardware/pinmap.md`). Mevcut `CAN_Driver` ve `UART_Driver` handle
tabanlı, kuyruk/ring ve callback deseni izler. `.ioc`'ta I2C DMA tanımlı
değildir; IT (kesme) modu varsayılandır.

Hedef: birden çok örneği destekleyen, bloklamayan, master ve slave modlu,
IT veya derleme zamanı DMA seçilebilir tek bir I2C sürücüsü yazmak.

## Karar

1. `I2C_Driver.{h,c}` altında tekil, handle tabanlı API
   (`I2C_Drv_Init`, `I2C_Drv_Process`, `I2C_Drv_Master_*`, `I2C_Drv_Slave_*`).
2. Çalışma modu derleme zamanı makrosu `I2C_DRV_USE_DMA` ile seçilir; varsayılan
   `0` = kesme (IT) modu (`I2C_Driver.h:12-14`).
3. Master işlemleri 16 girişlik işlem kuyruğunda bekletilir; `I2C_Drv_Process`
   ana döngüde kuyruğu boşaltır (`I2C_Driver.c:303-476,532-559`).
4. Örnek eşlemesi statik `s_drv_registry[3]` ile `hi2c` → handle olarak
   yapılır; HAL callback'leri `prv_FindDrv(hi2c)` üzerinden doğru handle'ı bulur
   (`I2C_Driver.c:24-59`).
5. Hata bitlerine göre `need_recover` bayrağı set edilir; `I2C_Drv_Process`
   `I2C_Drv_Recover()` ile `HAL_I2C_Master_Abort_IT`, hata bayrağı temizliği ve
   `ENABLE` kurtarması yapar (`I2C_Driver.c:683-752,914-936`).
6. Slave modu için adres eşleşme/olay callback'leri ve 256 B RX ring tamponu
   sağlanır (`I2C_Driver.h:61-69`; `I2C_Driver.c:758-908,996-1006`).

## Sonuçlar

**Olumlu**
- Üç I2C örneği aynı API ile kullanılabilir; master işlemleri ana döngüyü
  bloklamadan kuyruğa alınır.
- Handle başına hız değişimi (`SetSpeed`), istatistik ve kurtarma bayrağı vardır.
- EEPROM gibi üst katmanlar sürücüyü sarmalar (`EEPROM_AT24.c:12-24`).

**Olumsuz / Dikkat (statik bulgular, `[DOĞRULANMALI]`)**
- **Çift HAL IRQ:** `stm32f4xx_it.c` içindeki `I2Cx_EV/ER_IRQHandler` önce
  `I2C_Drv_EV/ER_IRQHandler` (içinde `HAL_I2C_EV/ER_IRQHandler` çağırır,
  `I2C_Driver.c:565-581`), sonra aynı HAL handler'ı ikinci kez çağırır
  (`stm32f4xx_it.c:356-435`).
- **DMA dalı:** `I2C_DRV_USE_DMA=1` olduğunda `I2C_Driver.c:1008+` HAL callback
  sembollerini yeniden tanımlar; `stm32f4xx_it.c:437-521` içinde DMA stream
  handler'ları SPI3/USART2 stream'leriyle çakışır ve `hdma_i2c*` değişkenleri
  tanımlı değildir → derleme/çalışma riski.
- **I2C2 çift handle:** `main.c:202` `i2c2_drv` ve `EEPROM_AT24_Init` içindeki
  `dev->i2c_drv` (`EEPROM_AT24.c:20`) aynı `hi2c2` için iki handle oluşturur;
  registry son kaydolanı tutar (`I2C_Driver.c:43-50`).
- `.ioc`'ta I2C EV/ER NVIC kesmeleri listeli değildir; IT modunun çalışması
  için etkinleştirme teyit edilmelidir.

## Alternatifler

- **Doğrudan HAL çağrıları (blocking `HAL_I2C_Mem_Write` vb.):** basit ama
  ana döngüyü bloklar; EEPROM yazma süreleri ve çoklu cihaz kuyruğu yönetilemez.
- **DMA tabanlı sürücü:** `.ioc`'ta DMA yok ve stream çakışmaları var; ilk
  sürümde IT modu seçilmesi düşük risklidir.
- **Slave modunu kapsam dışı bırakmak:** mevcut ihtiyaç master + EEPROM; ancak
  plan slave desteğini de kapsamıştır.

## Doğrulama ve Açık Sorular

- I2C2 için hangi handle kullanılacak (`i2c2_drv` mi EEPROM içi handle mı)?
  `[DOĞRULANMALI]`
- `stm32f4xx_it.c` içindeki ikinci HAL handler çağrıları kaldırılacak mı?
  `[DOĞRULANMALI]`
- `I2C_DRV_USE_DMA` desteği korunacak mı; korunacaksa stream/handler çakışmaları
  çözülmeli. `[DOĞRULANMALI]`
- Plan dokümanında referans verilen `docs/superpowers/specs/2026-12-12-i2c-driver-design.md`
  bu depoda bulunmamaktadır `[DOĞRULANMALI]`.
- Doğrulama: STM32CubeIDE Debug build + hedef donanımda I2C tarama/EEPROM testi.
