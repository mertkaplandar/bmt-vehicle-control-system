# `LoRa_Com` (E22) â€” LoRa ModÃ¼l Ãœst Katman SÃ¼rÃ¼cÃ¼sÃ¼

**Dosyalar:** `fw/Core/Inc/LoRa_Com.h`, `fw/Core/Src/LoRa_Com.c`
**Ä°lgili belgeler:** `docs/firmware/lora-com-protocol.md` (paket protokolÃ¼),
`docs/firmware/drivers/uart-driver.md`, `docs/firmware/plans/2026-12-13-lora-e22-upper-layer.md`

## 1. Sorumluluk / Kapsam

- E22-900T22D (E22 serisi) LoRa modÃ¼lÃ¼ iÃ§in **paket seviyesinde** Ã¼st katman:
  - `AA <payload> <crc8> 55` Ã§erÃ§eveleme ve CRC8 (payload baytlarÄ±nÄ±n toplamÄ± % 256)
    (`LoRa_Com.h:50-54`; `LoRa_Com.c:11-18,54-162,168-245`).
  - Mesaj tipleri: `E22_MSG_TELEMETRY=0x01`, `E22_MSG_PING=0x02`,
    `E22_MSG_CRC_ECHO=0x03` (`LoRa_Com.h:50-54`).
  - Telemetri kodlamasÄ±: `E22_ENCODING_FIXED_POINT` (Ã—100, `int16_t` LE) veya
    `E22_ENCODING_FLOAT32` (IEEE754 LE) (`LoRa_Com.c:24-48,98-125`).
  - **RX durum makinesi** (WAIT_HEADER â†’ PAYLOAD â†’ CRC â†’ FOOTER), `rx_buffer[64]`
    (`LoRa_Com.c:277-413`).
  - **Handshake (PING)**, **heartbeat (CRC_ECHO)** gÃ¶nderimi ve zaman aÅŸÄ±mÄ± ile
    otomatik yeniden baÅŸlatma (`LoRa_Com.c:462-496,502-572`).
  - **E22 register konfigÃ¼rasyonu**: M0/M1 ile config modu; `0xC0` (geÃ§ici) /
    `0xC2` (kalÄ±cÄ±) yazma, `0xC1` okuma; 10 baytlÄ±k komut/yanÄ±t (`LoRa_Com.c:631-778`).
- Alt katman: parametre olarak aldÄ±ÄŸÄ± `UartRaw_Handle_t *uart` (`LoRa_Com.h:117`).
  Dinamik bellek ayÄ±rma yoktur.
- **DoÄŸrulanan donanÄ±m:** LoRa modÃ¼lÃ¼ **USART1** (PA9 TX / PA10 RX, J13.4/J13.5)
  Ã¼zerindedir; UART4 (PA0/PA1, J4) ayrÄ± bir konnektÃ¶rdÃ¼r ve LoRa iÃ§in kullanÄ±lmaz.

## 2. KullanÄ±lan DonanÄ±m / Ã‡evre Birimleri / Pinler

| Ã–ÄŸe | DeÄŸer | KanÄ±t |
|---|---|---|
| UART | `huart1` (USART1) â€” `main.c:222-240` `UartRaw_Init(&uart_raw, &huart1)`; `E22_Init` `uart->huart==NULL` kontrolÃ¼yle tekrar init etmez | `main.c:222-240` |
| UART pinleri | PA9 TX, PA10 RX â†’ J13.4/J13.5 | `.ioc:203-206`; netlist J13.4/J13.5; `LoRa_Com.h:14-24` |
| UART ayarÄ± | 9600 8N1 â€” `main.c:224-228` `huart1.Init.BaudRate=9600U` + `HAL_UART_Init(&huart1)` (CubeMX default 115200 ezilir); E22 REG0 = 0x62 = 9600 8N1 ile uyumlu | `main.c:224-228`; `LoRa_Com.h:16-20` |
| UART DMA/NVIC | `.ioc`'ta USART1 DMA yok; **IT (kesme) modu** kullanÄ±lÄ±r (`UartRaw_Init` â†’ `HAL_UART_Receive_IT`); NVIC `USART1_IRQn` `main.c:230` etkinleÅŸtirildi; `USART1_IRQHandler` `stm32f4xx_it.c:434-437` | `.ioc`; `main.c:229-231`; `stm32f4xx_it.c:434-437` |
| M0 | `LORA_M0_GPIO_Port/Pin` â†’ PD11 | `main.c:211`; `main.h`; netlist JP5â†’J13.7 |
| M1 | `LORA_M1_GPIO_Port/Pin` â†’ PD12 | `main.c:211`; netlist JP6â†’J13.6 |
| AUX | PD10 `LORA_AUX` **`GPIO_Input`** (E22 busy Ã§Ä±kÄ±ÅŸÄ± okunacak); `LoRa_Com` henÃ¼z kullanmÄ±yor, gelecekte busy detection iÃ§in | `main.h`; `.ioc:246-249` (CubeMX regenerasyonunda gÃ¼ncellenecek) |
| ModÃ¼l baÅŸlÄ±ÄŸÄ± | J13 `Lora_E32/22/220` 1x07; netlist pin 4/5 USART1 (PA10/PA9) | `hw/exports/bom.csv`; `docs/hardware/pinmap.md` Â§2 |
| M0/M1 yÃ¶nÃ¼ | `GPIO_Output`, baÅŸlangÄ±Ã§ seviyesi `RESET (0)` | `main.c:924,944-949`; `LoRa_Com.c:450-452` |

