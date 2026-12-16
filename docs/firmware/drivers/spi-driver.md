# `SPI_Driver` (`SpiRaw`) — Alt Seviye SPI Sürücüsü

**Dosyalar:** `fw/Drivers/User_Drivers/Inc/SPI_Driver.h`,
`fw/Drivers/User_Drivers/Src/SPI_Driver.c`

## 1. Sorumluluk / Kapsam

- HAL SPI üzerine **DMA tabanlı asenkron transfer** (TX / RX / TXRX) sağlar;
  tamamlanma `SpiRaw_DoneCb_t` callback'i ile bildirilir
  (`SPI_Driver.h:46,77-89`).
- Yazılımsal CS yönetimi: `SPI_RAW_CS_AUTO` (her işte CS düşür/kaldır) veya
  `SPI_RAW_CS_MANUAL` (üst katman yönetir) (`SPI_Driver.h:20-24,59`;
  `SPI_Driver.c:121-124,155-158,179-182`).
- Durum makinesi: `SPI_RAW_IDLE`, `SPI_RAW_BUSY`, `SPI_RAW_FAULT`
  (`SPI_Driver.h:13-18`).
- Zaman aşımı varsayılanı 100 ms (`SPI_Driver.h:9`); `SpiRaw_Process` süre
  dolunca `SpiRaw_Abort` çağırır (`SPI_Driver.c:235-247`).
- DMA zorunluluğu: `Init` ve iş başlatma `hspi->hdmatx` ve `hspi->hdmarx` ikisinin
  de dolu olmasını şart koşar (`SPI_Driver.c:74-79,209-214`).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Öğe | Değer | Kanıt |
|---|---|---|
| Çevre birimi | SPI3 (`hspi3`) — SD kart | `main.c:58,184,650-665`; `user_diskio.c:78` |
| Pinler | PB3 SCK, PB4 MISO (pull-up), PB5 MOSI | `.ioc:223-233`; `stm32f4xx_hal_msp.c` SPI3 MSP |
| CS | PA15 (`SD_CS_Pin` = GPIOA PIN15) | `main.h:101-103`; `user_diskio.c:78` |
| DMA | RX: DMA1_Stream0, TX: DMA1_Stream7 (`.ioc:30-54`) | `.ioc` |
| Mod | Master, 2LINES, 8-bit, CPOL=Low, CPHA=1Edge, MSB first, NSS=Soft | `main.c:650-658` |
| Başlangıç prescaler | `SPI_BAUDRATEPRESCALER_128` | `main.c:657` |
| Saat | SPI3 APB1 (42 MHz) üzerinde → /128 ≈ 328 kHz başlangıç; `SD_Tools` init sonrası /4 çağırır (`SD_Tools.c:379-382`) | `main.c:292`, hesaplama |
| Kesmeler | DMA1_Stream0/7 → `HAL_DMA_IRQHandler`; SPI3 → `HAL_SPI_IRQHandler(&hspi3)` | `stm32f4xx_it.c:216-225,328-337,342-351` |

**SPI1** (PA4-PA7, J6) `.ioc`/`main.c`'de init edilir (`main.c:183`, `.ioc:207-214`)
ancak `main.c`'de kullanılmaz; DMA'sı da `.ioc`'ta yoktur. Bu sürücü örneği
yalnızca SPI3/SD için `user_diskio.c` tarafından oluşturulur.

## 3. Arayüzler ve Veri Akışı

