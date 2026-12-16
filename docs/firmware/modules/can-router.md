# `CAN_Router` — CAN Mesaj Yönlendirici ve Heartbeat İzleme

**Dosyalar:** `fw/Core/Inc/CAN_Router.h`, `fw/Core/Src/CAN_Router.c`
**İlgili belgeler:** `docs/firmware/modules/can-router-integration.md`,
`docs/firmware/drivers/can-driver.md`

## 1. Sorumluluk / Kapsam

- `CAN_Driver` üzerinde çalışan, **ana döngü tabanlı** 11-bit standart CAN
  çerçevelerini kayıtlı cihaz tablosuna göre tam ID eşleşmesi ile yönlendiren
  katman (`CAN_Router.c:65-128`).
- Cihaz başına opsiyonel **heartbeat / canlılık zaman aşımı** takibi:
  `ids[hb_index]` ID'li çerçeve `alive=true` yapar; `timeout_ms` boyunca gelmezse
  `on_lost`, geri gelirse `on_recovered` tetiklenir (`CAN_Router.c:95-117,130-153`).
- Yalnızca standart ID (`0x000..0x7FF`) kabul edilir; gönderim API'leri daha büyük
  ID'leri reddeder (`CAN_Router.c:10-12,168-186`).
- Maksimum cihaz sayısı `CAN_ROUTER_MAX_DEVICES=8U`; heartbeat kapalı sabiti
  `CAN_ROUTER_HB_NONE=0xFFU` (`CAN_Router.h:8-12`).
- **Kural:** `devices` tablosu ve `ids[]` dizileri statik/global ömürlü olmalıdır;
  `Init` kopyalamaz, sadece işaretçiyi saklar (`CAN_Router.c:7-9`).
- **Kural:** `Process`, callback'ler ve getter'lar **ISR-safe değildir**; kesme
  bağlamından çağrılmamalıdır (`CAN_Router.c:13-15`).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

Bu modül doğrudan donanım erişmez; `CAN_Driver` public API'sini kullanır
(`CAN_Router.h:4`). Alttaki donanım: CAN1 (PA11 RX, PA12 TX), U4 TJA1051T-3,
875 kbps (`docs/firmware/drivers/can-driver.md`; `main.c:51,180,197`).

## 3. Arayüzler ve Veri Akışı

**Veri yapıları (`CAN_Router.h:14-34`):**

| Tip / alan | Anlam |
|---|---|
| `CAN_Device_t.name` | Opsiyonel ad (`NULL` olabilir) |
| `CAN_Device_t.ids` / `id_count` | Dinlenecek standart ID listesi ve uzunluğu |
| `CAN_Device_t.hb_index` | `ids[]` içindeki heartbeat indeksi; `CAN_ROUTER_HB_NONE` kapalı |
| `CAN_Device_t.timeout_ms` | Heartbeat zaman aşımı; `0` kapalı |
| `CAN_Device_t.on_rx / on_lost / on_recovered` | Eşleşme, kayıp, geri kazanım callback'leri (`NULL` olabilir) |
| `CAN_Router_Stats_t` | `rx_dispatched`, `rx_unmatched`, `hb_losses` |

**Fonksiyonlar (`CAN_Router.h:36-43`):**

| Fonksiyon | Davranış | Kanıt |
|---|---|---|
| `CAN_Router_Init(devices, count)` | Durum+istatistik sıfırlar; `devices==NULL` ise sayı 0; `count > 8` ise 8'e kırpar | `CAN_Router.c:44-63` |
| `CAN_Router_Process()` | `can_receive_frame()` kuyruğu boşalana kadar çerçevesi `prv_dispatch`'e verir, sonra heartbeat zaman aşımlarını denetler | `CAN_Router.c:155-166` |
| `CAN_Router_Send(id, data, dlc)` | `id > 0x7FF` ise `false`, değilse `can_send_frame` | `CAN_Router.c:168-176` |
| `CAN_Router_SendRTR(id, dlc)` | `id > 0x7FF` ise `false`, değilse `can_send_rtr` | `CAN_Router.c:178-186` |
| `CAN_Router_IsAlive(dev_idx)` | Geçersiz indeks `false`; değilse `state.alive` | `CAN_Router.c:188-196` |
| `CAN_Router_GetLastSeen(dev_idx)` | Son heartbeat `HAL_GetTick()` değeri (0 = hiç) | `CAN_Router.c:198-206` |
| `CAN_Router_GetDeviceCount()` | Kayıtlı cihaz sayısı | `CAN_Router.c:208-211` |
| `CAN_Router_GetStats(out)` | İstatistik kopyası | `CAN_Router.c:213-219` |