## 3. ArayÃ¼zler ve Veri AkÄ±ÅŸÄ±

**Veri yapÄ±larÄ± (`LoRa_Com.h:60-138`):** `E22_Encoding_t`, `E22_ConfigMode_t`
(`TEMPORARY=0x00`, `PERSISTENT=0x01`), `E22_RxState_t`, `E22_Telemetry_t`
(`timestamp`, `vehicle_speed`, `battery_temp`, `tank_temp`, `battery_voltage`),
`E22_Config_t` (`addh/addl/netid/reg0..3/crypt`), `E22_Stats_t`, `E22_Callbacks_t`,
`E22_Handle_t`.

**Public API (`LoRa_Com.h:155-237`):**

| Fonksiyon | DavranÄ±ÅŸ | KanÄ±t |
|---|---|---|
| `E22_Init(h, uart, m0, m1, callbacks)` | SÄ±fÄ±rlar; varsayÄ±lan `FIXED_POINT`, 1000 ms periyot, 3000 ms timeout; M0/M1 dÃ¼ÅŸÃ¼rÃ¼r; `UartRaw_Init(uart, uart->huart)` Ã§aÄŸÄ±rÄ±r | `LoRa_Com.c:419-460` |
| `E22_Process(h)` | `UartRaw_Process`, `e22_rx_process`, heartbeat timeout â†’ `hb_lost` + `E22_StartHandshake`, periyodik `E22_SendHeartbeat` | `LoRa_Com.c:462-496` |
| `E22_StartHandshake(h)` | Link durumunu sÄ±fÄ±rlar, PING paketi gÃ¶nderir | `LoRa_Com.c:502-527` |
| `E22_SendHeartbeat(h)` | Son RX seq + rx_crc ile CRC_ECHO gÃ¶nderir | `LoRa_Com.c:529-550` |
| `E22_SendTelemetry(h, tel)` | Telemetri paketi gÃ¶nderir | `LoRa_Com.c:552-572` |
| `E22_Configure(h, cfg, mode)` | Config moduna geÃ§er, 10 baytlÄ±k yazma komutunu gÃ¶nderip 100 ms iÃ§inde aynÄ± cmd'li 10 bayt yanÄ±t bekler, normal moda dÃ¶ner | `LoRa_Com.c:763-778,650-697,631-648` |
| `E22_SetEncoding(h, enc)` | Kodlama modu | `LoRa_Com.c:594-600` |
| `E22_SetHeartbeatTiming(h, period, timeout)` | Zamanlama ayarÄ± | `LoRa_Com.c:602-609` |
| `E22_IsLinked` / `E22_IsHeartbeatActive` | Durum sorgu | `LoRa_Com.c:578-592` |
| `E22_GetStats` / `E22_ResetStats` | Ä°statistik kopyala/sÄ±fÄ±rla | `LoRa_Com.c:611-625` |

**Paket boyutlarÄ± (`LoRa_Com.c:54-162`):**
- TELEMETRY: FIXED_POINT payload 17 B (20 B paket), FLOAT32 payload 25 B (28 B paket).
- PING: payload 13 B (16 B paket); device_id `*(uint32_t*)0x1FFF7A10` (UID_BASE),
  fw_version 2 B placeholder `0x0000`, 6 B reserved (`LoRa_Com.c:132-145`).
- CRC_ECHO: payload 5 B (8 B paket); `orig_seq`, `orig_crc`, reserved
  (`LoRa_Com.c:251-271`).

**RX durum makinesi (`LoRa_Com.c:277-413`):**
1. `RX_WAIT_HEADER`: `0xAA` gÃ¶rÃ¼lÃ¼nce `RX_PAYLOAD`, `rx_index=0`.
2. `RX_PAYLOAD`: ilk bayt (`msg_type`) gelince `rx_expected_len` belirlenir
   (TELEMETRY 17/25, PING 13, CRC_ECHO 5); bilinmeyen tipte `rx_frame_err++` ve
   `RX_WAIT_HEADER`. `rx_index >= rx_expected_len` olunca `RX_CRC`.
