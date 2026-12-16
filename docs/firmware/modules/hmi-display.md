# `HMI_Display` — HMI Ekran Haberleşme Modülü

**Dosyalar:** `fw/Core/Inc/HMI_Display.h`, `fw/Core/Src/HMI_Display.c`
**İlgili belgeler:** `docs/firmware/modules/hmi-display-integration.md` (kullanım kılavuzu)

## 1. Sorumluluk / Kapsam

- Ekran HMI'a **ASCII çerçeve** tabanlı iki yönlü haberleşme sağlar:
  - **TX:** `<speed,battery_voltage,battery_current,battery_temperature,charge_power,insulation_res,gear>`
    biçiminde 500 ms periyotla (varsayılan) çerçeve gönderir
    (`HMI_Display.h:9`, `HMI_Display.c:285-329,341-346`).
  - **RX:** `$battery_pct,hydrogen_pct>` biçimindeki çerçeveleri ayrıştırır; her iki
    değer 0–100 aralığında tamsayı olmalıdır (`HMI_Display.c:121-157`).
- Alt katman olarak `UartRaw_Handle_t` (`UART_Driver`) kullanır; kendi `s_uart`
  handle'ını `HMI_Display_Init` içinde başlatır (`HMI_Display.c:17,200-220`).
- Protokol paketleme/kripto yapmaz; newlib-nano `printf_float` bağımlılığı
  olmadan sabit 2 ondalıklı metin formatı üretir (`HMI_Display.c:55-90`).
- `main.c` demo koşumunda `HMI_Display_Init(&huart2)` (`main.c:194`) ve
  `HMI_Display_Process()` (`main.c:226`) çağrılır; RX callback'i kaydedilmemiştir,
  TX verisi `SetTxData` ile güncellenmez (varsayılan `gear='N'`, diğer alanlar 0).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Öğe | Değer | Kanıt |
|---|---|---|
| Çevre birimi | USART2 (`huart2`) | `main.c:194`; `.ioc` USART2 |
| Pinler | PA2 TX, PA3 RX | `.ioc:203-206`; `hw/` netlist J2.3/J2.4 |
| DMA | RX DMA1_Stream5 (circular), TX DMA1_Stream6 (normal) | `.ioc:55-74`; `main.c:787-820` |
| Kesme | `USART2_IRQHandler` → `HMI_Display_IRQHandler()` + `HAL_UART_IRQHandler(&huart2)` | `stm32f4xx_it.c:314-323`; `.ioc` NVIC |
| HAL callback | `HAL_UART_TxCpltCallback` / `HAL_UART_ErrorCallback` → `HMI_Display_*Callback` | `main.c:976-984` |
| Bant hızı | 115200 8N1 | `main.c` USART2 init (`MX_USART2_UART_Init`) |

## 3. Arayüzler ve Veri Akışı

| API (`HMI_Display.h:66-82`) | Davranış |
|---|---|
| `HMI_Display_Init(huart)` | Durum/istatistik sıfırlar, `s_uart` için `UartRaw_Init(&s_uart, huart)` çağırır (`HMI_Display.c:200-220`) |
| `HMI_Display_SetRxCallback(cb, ctx)` | Geçerli RX paketinde çağrılacak callback (`HMI_Display.c:222-226`) |
| `HMI_Display_SetFrameConfig(cfg)` | TX/RX header/footer karakterlerini değiştirir; `'\0'` alanları değiştirmez (`HMI_Display.c:228-251`) |
| `HMI_Display_SetTxData(data)` | TX veri kopyasını günceller; `gear=='\0'` ise `'N'` yapar (`HMI_Display.c:253-265`) |
| `HMI_Display_GetRxData(out)` | Geçerli paket alındıysa son RX verisini döner (`HMI_Display.c:267-276`) |
| `HMI_Display_SendNow()` | Anında TX çerçevesi kurup `UartRaw_Send` ile kuyruğa verir (`HMI_Display.c:278-329`) |
| `HMI_Display_Process()` | `UartRaw_Process`, RX ayrıştırma ve 500 ms TX zamanlayıcısı (`HMI_Display.c:331-347`) |
| `HMI_Display_GetStats(out_stats)` | TX paket/atılan, RX paket/parse hatası sayaçları (`HMI_Display.c:349-355`) |
| `HMI_Display_IRQHandler()` | `UartRaw_IRQHandler(&s_uart)` (IDLE/DMA aktarımı) (`HMI_Display.c:359-365`) |
| `HMI_Display_TxCpltCallback/ErrorCallback` | `UartRaw_TxCpltCallback/ErrorCallback` yönlendirmesi (`HMI_Display.c:367-381`) |

