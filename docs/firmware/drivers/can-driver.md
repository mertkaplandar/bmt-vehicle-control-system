# `CAN_Driver` — Alt Seviye CAN Sürücüsü

**Dosyalar:** `fw/Drivers/User_Drivers/Inc/CAN_Driver.h`,
`fw/Drivers/User_Drivers/Src/CAN_Driver.c`

## 1. Sorumluluk / Kapsam

- HAL CAN üzerine **kesme tabanlı RX ring buffer** (64 çerçeve,
  `CAN_Driver.h:8-10`), **TX ring buffer** (32 çerçeve, `CAN_Driver.h:12-14`),
  istatistik ve bloklamayan bus-off kurtarma sağlar.
- Yalnız **11-bit standart ID (`0x000–0x7FF`)** ve veri/RTR çerçeveleri işler
  (`CAN_Driver.h:16-22,48-51`; `CAN_Driver.c:98-103,376-387`).
- Filtre yapılandırması için `can_config_filter_std()` (bank 0-13, IDMASK 32-bit,
  yalnız standart ID maskesi) sunar (`CAN_Driver.c:256-275`).
- Uygulama seviyesi yönlendirme/heartbeat bu sürücünün işi değildir; `CAN_Router`
  üst katmanıdır (`docs/firmware/modules/can-router.md`).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Öğe | Değer | Kanıt |
