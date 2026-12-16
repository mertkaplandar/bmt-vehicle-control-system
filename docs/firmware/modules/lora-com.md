# `LoRa_Com` (E22) — LoRa Modül Üst Katman Sürücüsü

**Dosyalar:** `fw/Core/Inc/LoRa_Com.h`, `fw/Core/Src/LoRa_Com.c`
**İlgili belgeler:** `docs/firmware/lora-com-protocol.md` (paket protokolü),
`docs/firmware/drivers/uart-driver.md`, `docs/firmware/plans/2026-12-13-lora-e22-upper-layer.md`

## 1. Sorumluluk / Kapsam

- E22-900T22D (E22 serisi) LoRa modülü için **paket seviyesinde** üst katman:
  - `AA <payload> <crc8> 55` çerçeveleme ve CRC8 (payload baytlarının toplamı % 256)
    (`LoRa_Com.h:50-54`; `LoRa_Com.c:11-18,54-162,168-245`).
  - Mesaj tipleri: `E22_MSG_TELEMETRY=0x01`, `E22_MSG_PING=0x02`,
    `E22_MSG_CRC_ECHO=0x03` (`LoRa_Com.h:50-54`).
  - Telemetri kodlaması: `E22_ENCODING_FIXED_POINT` (×100, `int16_t` LE) veya
    `E22_ENCODING_FLOAT32` (IEEE754 LE) (`LoRa_Com.c:24-48,98-125`).
  - **RX durum makinesi** (WAIT_HEADER → PAYLOAD → CRC → FOOTER), `rx_buffer[64]`
    (`LoRa_Com.c:277-413`).
  - **Handshake (PING)**, **heartbeat (CRC_ECHO)** gönderimi ve zaman aşımı ile
    otomatik yeniden başlatma (`LoRa_Com.c:462-496,502-572`).
  - **E22 register konfigürasyonu**: M0/M1 ile config modu; `0xC0` (geçici) /
    `0xC2` (kalıcı) yazma, `0xC1` okuma; 10 baytlık komut/yanıt (`LoRa_Com.c:631-778`).
- Alt katman: parametre olarak aldığı `UartRaw_Handle_t *uart` (`LoRa_Com.h:117`).
  Dinamik bellek ayırma yoktur.

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Öğe | Değer | Kanıt |
|---|---|---|
| UART | `huart4` (UART4) — `main.c:209` `UartRaw_Init(&uart_raw, &huart4)`; `E22_Init` ayrıca `UartRaw_Init(uart, uart->huart)` çağırır (`LoRa_Com.c:455`) | `main.c:209-211` |
| UART pinleri | PA0 TX, PA1 RX → J4 | `.ioc:187-190`; netlist J4.3/J4.4 |
| UART ayarı | 115200 8N1 (`MX_UART4_Init`, `main.c:688-693`) — başlık/protokol 9600 diyor (`LoRa_Com.h:14-16`) | çelişki `[DOĞRULANMALI]` |
| UART DMA/NVIC | `.ioc`'ta UART4 DMA veya NVIC `UART4_IRQn` yok → `UartRaw` RX DMA/IDLE callback eksikliği | `.ioc:30-74,166-187`; `docs/firmware/drivers/uart-driver.md` §5 |
| M0 | `LORA_M0_GPIO_Port/Pin` → PD11 | `main.c:211`; `main.h`; netlist JP5→J13.7 |
| M1 | `LORA_M1_GPIO_Port/Pin` → PD12 | `main.c:211`; netlist JP6→J13.6 |
| AUX | PD10 `LORA_AUX` tanımlı, `LoRa_Com` kullanmıyor; donanım J13.3 | `main.h`; `.ioc:246-249` |
| Modül başlığı | J13 `Lora_E32/22/220` 1x07; netlist pin 4/5 USART1 (PA10/PA9) | `hw/exports/bom.csv`; `docs/hardware/pinmap.md` §2 |
| M0/M1 yönü | `GPIO_Output`, başlangıç seviyesi `RESET (0)` | `main.c:924,944-949`; `LoRa_Com.c:450-452` |

## 3. Arayüzler ve Veri Akışı

**Veri yapıları (`LoRa_Com.h:60-138`):** `E22_Encoding_t`, `E22_ConfigMode_t`
(`TEMPORARY=0x00`, `PERSISTENT=0x01`), `E22_RxState_t`, `E22_Telemetry_t`
(`timestamp`, `vehicle_speed`, `battery_temp`, `tank_temp`, `battery_voltage`),
`E22_Config_t` (`addh/addl/netid/reg0..3/crypt`), `E22_Stats_t`, `E22_Callbacks_t`,
`E22_Handle_t`.

**Public API (`LoRa_Com.h:155-237`):**

