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
- Statik kullanıcı TX tampon alanı: 3 örnek × 16 kuyruk × 128 B
  (`I2C_Driver.c:19-22`).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Örnek | Pinler | `.ioc` hız | Kullanım |
|---|---|---|---|
| I2C1 | PB6 SCL, PB7 SDA (`.ioc:234-237`) | 100 kHz | `main.c:201`, J10 |
| I2C2 | PB10 SCL, PB11 SDA (`.ioc:219-222`) | 100 kHz | U3 AT24CS64 EEPROM; `main.c:202,206` |
| I2C3 | PA8 SCL, PC9 SDA (`.ioc:215-218`) | 100 kHz | `main.c:203`, J11 |

- **DMA:** `.ioc`'ta I2C DMA tanımı yoktur; sürücü varsayılan IT modundadır
  (`I2C_DRV_USE_DMA=0`).
- **Kesmeler:** `stm32f4xx_it.c:356-435` I2C1/2/3 EV ve ER handler'ları; I2C1/3
  `i2c1_drv`/`i2c3_drv`, I2C2 `eeprom_at24_handle.i2c_drv` kullanır
  (`stm32f4xx_it.c:387,401`).
- **Handle registry:** `s_drv_registry[3]` I2C1/2/3 örneklerini handle'a eşler;
  HAL callback'leri `prv_FindDrv(hi2c)` üzerinden doğru handle'ı bulur
  (`I2C_Driver.c:24-59`). `prv_RegisterDrv` her `I2C_Drv_Init` çağrısında slotu
  ezer (`I2C_Driver.c:43-50`).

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

## 5. Entegrasyon Bulguları `[DOĞRULANMALI]`

1. **Çift HAL IRQ çağrısı:** `I2C_Drv_EV_IRQHandler`/`ER_IRQHandler` içinde HAL
   handler'ı çağrılır (`I2C_Driver.c:565-581`); `stm32f4xx_it.c:356-435` ise
   aynı `HAL_I2C_EV/ER_IRQHandler(&hi2cX)` fonksiyonunu bir kez daha çağırır.
   Aynı kesmede HAL'ın iki kez işlemesi hatalı durum bayrağı temizliğine/çift
   callback'e yol açabilir.
2. **I2C2 çift handle:** `main.c:202` `I2C_Drv_Init(&i2c2_drv, &hi2c2)`,
   ardından `main.c:206` `EEPROM_AT24_Init(&eeprom_at24_handle, &hi2c2, true)`
   içindeki `I2C_Drv_Init(&dev->i2c_drv, hi2c2)` çağrısı registry'nin I2C2
   slotunu EEPROM handle'ıyla ezer (`EEPROM_AT24.c:20`; `I2C_Driver.c:43-50`).
   `I2C2_EV/ER` handler'ları EEPROM handle'ını kullanır
   (`stm32f4xx_it.c:387,401`); `i2c2_drv` ise ana döngüde ayrıca process edilir
   (`main.c:231`). İki handle aynı `hi2c2`'yi paylaştığından kuyruk/state
   tutarsızlığı riski vardır.
3. **DMA derleme dalı (`I2C_DRV_USE_DMA=1`):** `I2C_Driver.c:1008-1209` bloğu
   `HAL_I2C_MasterRxCpltCallback`/`MasterTxCpltCallback`/`Mem*`/`Slave*`
   callback'lerini yeniden tanımlar (başlık yorumu `I2C_Driver.h:181-193`'e göre
   bunlar `I2C_Driver.c` içinde zaten var); `stm32f4xx_it.c:437-521` içindeki
   `DMA1_Stream0` ve `DMA1_Stream7` handler'ları SPI3 handler'larıyla,
   `hdma_i2c*_rx/tx` değişkenleri de tanımsız kalır (`main.h:63-70` yalnız
   `extern` bildirimi, tanım yok). DMA modu bu haliyle derlenmez/çalışmaz.
4. **NVIC:** `.ioc` NVIC satırlarında I2C EV/ER kesmeleri görünmüyor
   (`.ioc:166-187`); HAL I2C IT transferlerinin çalışması için CubeMX'te
   I2C1/2/3 EVENT ve ERROR kesmelerinin etkin olması gerekir. Mevcut `.ioc` ve
   `stm32f4xx_hal_msp.c`'de I2C MSP init NVIC enable içeriyor mu kontrol
   edilmeli `[DOĞRULANMALI]`.
5. **`I2C_Drv_Init` içeriği:** Yalnız handle kaydı yapar (`I2C_Driver.c:103-132`);
   `HAL_I2C_Init` CubeMX `MX_I2C*_Init` tarafından çağrılır (`main.c:181-182,191`).
   `EEPROM_AT24_Init` içinde `I2C_Drv_SetSpeed(..., I2C_SPEED_STANDARD)` çağrısı
   `HAL_I2C_Init`'i yeniden çalıştırır (`EEPROM_AT24.c:21`).
6. **TX tampon yaşam süresi:** Master TX verileri `s_mq_tx_buf` içine kopyalanır
   (`I2C_Driver.c:22` ve kuyruk ekleme bölümü); kullanıcı tamponu kuyruk
   tamamlanana kadar kullanılabilir; ancak `prv_StartMasterTransfer` çağrısında
   HAL'a hangi tamponun verildiği kontrol edilmelidir `[DOĞRULANMALI]`.

## 6. Açık Sorular

- I2C2 için tek bir handle mı kullanılacak (`i2c2_drv` ile EEPROM aynı handle'ı
  paylaşacak mı)? `[DOĞRULANMALI]`
- `stm32f4xx_it.c` içindeki ikinci `HAL_I2C_EV/ER_IRQHandler` çağrıları
  kaldırılacak mı? `[DOĞRULANMALI]`
- I2C EV/ER NVIC etkinleştirmesi `.ioc`'a eklenecek mi? `[DOĞRULANMALI]`
- Slave modu kullanılacak mı; kullanılmayacaksa slave kodu/ring'i kapsam dışı
  bırakılabilir mi? `[DOĞRULANMALI]`
- `I2C_DRV_USE_DMA=1` desteklenecek mi; desteklenecekse callback çakışmaları ve
  DMA stream paylaşımı yeniden tasarlanmalı. `[DOĞRULANMALI]`
