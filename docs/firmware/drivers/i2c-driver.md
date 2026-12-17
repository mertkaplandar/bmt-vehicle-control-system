# `I2C_Driver` (`I2C_Drv`) — Alt Seviye I2C Sürücüsü

**Dosyalar:** `fw/Drivers/User_Drivers/Inc/I2C_Driver.h`,
`fw/Drivers/User_Drivers/Src/I2C_Driver.c`

## 1. Sorumluluk / Kapsam

- HAL I2C üzerine **master işlem kuyruğu** (16 giriş) ve **slave modu** desteği
  sağlar (`I2C_Driver.h:28-34,97-100`).
- Hız kademeleri: `I2C_SPEED_STANDARD` 100 kHz, `I2C_SPEED_FAST` 400 kHz,
  `I2C_SPEED_FAST_PLUS` 1 MHz (`I2C_Driver.h:40-46`).
- Master API'leri: transmit, receive, mem read, mem write
  (`I2C_Driver.h:137-150`); callback `void (*)(bool ok, void *arg)`.
- Slave: adres eşleşmeleri, olay callback'i, TX tamponu ve RX ring tamponu
  (`I2C_Driver.h:61-69,102-107`).
- DMA opsiyonu derleme zamanı `I2C_DRV_USE_DMA` ile seçilir, varsayılan **0**
  (IT modu) (`I2C_Driver.h:12-14`; `I2C_Driver.c` içindeki `#if` blokları).
  **Not:** `I2C_DRV_USE_DMA=1` modu callback çakışmaları ve DMA stream paylaşımı
  nedeniyle şu an desteklenmiyor; belgelerde göz ardı edilmeli.
- Statik kullanıcı TX tampon alanı: 3 örnek × 16 kuyruk × 128 B
  (`I2C_Driver.c:19-22`).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Örnek | Pinler | `.ioc` hız | Kullanım |
|---|---|---|---|
| I2C1 | PB6 SCL, PB7 SDA (`.ioc:234-237`) | 100 kHz | `main.c:204-217`, J10 |
| I2C2 | PB10 SCL, PB11 SDA (`.ioc:219-222`) | 100 kHz | U3 AT24CS64 EEPROM; **tek handle: `eeprom_at24_handle.i2c_drv`** (`main.c:220`) |
| I2C3 | PA8 SCL, PC9 SDA (`.ioc:215-218`) | 100 kHz | `main.c:204-217`, J11 |

- **DMA:** `.ioc`'ta I2C DMA tanımı yoktur; sürücü varsayılan IT modundadır
  (`I2C_DRV_USE_DMA=0`).
- **Kesmeler:** `stm32f4xx_it.c:356-429` I2C1/2/3 EV ve ER handler'ları;
  I2C1 `i2c1_drv`, I2C2 `eeprom_at24_handle.i2c_drv`, I2C3 `i2c3_drv` kullanır.
  **İkinci `HAL_I2C_EV/ER_IRQHandler` çağrıları kaldırıldı**; yalnız
  `I2C_Drv_EV/ER_IRQHandler` çağırılır.
- **Handle registry:** `s_drv_registry[3]` I2C1/2/3 örneklerini handle'a eşler;
  HAL callback'leri `prv_FindDrv(hi2c)` üzerinden doğru handle'ı bulur
  (`I2C_Driver.c:24-59`). `prv_RegisterDrv` her `I2C_Drv_Init` çağrısında slotu
  ezer (`I2C_Driver.c:43-50`).
- **NVIC:** `.ioc`'ta I2C EV/ER kesmeleri yok; `main.c:204-217` (USER CODE 2)
  `HAL_NVIC_SetPriority` + `HAL_NVIC_EnableIRQ` ile I2C1/2/3 EV+ER etkinleştirildi.

## 3. Arayüzler ve Veri Akışı