3. `RX_CRC`: `rx_crc` kaydedilir â†’ `RX_FOOTER`.
4. `RX_FOOTER`: bayt `0x55` ise paket birleÅŸtirilip `e22_parse_packet` Ã§aÄŸrÄ±lÄ±r;
   baÅŸarÄ±da `rx_ok++`, `last_rx_sequence=seq`; tipine gÃ¶re iÅŸlem yapÄ±lÄ±r; deÄŸilse
   `rx_crc_err++` (parse baÅŸarÄ±sÄ±zlÄ±ÄŸÄ±) / `rx_frame_err++` (footer deÄŸilse)
   (`LoRa_Com.c:325-403`).
5. TELEMETRY alÄ±nÄ±nca `last_heartbeat_ms` gÃ¼ncellenir, heartbeat pasifse aktifleÅŸir
   ve `on_heartbeat_restored` tetiklenir; ayrÄ±ca `seq`/`rx_crc` ile CRC_ECHO yanÄ±tÄ±
   otomatik gÃ¶nderilir (`LoRa_Com.c:346-365`).
6. PING alÄ±nÄ±nca `link_established=true`, `heartbeat_active=true`, CRC_ECHO yanÄ±tÄ±
   gÃ¶nderilir (`LoRa_Com.c:367-382`).
7. CRC_ECHO alÄ±nÄ±nca `last_heartbeat_ms` gÃ¼ncellenir; pasifse heartbeat aktifleÅŸir
   ve `on_heartbeat_restored` tetiklenir (`LoRa_Com.c:384-394`).

## 4. Durum Makinesi / Zamanlama / Hata

- **Handle durumu (`LoRa_Com.h:116-138`):** `link_established`, `heartbeat_active`,
  `rx_state`, `last_heartbeat_ms`, `last_sent_heartbeat_ms`, `tx_sequence`,
  `last_rx_sequence`, RX tamponu/indeks/CRC, `stats`.
- **Zamanlama (`LoRa_Com.c:474-495`):**
  - Heartbeat timeout: `link_established && heartbeat_active` ve
    `now - last_heartbeat_ms > heartbeat_timeout_ms` â†’ `heartbeat_active=false`,
    `hb_lost++`, `on_heartbeat_lost(user_ctx)`, `E22_StartHandshake(h)`.
  - Periyodik heartbeat: `now - last_sent_heartbeat_ms > heartbeat_period_ms` â†’
    `E22_SendHeartbeat(h)` + zaman damgasÄ± gÃ¼ncelleme.
- **KonfigÃ¼rasyon modu (`LoRa_Com.c:631-648`):** `mode==0`: M1=0,M0=0 (Normal);
  aksi halde M1=1,M0=1 (Sleep/Config); her geÃ§iÅŸte `HAL_Delay(10)`. Bu, ISR
  baÄŸlamÄ±nda Ã§aÄŸrÄ±lamaz; `E22_Configure` bloklayÄ±cÄ± `HAL_Delay` iÃ§erir.
  `e22_write_registers` 100 ms'ye kadar `UartRaw_Process` + `HAL_Delay(1)` dÃ¶ngÃ¼sÃ¼
  ile yanÄ±t bekler (`LoRa_Com.c:676-696`).
- **Ä°statistik (`E22_Stats_t`, `LoRa_Com.h:100-108`):** `tx_ok`, `tx_fail`,
  `rx_ok`, `rx_crc_err`, `rx_frame_err`, `hb_lost`, `hb_restored`.
- **Hata/kenar durumlar:**
  - `E22_Init` `callbacks==NULL` ise `false` (`LoRa_Com.c:424`).
  - `e22_build_packet` bilinmeyen tip veya yetersiz tamponda 0 dÃ¶ner; Ã§aÄŸÄ±ran
    `tx_fail++` yapar (`LoRa_Com.c:54-91,515-518,538-541,560-563`).
  - `e22_rx_process` `RX_WAIT_HEADER`'da header olmayan baytlarÄ± sessizce atar.

## 5. Entegrasyon BulgularÄ± (DoÄŸrulandÄ±)

1. **USART1 IT modu Ã§alÄ±ÅŸÄ±yor:** LoRa `huart1` (USART1) Ã¼zerindedir; `.ioc`'ta
   DMA yok â†’ `UartRaw_Init` `prv_StartRxIt()` ile `HAL_UART_Receive_IT` baÅŸlatÄ±r
   (`UART_Driver.c:92-100`). RX byte callback'te ring'e push + yeniden arm edilir.
   TX `HAL_UART_Transmit_IT` ile gider.