**Yönlendirme akışı (`prv_dispatch`, `CAN_Router.c:65-128`):**
1. Her cihaz için `std_id == ids[j]` tam eşleşmesi aranır; eşleşme yoksa atlanır.
2. Eşleşmede `on_rx(i, frame)` (varsa) çağrılır — RTR çerçeveleri de veri gibi
   gelir; `frame->rtr` kontrolü callback'in sorumluluğudur (`CAN_Router.c:21-22`).
3. `prv_hb_enabled(dev)` (`ids!=NULL`, `id_count>0`, `hb_index<id_count`,
   `hb_index!=HB_NONE`) ve `std_id == ids[hb_index]` ise `last_tick=now`,
   `seen=true`, `alive=true`; daha önce `seen && !alive` ise `on_recovered(i)`
   (`CAN_Router.c:38-42,97-117`).
4. Eşleşen herhangi bir ID varsa `rx_dispatched++`, hiç yoksa `rx_unmatched++`
   (`CAN_Router.c:67-93,120-127`). Aynı cihazda birden fazla ID eşleşse bile
   `rx_dispatched` bir kez artar (döngü ilk eşleşmede `break`).

## 4. Durum Makinesi / Zamanlama / Hata

- **Durum:** `can_dev_state_t { last_tick, alive, seen }` cihaz başına, `Init`'te
  sıfırlanır (`CAN_Router.c:25-35,46`).
- **Heartbeat etkinleştirme koşulu:** `timeout_ms != 0` ve `prv_hb_enabled`; aksi
  halde kullanıcı kılavuzundaki tanıma göre liveness izlenmez, `alive` hiç `true`
  olmaz, `GetLastSeen` son heartbeat tick'ini (yoksa 0) verir (`CAN_Router.c:16-20`,
  `prv_hb_enabled` `:38-42`, kontrol `:137-140`).
- **Zamanlama:** Tüm zaman kaynağı `HAL_GetTick()`; `Process` başına bir `now`
  örneği kullanılır (`CAN_Router.c:157`). `now - last_tick >= timeout_ms` olduğunda
  `alive=false`, `hb_losses++`, `on_lost(i)` (`CAN_Router.c:142-151`).
- **Hata:** Modülün kendi hata kodu/retry mekanizması yoktur; `CAN_Driver`
  `tx_drop`, bus-off ve overrun istatistikleri alt katmanda tutulur
  (`docs/firmware/drivers/can-driver.md`).
- **Demo yapılandırması (`main.c:76-93,198`):** Tek cihaz "Motor",
  `ids={0x201,0x202}`, `hb_index=0` (0x201 heartbeat), `timeout_ms=500`;
  `on_rx` `motor_rx_count++`, `on_lost` `motor_alive=0`, `on_recovered`
  `motor_alive=1` (`main.c:957-974`). `motor_alive` doğrudan gönderim kararında
  kullanılmıyor; demo koşumda router TX yapmaz.

## 5. Açık Sorular / Doğurulan Notlar

- `CAN_Router_Process` içinden `can_process_tx()` çağrılmıyor; TX kuyruğu
  boşaltma HAL TX mailbox callback'ine (`can_driver_tx_complete_callback` →
  `can_process_tx`) bağlıdır. Bu callback tetiklenmezse TX kuyruğu ilerlemeyebilir
  `[DOĞRULANMALI]` (bkz. `docs/firmware/drivers/can-driver.md` §5).
- Router tablosu yalnız demo cihazı "Motor" içeriyor; nihai cihaz listesi (BMS,
  şarj, inverter vb.) ve ID haritası tanımlanmalıdır `[DOĞRULANMALI]`.
- `hb_index` geçerli geçersiz aralık dışında (ör. `id_count`'tan büyük) verilirse
  `prv_hb_enabled` false döner; `timeout_ms` sıfırla aynı davranış geçerlidir.
