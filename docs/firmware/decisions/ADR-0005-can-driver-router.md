# ADR-0005 — CAN İçin Ring Tamponlu Alt Sürücü ve Cihaz Tabanlı Yönlendirici

| Alan | Değer |
|---|---|
| Durum | Kabul edildi (uygulama mevcut; hedef doğrulama bekliyor `[DOĞRULANMALI]`) |
| Tarih | 2026-12-16 (mevcut koddan ve entegrasyon belgelerinden türetildi) |
| İlgili | `docs/firmware/drivers/can-driver.md`, `docs/firmware/modules/can-router.md`, `docs/firmware/modules/can-router-integration.md` |

## Bağlam

STM32F407VGT6'da CAN1 (PA11 RX, PA12 TX) TJA1051T-3 transceiver (U4) üzerinden
harici CAN hatlarına bağlıdır (J12, J20, J22-J27 paralel). Sistemde birden
fazla cihaz (motor, BMS, şarj vb. planlanan) standart 11-bit ID'lerle haberleşir;
bazı cihazlar için periyodik heartbeat ve kayıp algılama gerekir.

HAL CAN callback'leri zayıf (weak) tanımlıdır ve CubeMX üretiminde `main.c`'ye
eklenir; alt sürücü seviyesinde kesme tabanlı ring ve bus-off kurtarma,
üst seviyede de cihaz tablosuna göre yönlendirme gerekir.

## Karar

1. **`CAN_Driver` (alt seviye):**
   - RX ring 64 çerçeve (`CAN_RX_RING_SIZE`), TX ring 32 çerçeve
     (`CAN_TX_RING_SIZE`); kritik bölgeler PRIMASK ile korunur
     (`CAN_Driver.h:8-14`; `CAN_Driver.c:24-36`).
   - Yalnız standart ID (0x000–0x7FF) desteklenir; FIFO0 filtre bank 0 tüm
     çerçeveleri kabul eder (`CAN_Driver.c:166-183`).
   - `can_driver_init` 875 kbps zamanlamayı (Prescaler 3, BS1 13TQ, BS2 2TQ,
     SJW 1TQ) HAL_CAN_Init'i yeniden çağırarak uygular (`CAN_Driver.c:147-164`).
   - `HAL_CAN_RxFifo0/1MsgPendingCallback`, `TxMailboxComplete`, `ErrorCallback`
     sürücü içinde tanımlanır; başka dosyada tanımlanmamalıdır
     (`CAN_Driver.c:435-463`).
   - Bloklamayan bus-off kurtarma: `s_bus_off_pending` bayrağı ve
     `service_bus_off_nonblocking()` (`CAN_Driver.c:122-145`).
2. **`CAN_Router` (üst katman):**
   - `CAN_Device_t` tablosu (statik ömür şartı) ile tam ID eşleşmeli yönlendirme;
     `on_rx`, `on_lost`, `on_recovered` callback'leri (`CAN_Router.c:4-23,65-128`).
   - Heartbeat: `ids[hb_index]` ID'si liveness'ı yeniler; `timeout_ms`
     dolunca `on_lost` (`CAN_Router.c:95-117,130-153`).
   - `CAN_Router_Process()` ana döngüde çağrılır; ISR-safe değildir
     (`CAN_Router.c:13-15,155-166`).
   - Gönderim: `CAN_Router_Send`/`SendRTR` `>0x7FF` ID'leri reddeder ve
     doğrudan `can_send_frame`/`can_send_rtr`'ye gider (`CAN_Router.c:168-186`).
3. `main.c` demo yapılandırması: tek cihaz "Motor", ID'ler `{0x201,0x202}`,
   heartbeat `0x201` (`hb_index=0`), timeout 500 ms; `on_rx` sayaç artırır,
   `on_lost`/`on_recovered` `motor_alive` bayrağını günceller
   (`main.c:76-93,197-198,957-974`).

## Sonuçlar

**Olumlu**
- RX/TX ring sayesinde ana döngü gecikmelerinde çerçeve kaybı azalır;
  overrun/drop istatistikleri izlenebilir.
- Yönlendirme tablosu yeni cihaz eklemeyi kod değişikliği olmadan (tablo
  satırı ekleyerek) mümkün kılar.
- Bus-off kurtarma bloklamaz.

**Olumsuz / Dikkat**
- `.ioc`'taki CAN1 zamanlama ayarları (1TQ/1TQ) HAL_Msp/CubeMX init'inde
  etkisiz hale gelir; sürücü timing'i ezer (`docs/firmware/drivers/can-driver.md`
  §2). `.ioc` ile tutarlılık için ya `.ioc` güncellenmeli ya da bu bilinçli
  override belgelenmelidir `[DOĞRULANMALI]`.
- Filtre tüm standart çerçeveleri FIFO0'a kabul eder; yüksek yük altında
  yazılımsal filtreleme CPU yükü yaratabilir.
- TX kuyruğu boşalması `HAL_CAN_TxMailboxCompleteCallback` → `can_process_tx()`
  veya ana döngü çağrısına bağlıdır; `CAN_Router_Process` doğrudan
  `can_process_tx` çağırmaz (`docs/firmware/drivers/can-driver.md` §5)
  `[DOĞRULANMALI]`.
- Demo router TX yapmaz; `CAN_Router_Send` gerçek akışta test edilmemiştir.

## Alternatifler

- **Doğrudan HAL CAN kullanımı (ring/router olmadan):** karmaşık protokol ve
  heartbeat yönetimini uygulama koduna dağıtır.
- **Donanım filtre bankalarıyla ID yönlendirme:** yazılımsal router tablosuna
  göre daha az CPU kullanır ancak esnek cihaz/heartbeat semantiği sağlamaz;
  ileride eklenebilir.
- **FreeRTOS görev tabanlı router:** projede RTOS kullanılmıyor (bare-metal
  super-loop); mevcut mimariyle uyumsuz.

## Doğrulama ve Açık Sorular

- Hedef CAN hattı bit hızı 875 kbps mı? `.ioc` ile sürücü timing farkı
  netleştirilmeli `[DOĞRULANMALI]`.
- Filtre bankaları cihaz ID'lerine göre özelleştirilecek mi? `[DOĞRULANMALI]`
- Nihai cihaz listesi ve ID haritası (BMS, şarj, inverter, motor) tanımlanmalı.
- Doğrulama: STM32CubeIDE Debug build + CAN analizörü ile RX/TX/heartbeat testi.