2. **USART1 IRQ Handler + NVIC:** `stm32f4xx_it.c:434-437` `USART1_IRQHandler`
   `HAL_UART_IRQHandler(&huart1)` Ã§aÄŸÄ±rÄ±r; NVIC `main.c:230` etkinleÅŸtirildi.
3. **Callback yÃ¶nlendirmesi:** `main.c:1005-1020` `HAL_UART_TxCpltCallback`,
   `HAL_UART_RxCpltCallback`, `HAL_UART_ErrorCallback` hem `HMI_Display`
   hem `UartRaw` callback'lerine yÃ¶nlendirir; `huart` karÅŸÄ±laÅŸtÄ±rmasÄ± ile doÄŸru
   handle iÅŸlenir.
4. **Baud 9600 uyumu:** `main.c:224-228` `HAL_UART_Init(&huart1)` ile 9600 8N1
   ayarlandÄ± (CubeMX default 115200 ezildi); E22 `E22_Configure` REG0 = 0x62
   (9600 8N1) yazÄ±yor. GerÃ§ek E22 config uyumu donanÄ±mda `[DOÄRULANMALI]`.
5. **UART4 ayrÄ± konnektÃ¶r:** UART4 (PA0/PA1, J4) LoRa'da **kullanÄ±lmÄ±yor**.
   LoRa USART1 (PA9/PA10, J13.4/J13.5) Ã¼zerindedir (`.ioc` + KiCad ÅŸemasÄ± onaylÄ±).
6. **Tek `UartRaw_Init`:** `LoRa_Com.c:454-458` `uart->huart==NULL` kontrolÃ¼ eklendi;
   `main.c`'de init edilen handle `E22_Init`'e geÃ§ilir, tekrar init etmez.
7. **Tek `UartRaw_Process`:** `main.c:270` `UartRaw_Process(&uart_raw)` ve
   `E22_Process(&lora)` â†’ `LoRa_Com.c:470` `UartRaw_Process` Ã§aÄŸrÄ±lÄ±r;
   `main.c`'deki ayrÄ± Ã§aÄŸrÄ± kaldÄ±rÄ±ldÄ± (sadece `E22_Process` iÃ§inde).
8. **Demo telemetri:** `main.c:274-279` her >100 ms'de sabit deÄŸerlerle
   `E22_SendTelemetry` Ã§aÄŸÄ±rÄ±r; gerÃ§ek sensÃ¶r verisi yoktur.
9. **PING iÃ§inde `0x1FFF7A10` ham pointer eriÅŸimi** (`LoRa_Com.c:134`): UID
   word adresi STM32F4 iÃ§in geÃ§erlidir (`UID_BASE`); `volatile const`/aligned
   eriÅŸim ve endianness test edilmeli. `[DOÄRULANMALI]`
10. **`e22_read_registers` API dÄ±ÅŸa aÃ§Ä±k deÄŸil** (baÅŸlÄ±kta prototipi yok,
    `LoRa_Com.c:699` static deÄŸil ama `LoRa_Com.h`'de bildirilmemiÅŸ); kullanÄ±m
    dÄ±ÅŸÄ± bÄ±rakÄ±lmÄ±ÅŸ olabilir `[DOÄRULANMALI]`.

## 6. AÃ§Ä±k Sorular (KullanÄ±cÄ± kararlarÄ±yla Ã§Ã¶zÃ¼ldÃ¼ / tasarÄ±m kararlarÄ±)

- **E22 9600 8N1 config (`REG0=0x62`):** DonanÄ±mda **onaylandÄ±**.
- **`E22_Configure` dÃ¶nÃ¼ÅŸ deÄŸeri:** Åu an kontrol edilmiyor; entegrasyon aÅŸamasÄ±nda
  hata durumunda `Error_Handler()` veya yeniden deneme mantÄ±ÄŸÄ± eklenecek.
- **Heartbeat `period=1000 ms`, `timeout=3000 ms`:** VarsayÄ±lan kabul edildi;
  sistem testlerinde ayarlanabilir.
- **`Crc8` toplam-mod-256:** Protokol spec ile aynÄ±; kabul edilebilir.
- **`E22_StartHandshake` `tx_sequence`:** CRC_ECHO yanÄ±tÄ±nda `orig_sequence`
  echo edilir; protokol uygun.
- **AUX pini (PD10):** **`GPIO_Input` olarak deÄŸiÅŸtirildi** (E22 busy Ã§Ä±kÄ±ÅŸÄ± okunacak);
  `.ioc` + `main.h` CubeMX regenerasyonunda gÃ¼ncellenecek.