**Varsayılan çerçeve sabitleri (`HMI_Display.h:8-26`):** TX header `'<'`, TX footer
`'>'`, RX header `'$'`, RX footer `'>'`, TX periyodu `500U` ms.

**RX ayrıştırma durumu (`HMI_Display.c:11-15,159-196`):**
- `HMI_PARSE_WAIT_START`: `$` görülünce `HMI_PARSE_COLLECT`'e geçer, indeks sıfırlanır.
- `HMI_PARSE_COLLECT`: `>` gelene kadar karakterleri `s_rx_line[32]`'ye biriktirir;
  31 karakteri aşarsa `rx_parse_errors++` ve bekleme durumuna döner.
- `prv_HandleRxLine` (`HMI_Display.c:118-157`): tam bir virgül, iki adet 1–3 haneli
  0–100 değeri bekler; geçerliyse `last_rx_tick=HAL_GetTick()`, `valid=true`,
  `rx_packets++`, ardından `s_rx_cb(&s_rx_data, s_rx_ctx)` çağrılır.

**TX formatı (`HMI_Display.c:56-90,285-329`):** Her biri 2 ondalık basamaklı 6 float
alanı virgülle ayrılır, ardından `gear` ve `>` eklenir. `prv_AppendFixed2`: NaN → 0,
negatifler `-` önekli, mutlak değer `HMI_FLOAT_MAX_ABS = 9999999.0f` ile sınırlı.
Tampon boyutu `UART_RAW_TX_MAX_CHUNK` (128 B, `HMI_Display.c:285`).

## 4. Durum Makinesi / Zamanlama / Hata

- **Ayrıştırma durum makinesi:** 2 durum (`WAIT_START`, `COLLECT`), modül static
  değişkenlerle tek örnek (singleton) çalışır (`HMI_Display.c:17-40`).
- **Zamanlama:** `HMI_Display_Process` içinde `HAL_GetTick()` farkı `>= 500 ms`
  olduğunda `HMI_Display_SendNow()` çağrılır; `s_last_tx_tick` güncellenir
  (`HMI_Display.c:341-346`). Modülün başka timer'ı yoktur.
- **Hata durumları:**
  - Geçersiz çerçeve/alan: `s_stats.rx_parse_errors++` (`HMI_Display.c:123,133,143,186`).
  - TX çerçevesi taşması veya `UartRaw_Send` başarısızlığı: `s_stats.tx_dropped++`
    (`HMI_Display.c:299,308,317,323`).
  - `HMI_Display_Init(NULL)` veya `UartRaw_Init` başarısızlığı: `s_initialized=false`;
    `Process`/`SendNow`/IRQ kancaları erken döner (`HMI_Display.c:202-205,218-219,280-283,333-336,361-364,369-372,377-380`).
- **Kritik bölge:** Modül kendi PRIMASK kritik bölgesini kullanmaz; koruma
  `UartRaw_Send`/`UartRaw_Read` içindeki kuyruk/ring mekanizmasına dayanır.
- **İstatistik (`HMI_Stats_t`, `HMI_Display.h:55-61`):** `tx_packets`, `tx_dropped`,
  `rx_packets`, `rx_parse_errors`.

## 5. Açık Sorular

- `main.c` demo koşumunda `HMI_Display_SetRxCallback` ve `HMI_Display_SetTxData`
  çağrılmıyor; ekran RX verisi nihai uygulamada nasıl tüketilecek? `[DOĞRULANMALI]`
- Gerçek arayüz USART2 (PA2/PA3, J2) üzerinde 115200 8N1 kabul ediyor mu?
  `[DOĞRULANMALI]`
- `USART2_IRQHandler` önce `HMI_Display_IRQHandler` (IDLE bayrağını temizler) sonra
  `HAL_UART_IRQHandler(&huart2)` çağırıyor (`stm32f4xx_it.c:314-323`); aynı IRQ'da
  HAL'ın boş işlem yapması/IDLE bekleyişi hedefte doğrulanmalı `[DOĞRULANMALI]`.
- `UART_Driver.h` başlığı değişirse `UartRaw_Process(&s_uart)` `HMI_Display_Process`
  ve `E22_Process` ile iki kez çağrılabilir; USART2 hattında yalnız burada çağrılır.