| API (`SPI_Driver.h:68-102`) | Davranış |
|---|---|
| `SpiRaw_Init(drv, hspi, cs_port, cs_pin)` | Sıfırlar; `hspi`, CS, AUTO mod, 100 ms timeout; DMA tx+rx yoksa `false`; CS high (`SPI_Driver.c:192-218`) |
| `SpiRaw_DeInit(drv)` | `SpiRaw_Abort(false)`, CS high, IDLE (`SPI_Driver.c:220-233`) |
| `SpiRaw_Process(drv)` | BUSY ve süre dolduysa `timeouts++` + `SpiRaw_Abort(true)` (`SPI_Driver.c:235-247`) |
| `SpiRaw_Abort(drv, invoke_cb)` | Durumu/callback'i kritik bölgede kapatır, `HAL_SPI_Abort` + OVR clear ile bus kurtarma; AUTO modda CS high; istenirse `cb(drv,false)` (`SPI_Driver.c:249-289`) |
| `SpiRaw_TransmitReceiveAsync` / `TransmitAsync` / `ReceiveAsync` | `prv_StartJob` ile TX/RX/TXRX (`SPI_Driver.c:291-307`) |
| `SpiRaw_SetPrescaler(drv, p)` | IDLE ve HAL READY iken `BaudRatePrescaler` günceller + `HAL_SPI_Init` (`SPI_Driver.c:309-343`) |
| `SpiRaw_SetCsMode`, `SpiRaw_CsWrite`, `SpiRaw_SetTimeout`, `SpiRaw_IsBusy` | Yardımcılar (`SPI_Driver.c:345-379`) |
| `SpiRaw_TxRxCpltCallback`, `TxCpltCallback`, `RxCpltCallback`, `ErrorCallback` | HAL callback bağlantı noktaları; yalnız BUSY durumda işler (`SPI_Driver.c:383-423`) |

**Başlatma (`prv_StartJob`, `SPI_Driver.c:65-163`):**
1. `drv`/`hspi`/DMA tx+rx/len/argüman kontrolleri: TX veya TXRX için `tx != NULL`,
   RX veya TXRX için `rx != NULL` (`SPI_Driver.c:69-103`).
2. 2LINES master modunda salt `ReceiveAsync` reddedilir; nedeni HAL'ın MOSI'ye
   RX tamponu içeriğini yollaması (`SPI_Driver.c:94-103`, `SPI_Driver.h:81-83`).
3. Kritik bölgede BUSY değilse durum BUSY, `start_tick=HAL_GetTick()`,
   `xfers_started++` (`SPI_Driver.c:105-119`).
4. AUTO modda CS low; moda göre `HAL_SPI_Transmit_DMA` /
   `HAL_SPI_Receive_DMA` / `HAL_SPI_TransmitReceive_DMA` (`SPI_Driver.c:121-142`).
5. HAL hatası → `prv_BusRecover` (`HAL_SPI_Abort` + OVR clear) → IDLE/FAULT,
   `errors++`, AUTO ise CS high, `false` (`SPI_Driver.c:144-160`).

**Tamamlanma (`prv_Complete`, `SPI_Driver.c:165-188`):** `done_cb` yakalanır,
NULL'lanır; state `IDLE` (veya hata `FAULT`), başarıda `xfers_done++` ve
`bytes_total += xfer_len`; AUTO modda CS high callback'ten **önce** kaldırılır;
callback `cb(drv, ok)` çağrılır. Callback içinden yeni iş başlatmak güvenlidir
(`SPI_Driver.h:77-80`).

## 4. Durum Makinesi / Zamanlama / Hata

- **Durum geçişleri:** IDLE → (başlat) BUSY → (tamamlanma) IDLE / FAULT;
  timeout → `SpiRaw_Abort` → IDLE (kurtarma başarılı) veya FAULT.
- **Kritik bölge:** state/done_cb güncellemeleri PRIMASK korumalı
  (`SPI_Driver.c:7-20,105-119,149-158,256-278`).
- **Abort bloklama notu:** `SpiRaw_Abort` DMA abort nedeniyle bloklayabilir
  (başlık yorumu: tipik birkaç µs, en kötü ~25 ms; ana döngüden çağrılır, kesme
  içinden çağrılmaz — `SPI_Driver.h:73-75`). `SpiRaw_Process` içinden
  `SpiRaw_Abort(true)` çağrıldığı için timeout kurtarması ana döngüde bloklayabilir.