| API (`I2C_Driver.h:127-176`) | Davranış |
|---|---|
| `I2C_Drv_Init(drv, hi2c)` | Yapıyı sıfırlar, `hi2c` atar, registry'ye kaydeder (`I2C_Driver.c:103-132`) |
| `I2C_Drv_DeInit(drv)` | Registry'den düşürür, kaynakları bırakır (`I2C_Driver.c` ilgili bölüm) |
| `I2C_Drv_SetSpeed(drv, speed)` | `ClockSpeed`/duty ayarlar, `HAL_I2C_Init` (`I2C_Driver.c:158-176`) |
| `I2C_Drv_Master_{Transmit,Receive,MemRead,MemWrite}` | İşi kritik bölgede `mq[]` kuyruğuna ekler; callback/arg saklar (`I2C_Driver.c:303-476`) |
| `I2C_Drv_Process(drv)` | `need_recover` ise `I2C_Drv_Recover`, değilse kuyruktan iş çıkarıp `prv_StartMasterTransfer` başlatır (`I2C_Driver.c:532-559`) |
| `I2C_Drv_EV_IRQHandler` / `ER_IRQHandler` | İçinde `HAL_I2C_EV/ER_IRQHandler(drv->hi2c)` çağırır (`I2C_Driver.c:565-581`) |
| `I2C_Drv_Slave_Config`, `Slave_Enable/Disable`, `Slave_Transmit` | Slave yapılandırma/etkinleştirme/gönderim (`I2C_Driver.h:130-133,168`) |
| `I2C_Drv_Recover`, `FlushRx`, `RxAvailable`, `Read`, `GetStats` | Kurtarma, RX ring ve istatistik (`I2C_Driver.c:914-994`) |

**Master akışı:**
1. Uygulama `I2C_Drv_Master_*` çağırır → iş tanımı `drv->mq[mq_head]`'e yazılır,
   `mq_head` ilerler (`I2C_Driver.c` kuyruk ekleme bölümü).
2. `I2C_Drv_Process(drv)` ana döngüde çağrılır; `need_recover` varsa
   `I2C_Drv_Recover(drv)`, yoksa `prv_MqDequeue` ile işi alır, `tx_busy=true`
   yapar ve `prv_StartMasterTransfer(drv, &xfer)` çağırır
   (`I2C_Driver.c:532-559`).
3. IT modunda HAL kesme tabanlı transfer başlar; mem read'de yazma+repeated start
   +okuma deseni uygulanır (`I2C_Driver.c:303-476`).
4. Tamamlanmada `HAL_I2C_MasterTxCpltCallback` / `MasterRxCpltCallback` /
   `MemTxCpltCallback` / `MemRxCpltCallback` → `prv_MasterTxComplete` /
   `prv_MasterRxComplete`: `mq_tail`'deki iş tamamlanır, `tx_busy=false`,
   istatistik güncellenir, kullanıcı callback'i `(true, arg)` ile çağrılır
   (`I2C_Driver.c:588-677`).
5. Hata callback'i: `HAL_I2C_ErrorCallback` hata bitlerine göre sayaç artırır;
   `BERR`, `ARLO`, `OVR`, `DMA`, `TIMEOUT` için `need_recover=true`;
   `AF` (NACK) sadece sayılır. `tx_busy` ise kuyruk başındaki iş callback'i
   `(false, arg)` ile tamamlanır (`I2C_Driver.c:683-752`).

**Slave akışı:** `slave_cb(event, data, len, arg)` olayları
`I2C_EV_TX_REQUEST`, `RX_REQUEST`, `TX_DONE`, `RX_DONE`, `LISTEN_DONE`
(`I2C_Driver.h:61-69`). RX baytları `rx_ring[256]` ring'ine yazılır
(`I2C_Driver.c:758` civarı); `I2C_Drv_Slave_Transmit` TX tamponunu başlatır
(`I2C_Driver.c:996-1006`).

## 4. Durum Makinesi / Zamanlama / Hata

- **Bayraklar:** `tx_busy`, `need_recover`, `is_slave_mode`, `mq_head`,
  `mq_tail` (`I2C_Driver.h:97-115`).
- **Kritik bölge:** kuyruk ve state erişimleri PRIMASK korumalı
  (`I2C_Driver.c:65-75` ve ilgili bloklar).
- **Kurtarma:** `I2C_Drv_Recover` → `HAL_I2C_Master_Abort_IT`,
  `__HAL_I2C_CLEAR_FLAG(BERR|ARLO|OVR|AF)`, `tx_busy=false`,
  `need_recover=false`, `recoveries++`, `__HAL_I2C_ENABLE` (`I2C_Driver.c:914-936`).