| Fonksiyon | Davranış | Kanıt |
|---|---|---|
| `E22_Init(h, uart, m0, m1, callbacks)` | Sıfırlar; varsayılan `FIXED_POINT`, 1000 ms periyot, 3000 ms timeout; M0/M1 düşürür; `UartRaw_Init(uart, uart->huart)` çağırır | `LoRa_Com.c:419-460` |
| `E22_Process(h)` | `UartRaw_Process`, `e22_rx_process`, heartbeat timeout → `hb_lost` + `E22_StartHandshake`, periyodik `E22_SendHeartbeat` | `LoRa_Com.c:462-496` |
| `E22_StartHandshake(h)` | Link durumunu sıfırlar, PING paketi gönderir | `LoRa_Com.c:502-527` |
| `E22_SendHeartbeat(h)` | Son RX seq + rx_crc ile CRC_ECHO gönderir | `LoRa_Com.c:529-550` |
| `E22_SendTelemetry(h, tel)` | Telemetri paketi gönderir | `LoRa_Com.c:552-572` |
| `E22_Configure(h, cfg, mode)` | Config moduna geçer, 10 baytlık yazma komutunu gönderip 100 ms içinde aynı cmd'li 10 bayt yanıt bekler, normal moda döner | `LoRa_Com.c:763-778,650-697,631-648` |
| `E22_SetEncoding(h, enc)` | Kodlama modu | `LoRa_Com.c:594-600` |
| `E22_SetHeartbeatTiming(h, period, timeout)` | Zamanlama ayarı | `LoRa_Com.c:602-609` |
| `E22_IsLinked` / `E22_IsHeartbeatActive` | Durum sorgu | `LoRa_Com.c:578-592` |
| `E22_GetStats` / `E22_ResetStats` | İstatistik kopyala/sıfırla | `LoRa_Com.c:611-625` |

**Paket boyutları (`LoRa_Com.c:54-162`):**
- TELEMETRY: FIXED_POINT payload 17 B (20 B paket), FLOAT32 payload 25 B (28 B paket).
- PING: payload 13 B (16 B paket); device_id `*(uint32_t*)0x1FFF7A10` (UID_BASE),
  fw_version 2 B placeholder `0x0000`, 6 B reserved (`LoRa_Com.c:132-145`).
- CRC_ECHO: payload 5 B (8 B paket); `orig_seq`, `orig_crc`, reserved
  (`LoRa_Com.c:251-271`).

**RX durum makinesi (`LoRa_Com.c:277-413`):**
1. `RX_WAIT_HEADER`: `0xAA` görülünce `RX_PAYLOAD`, `rx_index=0`.
2. `RX_PAYLOAD`: ilk bayt (`msg_type`) gelince `rx_expected_len` belirlenir
   (TELEMETRY 17/25, PING 13, CRC_ECHO 5); bilinmeyen tipte `rx_frame_err++` ve
   `RX_WAIT_HEADER`. `rx_index >= rx_expected_len` olunca `RX_CRC`.
3. `RX_CRC`: `rx_crc` kaydedilir → `RX_FOOTER`.
4. `RX_FOOTER`: bayt `0x55` ise paket birleştirilip `e22_parse_packet` çağrılır;
   başarıda `rx_ok++`, `last_rx_sequence=seq`; tipine göre işlem yapılır; değilse
   `rx_crc_err++` (parse başarısızlığı) / `rx_frame_err++` (footer değilse)
   (`LoRa_Com.c:325-403`).
5. TELEMETRY alınınca `last_heartbeat_ms` güncellenir, heartbeat pasifse aktifleşir
   ve `on_heartbeat_restored` tetiklenir; ayrıca `seq`/`rx_crc` ile CRC_ECHO yanıtı
   otomatik gönderilir (`LoRa_Com.c:346-365`).
6. PING alınınca `link_established=true`, `heartbeat_active=true`, CRC_ECHO yanıtı
   gönderilir (`LoRa_Com.c:367-382`).
7. CRC_ECHO alınınca `last_heartbeat_ms` güncellenir; pasifse heartbeat aktifleşir
   ve `on_heartbeat_restored` tetiklenir (`LoRa_Com.c:384-394`).

## 4. Durum Makinesi / Zamanlama / Hata

- **Handle durumu (`LoRa_Com.h:116-138`):** `link_established`, `heartbeat_active`,
  `rx_state`, `last_heartbeat_ms`, `last_sent_heartbeat_ms`, `tx_sequence`,
  `last_rx_sequence`, RX tamponu/indeks/CRC, `stats`.
- **Zamanlama (`LoRa_Com.c:474-495`):**
  - Heartbeat timeout: `link_established && heartbeat_active` ve
    `now - last_heartbeat_ms > heartbeat_timeout_ms` → `heartbeat_active=false`,
    `hb_lost++`, `on_heartbeat_lost(user_ctx)`, `E22_StartHandshake(h)`.
  - Periyodik heartbeat: `now - last_sent_heartbeat_ms > heartbeat_period_ms` →
    `E22_SendHeartbeat(h)` + zaman damgası güncelleme.