- **İstatistik (`SpiRaw_Stats_t`, `SPI_Driver.h:33-43`):** `xfers_started`,
  `xfers_done`, `bytes_total`, `busy_rejects`, `invalid_args`, `timeouts`,
  `errors`, `recoveries`.
- **Bellek:** TX/RX tamponları callback gelene kadar geçerli kalmalıdır; stack
  tamponu kullanılmamalıdır (`SPI_Driver.h:80`). `uint16_t len` nedeniyle tek
  transfer üst sınırı 65535 bayttır (`SPI_Driver.h:10-11`).

## 5. Entegrasyon Bulguları `[DOĞRULANMALI]`

1. **HAL callback yönlendirmesi yok:** `Core/Src` ve `Core/Inc` genelinde
   `HAL_SPI_TxRxCpltCallback`, `HAL_SPI_TxCpltCallback`, `HAL_SPI_RxCpltCallback`,
   `HAL_SPI_ErrorCallback` tanımı veya `SpiRaw_*Callback` çağrısı bulunamadı;
   yalnız `SPI_Driver.c:383-423` tanımları var. Bu haliyle DMA/SPI tamamlanması
   `prv_Complete`'e ulaşmaz; `SpiRaw_Process` timeout'a kadar bekler ve
   `SpiRaw_Abort` çağırır.
2. **`SD_Tools` NULL argümanları:** `SD_Tools.c:187` okumada `tx=NULL`,
   `SD_Tools.c:212` yazmada `rx=NULL` ile `SpiRaw_TransmitReceiveAsync` çağırır;
   `prv_StartJob` TXRX için her iki tamponu da zorunlu tutar
   (`SPI_Driver.c:87-92`) → çağrı anında `false` döner.
3. **SPI3 DMA/NVIC:** `.ioc`'ta DMA1_Stream0/7 ve NVIC'leri etkin; `SPI3_IRQn`
   etkin (`.ioc:171-174,182`).
4. **CS çakışması:** `.ioc`'ta PA15 `SPI3_NSS` işaretli (`SPI3` donanım NSS soft),
   `main.h:101-103` ile aynı pin `SD_CS_Pin` olarak kullanılıyor; `SpiRaw_Init`
   `user_diskio.c:78`'de bu pinle çağrılır.
5. **Prescaler değişimi:** `SD_Init` başlatma komutlarından sonra
   `SpiRaw_SetPrescaler(SPI_BAUDRATEPRESCALER_4)` çağırır (`SD_Tools.c:379-382`);
   bu, SPI3 için APB1 42 MHz / 4 = 10.5 MHz'e karşılık gelir (kod yorumunda
   "21 MHz" yazılıdır, hesaplama farkı `[DOĞRULANMALI]` — APB1 42 MHz varsayımıyla
   /4 = 10.5 MHz).

## 6. Açık Sorular

- `HAL_SPI_*Callback` → `SpiRaw_*Callback` yönlendirmeleri `main.c` veya
  `stm32f4xx_hal_msp.c` içine eklenecek mi? (Eklenecekse `hspi3` örneği ile
  eşleşen `SpiRaw_Handle_t` erişimi gerekir.) `[DOĞRULANMALI]`
- `SD_Tools`'un `tx=NULL`/`rx=NULL` kullanımı `SpiRaw`'a uyacak şekilde mi
  düzeltilecek, yoksa `SpiRaw_TransmitReceiveAsync`'e eksik taraf için dahili
  dummy tampon desteği mi eklenecek? `[DOĞRULANMALI]`
- `SpiRaw_Abort` içindeki `HAL_SPI_Abort` çağrısı gerçekten ~25 ms bloklayabiliyor
  mu; SD erişim gecikmesi bütçesinde kabul edilebilir mi? `[DOĞRULANMALI]`