- **Zamanlama:** Sürücü içinde zaman aşımı yoktur; HAL hata bitleri
  (`HAL_I2C_ERROR_TIMEOUT`) ve `HAL_GetTick()` üst katman/timer bazlı kullanıma
  bırakılmıştır. `I2C_Drv_Process` ana döngüden düzenli çağrılmalıdır.
- **İstatistik (`I2C_DrvStats_t`, `I2C_Driver.h:71-84`):** `rx_bytes`, `tx_bytes`,
  `rx_errors`, `tx_errors`, `arbitration_lost`, `nack_errors`, `bus_errors`,
  `overrun_errors`, `timeout_errors`, `recoveries`.

## 5. Entegrasyon Bulguları (Doğrulandı)

1. **Çift HAL IRQ çağrısı çözüldü:** `stm32f4xx_it.c:356-429` I2C1/2/3 EV/ER
   handler'ları artık **yalnız** `I2C_Drv_EV/ER_IRQHandler(drv)` çağırır;
   ikinci `HAL_I2C_EV/ER_IRQHandler(&hi2cX)` çağrıları kaldırıldı.
   `I2C_Drv_EV/ER_IRQHandler` içinde `HAL_I2C_EV/ER_IRQHandler(drv->hi2c)`
   çağrılır (`I2C_Driver.c:565-581`). Tek kaynak, tek callback akışı.
2. **I2C2 tek handle:** `i2c2_drv` kaldırıldı (`main.h:61`, `main.c`); I2C2'nin
   tek `I2C_DrvHandle_t` örneği `eeprom_at24_handle.i2c_drv`'dir.
   `EEPROM_AT24_Init` → `I2C_Drv_Init(&dev->i2c_drv, hi2c2)` (`EEPROM_AT24.c:20`).
   `main.c` ana döngüsünde `EEPROM_AT24_Process(&eeprom_at24_handle)` çağrılır,
   `I2C_Drv_Process(&i2c2_drv)` yok.
3. **DMA derleme dalı (`I2C_DRV_USE_DMA=1`):** `I2C_Driver.c` içinde
   `#if I2C_DRV_USE_DMA` bloğu (`:489-506,776-790,1008-1209`) mevcuttur ancak
   varsayılan `0`'dır. Bu blokta HAL callback'lerinin tekrar tanımlandığı
   (çakışma riski), DMA stream handler'ları (`DMA1_Stream0/7` SPI3 ile paylaşımlı),
   `hdma_i2c*_rx/tx` tanımlı olmadığı için **DMA modu desteklenmiyor** olarak
   kabul edilmeli. Belgelerde `I2C_DRV_USE_DMA=0` (IT modu) baz alınır.
4. **NVIC etkinleştirme:** `main.c:204-217` (USER CODE 2) içinde I2C1/2/3
   EVENT ve ERROR IRQ'ları `HAL_NVIC_SetPriority(..., 1U, 0U)` +
   `HAL_NVIC_EnableIRQ` ile etkinleştirildi. `.ioc` NVIC'siz; kodda açılır.
5. **`I2C_Drv_Init` içeriği:** Yalnız handle kaydı yapar (`I2C_Driver.c:103-132`);
   `HAL_I2C_Init` CubeMX `MX_I2C*_Init` tarafından çağrılır.
   `EEPROM_AT24_Init` içinde `I2C_Drv_SetSpeed(..., I2C_SPEED_STANDARD)` çağrısı
   `HAL_I2C_Init`'i yeniden çalıştırır (`EEPROM_AT24.c:21`).
6. **TX tampon yaşam süresi:** Master TX verileri `s_mq_tx_buf` içine kopyalanır
   (`I2C_Driver.c:22` ve kuyruk ekleme); kullanıcı tamponu kuyruk tamamlanana
   kadar kullanılabilir.

## 6. Açık Sorular

- Slave modu kullanılacak mı; kullanılmayacaksa slave kodu/ring'i kapsam dışı
  bırakılabilir mi? `[DOĞRULANMALI]`
- `I2C_DRV_USE_DMA=1` gelecekte desteklenecek mi; desteklenecekse callback
  çakışmaları ve DMA stream paylaşımı yeniden tasarlanmalı. `[DOĞRULANMALI]`
- `main.h` içindeki `#if I2C_DRV_USE_DMA` DMA handle `extern` bildirimleri
  (satır 63-70) kullanılmadıkça boş kalır; temizlenmeli mi? `[DOĞRULANMALI]`