|---|---|---|
| Çevre birimi | CAN1 (`hcan1`) | `main.c:51,180,197`; `.ioc` |
| Pinler | PA11 = CAN1_RX, PA12 = CAN1_TX (AF9) | `.ioc:193-196`; `stm32f4xx_hal_msp.c:240-250` |
| Transceiver | U4 TJA1051T-3 | `hw/exports/bom.csv:76`, netlist |
| Saat | APB1 = 42 MHz | `main.c:292` (APB1 /4) |
| Bit hızı | 875 kbps (sürücü init'te ayarlar) | `CAN_Driver.c:149-154`: Prescaler=3, BS1=13TQ, BS2=2TQ, SJW=1TQ; 42 MHz / (3 × (1+13+2)) = 875 kbps |
| Kesmeler | CAN1_TX, CAN1_RX0, CAN1_RX1, CAN1_SCE → `HAL_CAN_IRQHandler(&hcan1)` | `stm32f4xx_it.c:258-309`; `.ioc:167-170` |

> `.ioc`'taki CAN1 timing satırları (`BS1=CAN_BS1_1TQ`, `BS2=CAN_BS2_1TQ`) HAL'ın
> CubeMX üretimi init'ini yansıtır; ancak `can_driver_init()` HAL_CAN_Init'i
> `configure_875k_timing_and_filter()` içinde **yeniden çağırarak** Prescaler=3,
> BS1=13TQ, BS2=2TQ değerlerini uygular (`CAN_Driver.c:147-164,200`). Çalışma
> zamanında geçerli olan sürücünün yazdığı değerlerdir.

## 3. Arayüzler ve Veri Akışı

**Public API (`CAN_Driver.h:36-51`):**

| Fonksiyon | Davranış |
|---|---|
| `can_driver_init(hcan)` | Ring/istatistik sıfırlar, 875k timing+filtre kurar, `HAL_CAN_Start` ve bildirimleri etkinleştirir (`CAN_Driver.c:185-222`) |
| `can_config_filter_std(bank, id, mask, fifo)` | Standart ID maskeli filtre (`CAN_Driver.c:256-275`) |
| `can_send_frame(id, data, dlc)` / `can_send_rtr(id, dlc)` | `send_frame_internal` (`CAN_Driver.c:224-254,277-285`) |
| `can_receive_frame(frame)` | RX ring'ten kuyruk çıkarır (`CAN_Driver.c:287-303`) |
| `can_process_tx()` | TX ring'ini boş mailbox'lere boşaltır; bus-off'ta çıkar (`CAN_Driver.c:305-328`) |
| `can_rx_available()`, `can_tx_pending()`, `can_is_bus_off()`, `can_get_stats()` | Sorgu/istatistik (`CAN_Driver.c:330-364`) |
| `can_driver_rx_fifo0/1_callback`, `tx_complete`, `error` | HAL callback yönlendirme girişleri (`CAN_Driver.c:393-432`) |

**RX akışı:** `CAN1_RX0/RX1` kesmesi → `HAL_CAN_RxFifo{0,1}MsgPendingCallback` →
`can_driver_rx_fifo*_callback` → `handle_rx_fifo()` FIFO'yu boşaltır, standart
olmayan IDE çerçevelerini atlar, `can_frame_t` doldurur (DLC clamp 8,
`timestamp=HAL_GetTick()`) → `rx_push_isr()` ring'e yazar
(`CAN_Driver.c:366-405,435-443`). Ring doluysa `rx_overrun` artar
(`CAN_Driver.c:38-49`).

**TX akışı:** `send_frame_internal()` önce `service_bus_off_nonblocking()` çağırır;
kuyruk boş ve bus-off yoksa doğrudan `transmit_hw_frame()` ile mailbox'a yazar;
aksi halde `tx_push_ring()` (kritik bölge) ile ring'e koyar
(`CAN_Driver.c:224-254,51-64,87-119`). TX mailbox boşalma kesmesi
`can_driver_tx_complete_callback` → `can_process_tx()` ile ring'i boşaltır
(`CAN_Driver.c:407-412,305-328`). `can_process_tx()` ana döngüden de çağrılabilir
(`CAN_Router_Process` içinde; `CAN_Router.c` ilgili process).

## 4. Durum Makinesi / Zamanlama / Hata

- **Durum:** Sürücü ayrı bir enum state makinesi tutmaz; bayraklar
  `s_bus_off_pending` ve `s_init_phase_active`'tir (`CAN_Driver.c:15-16`).
- **Bus-off:** `HAL_CAN_ErrorCallback` → `can_driver_error_callback`; ESR'den
  TEC/REC ve `HAL_CAN_GetError` kaydedilir, `CAN_ESR_BOFF` setse
  `s_bus_off_pending=true` (`CAN_Driver.c:414-432`). AutoBusOff etkin
  (`CAN_Driver.c:156`). `service_bus_off_nonblocking()` her TX/send yolunda:
  - `ESR.BOFF` temizlenince bayrağı/sınıfı temizler, `HAL_CAN_ResetError`,
    `bus_off_recoveries++` (`CAN_Driver.c:128-137`);
  - donanım `INAK`'ta kaldıysa `INRQ` temizleyerek çıkış sağlar
    (`CAN_Driver.c:140-144`).
- **Kritik bölgeler:** `enter_critical()`/`exit_critical()` PRIMASK korumalı;
  ring head/tail, istatistik güncellemeleri ve mailbox başlatma kritik bölgede
  (`CAN_Driver.c:24-36,51-85,115-117`).
- **Zamanlama:** Çerçeve timestamp'i `HAL_GetTick()` (`CAN_Driver.c:237,384`).
  Sürücü içinde timeout yoktur; heartbeat/zaman aşımı `CAN_Router` sorumluluğudur.
- **İstatistikler (`can_stats_t`, `CAN_Driver.h:24-34`):** `rx_count`, `tx_count`,
  `rx_overrun`, `tx_drop`, `error_count`, `bus_off_recoveries`, `last_error_code`,
  `tec`, `rec`.
- **Filtre:** Başlangıçta bank 0 IDMASK 32-bit, ID/mask tümü 0 → tüm çerçeveler
  FIFO0'a kabul edilir (`CAN_Driver.c:166-180`).

## 5. Açık Sorular

- `HAL_CAN_*Callback` fonksiyonları `CAN_Driver.c` içinde tanımlıdır
  (`CAN_Driver.c:435-463`); başka dosyada tekrar tanımlanmamalıdır. CubeMX
  yeniden üretiminde bu durum korunmalıdır `[DOĞRULANMALI]`.
- `can_send_frame` / `can_send_rtr` dönüş değeri "kuyruğa alındı" anlamına gelir,
  fiziksel gönderim tamamlanmasını garanti etmez; üst katmanlar `tx_drop` ve
  `tx_count` istatistiklerini izlemelidir.
- `can_config_filter_std` bank 0-13 aralığını kabul eder; `.ioc`'ta CAN1 filtresi
  için `SlaveStartFilterBank` ayarı yoktur; 14-27 bankları kullanılmaz
  (`[DOĞRULANMALI]` gerekirse).
- Bus-off sonrası `s_tx_ring` içindeki bekleyen çerçevelerin yeniden denenmesi
  `can_process_tx()` ile TX kesmesi veya ana döngü çağrısına bağlıdır; ana döngüde
  `can_process_tx()` doğrudan çağrılmıyor, `CAN_Router_Process()` içinden
  çağrılıp çağrılmadığı kontrol edilmelidir `[DOĞRULANMALI]`.