- **Konfigürasyon modu (`LoRa_Com.c:631-648`):** `mode==0`: M1=0,M0=0 (Normal);
  aksi halde M1=1,M0=1 (Sleep/Config); her geçişte `HAL_Delay(10)`. Bu, ISR
  bağlamında çağrılamaz; `E22_Configure` bloklayıcı `HAL_Delay` içerir.
  `e22_write_registers` 100 ms'ye kadar `UartRaw_Process` + `HAL_Delay(1)` döngüsü
  ile yanıt bekler (`LoRa_Com.c:676-696`).
- **İstatistik (`E22_Stats_t`, `LoRa_Com.h:100-108`):** `tx_ok`, `tx_fail`,
  `rx_ok`, `rx_crc_err`, `rx_frame_err`, `hb_lost`, `hb_restored`.
- **Hata/kenar durumlar:**
  - `E22_Init` `callbacks==NULL` ise `false` (`LoRa_Com.c:424`).
  - `e22_build_packet` bilinmeyen tip veya yetersiz tamponda 0 döner; çağıran
    `tx_fail++` yapar (`LoRa_Com.c:54-91,515-518,538-541,560-563`).
  - `e22_rx_process` `RX_WAIT_HEADER`'da header olmayan baytları sessizce atar.

## 5. Entegrasyon Bulguları `[DOĞRULANMALI]`

1. **UART4 callback/DMA/IDLE eksikliği (kritik):** `.ioc`'ta UART4 DMA ve
   `UART4_IRQn` yok; `main.c:976-984` HAL UART callback'lerini yalnız
   `HMI_Display`'e yönlendiriyor; `UART_Driver.c` `UartRaw_*Callback` hiç
   çağrılmıyor. Bkz. `docs/firmware/drivers/uart-driver.md` §5. Sonuç: LoRa TX
   kuyruğu ilk chunk sonrası tıkanabilir, RX DMA/IDLE yakalanamayabilir,
   `E22_Configure` yanıt bekleyip 100 ms time-out'a düşebilir.
2. **Donanım bağlantısı:** J13.4/5 netleri USART1 (PA10/PA9) iken firmware
   UART4 (`huart4`, PA0/PA1) kullanıyor (`docs/hardware/pinmap.md` §2).
3. **Baud uyuşmazlığı:** `MX_UART4_Init` 115200 (`main.c:688`) vs başlık/protokol
   9600 (`LoRa_Com.h:14-16`, `docs/firmware/lora-com-protocol.md:14`).
4. **AUX yönü:** `.ioc/main.c` PD10 `LORA_AUX`'u `GPIO_Output` yapıyor
   (`main.c:924,944-949`); AUX tipik olarak modül çıkışıdır. Kullanılmadığı
   sürece zararsız olabilir; yine de teyit gerekir.
5. **Çift `UartRaw_Init`:** `main.c:209` ve `LoRa_Com.c:455` aynı handle için iki
   kez init çağırır; ikinci çağrı DMA'yı yeniden başlatır (RX tamponu/state
   sıfırlanır). Zararsız mı yoksa ilk init'i boşa mı çıkarıyor? `[DOĞRULANMALI]`
6. **Çift `UartRaw_Process`:** `main.c:241` ve `E22_Process` → `LoRa_Com.c:469`
   aynı `uart_raw` için her döngüde iki kez çağrılır (idempotent mi test
   edilmeli) `[DOĞRULANMALI]`.
7. **Demo telemetri:** `main.c:245-250` her >100 ms'de sabit değerlerle
   `E22_SendTelemetry` çağırır; gerçek sensör verisi yoktur.
8. **PING içinde `0x1FFF7A10` ham pointer erişimi** (`LoRa_Com.c:134`): UID
   word adresi STM32F4 için geçerlidir (`UID_BASE`); `volatile const`/aligned
   erişim ve endianness test edilmelidir. `[DOĞRULANMALI]`
9. **`e22_read_registers` API dışa açık değil** (başlıkta prototipi yok,
   `LoRa_Com.c:699` static değil ama `LoRa_Com.h`'de bildirilmemiş); kullanım
   dışı bırakılmış olabilir `[DOĞRULANMALI]`.

## 6. Açık Sorular

- E22 hangi UART'a bağlanacak (UART4 mi USART1 mi) ve baud 9600 mü 115200 mü?
  `[DOĞRULANMALI]`
- `E22_Configure(main.c:217)` dönüş değeri kontrol edilmiyor; başarısızlıkta
  davranış ne olmalı? `[DOĞRULANMALI]`
- Heartbeat `period=1000 ms`, `timeout=3000 ms` (`main.c:212`) hedef sistem için
  uygun mu? `[DOĞRULANMALI]`
- `Crc8` toplam-mod-256 basit checksum; hata tespit yetesi kabul edilebilir mi?
  `[DOĞRULANMALI]` (protokol spec ile aynı)
- `E22_StartHandshake` `tx_sequence`'i artırıyor; CRC_ECHO yanıt paketlerinde
  sequence kullanımı protokole uygun mu? `[DOĞRULANMALI]`
