# `UART_Driver` (`UartRaw`) — Alt Seviye UART Sürücüsü

**Dosyalar:** `fw/Drivers/User_Drivers/Inc/UART_Driver.h`,
`fw/Drivers/User_Drivers/Src/UART_Driver.c`

## 1. Sorumluluk / Kapsam

- HAL UART üzerine **DMA RX (256 B)** → yazılımsal ring buffer (512 B) ve
  **TX kuyruğu** (16 slot × 128 B) ekler (`UART_Driver.h:9-13,25-50`).
- IDLE hattı kesme bayrağı ile DMA pozisyonunu yazılımsal RX ring'e aktarır
  (`UART_Driver.c:37-60,248-260`).
- Hollanda tipi (handle tabanlı) API: birden fazla UART örneği için ayrı
  `UartRaw_Handle_t` (`UART_Driver.h:53-66`).
- Protokol/paketleme yapmaz; ham bayt akışı sağlar. Üst katmanlar:
  `HMI_Display` (USART2) ve `LoRa_Com` (UART4).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Örnek | Pinler | DMA | NVIC / Kesme | Kullanım |
|---|---|---|---|---|
| USART2 | PA2 TX, PA3 RX (`.ioc:203-206`) | RX: DMA1_Stream5 (circular, `.ioc:55-64`), TX: DMA1_Stream6 (normal, `.ioc:65-74`) | `USART2_IRQHandler` (`stm32f4xx_it.c:314-323`) + DMA1_Stream5/6 | `HMI_Display` (`main.c:194`) |
| UART4 | PA0 TX, PA1 RX (`.ioc:187-190`) | **`.ioc`'ta DMA tanımı yok** | **`UART4_IRQHandler` yok; NVIC UART4_IRQn `.ioc:166-187`'de yok** | `LoRa_Com` (`main.c:209`) |

- `huart->hdmarx` NULL olduğunda `prv_PullDmaToSwRx()` güvenli şekilde döner
  (`UART_Driver.c:37-42`), ancak `prv_StartRxDma()` doğrudan
  `HAL_UART_Receive_DMA()` çağırır (`UART_Driver.c:73`) → UART4 için risk
  `[DOĞRULANMALI]`.
- Tüm UART örnekleri `main.c`'de **115200 8N1** ile init edilir (UART4:
  `main.c:688`; USART2: `main.c:787`; diğerleri `main.c:721,754,820,853`).
  `LoRa_Com.h:14-16` ve `docs/firmware/lora-com-protocol.md:14` ise 9600
  bekler `[DOĞRULANMALI]`.

## 3. Arayüzler ve Veri Akışı

**Public API (`UART_Driver.h:53-66`):**

| Fonksiyon | Davranış |
|---|---|
| `UartRaw_Init(drv, huart)` | Yapıyı sıfırlar, `huart` atar, `prv_StartRxDma()` başlatır (`UART_Driver.c:122-133`) |
| `UartRaw_Process(drv)` | Gerekirse `UartRaw_Recover`; DMA→SW RX aktarımı; TX kuyruğunu iter (`UART_Driver.c:166-188`) |
| `UartRaw_Recover(drv)` | IDLE kesmeyi kapatır, `HAL_UART_Abort`, RX/TX durumunu sıfırlar, DMA'yı yeniden başlatır (`UART_Driver.c:146-164`) |
| `UartRaw_FlushRx(drv)` | Yazılımsal RX ring head/tail sıfırlar (`UART_Driver.c:135-144`) |
| `UartRaw_Available`, `UartRaw_Read` | RX ring doluluk/okuma (`UART_Driver.c:190-218`) |
| `UartRaw_Send(drv, data, len)` | `len ≤ 128` için TX kuyruğuna kopyalar, `prv_KickTx` çağırır (`UART_Driver.c:220-244`) |
| `UartRaw_IRQHandler(drv)` | IDLE bayrağını temizler, DMA→SW RX aktarır (`UART_Driver.c:248-260`) |
| `UartRaw_TxCpltCallback(drv, huart)` | `huart == drv->huart` ise `tx_busy=false`, `prv_KickTx` (`UART_Driver.c:262-272`) |
| `UartRaw_ErrorCallback(drv, huart)` | `need_recover=true` (`UART_Driver.c:274-282`) |

**RX akışı:** DMA dairesel tamponu `dma_rx_buf[256]` doldurur. IDLE kesmesinde
`prv_PullDmaToSwRx()` `__HAL_DMA_GET_COUNTER` ile yazılmış konumu hesaplar ve
`dma_last_idx`'ten itibaren baytları `prv_SwRxPushByte()` ile `sw_rx_buf[512]`
ring'ine taşır (`UART_Driver.c:37-60,22-35`). `UartRaw_Process` her döngüde aynı
aktarımı çağırır. SW ring dolunca `stats.rx_sw_overflows++` ve
`need_recover=true` (`UART_Driver.c:25-31`).

**TX akışı:** `UartRaw_Send` kritik bölgede `tx_queue[tx_head]`'e kopyalar; kuyruk
dolu (%100 slot) ise `tx_dropped++` ve `false` döner (`UART_Driver.c:227-240`).
`prv_KickTx()`: `tx_busy` veya `need_recover` ise çıkar; `tx_tail`'deki chunk'ı
`tx_active_buf`'a kopyalar, `tx_busy=true`, `HAL_UART_Transmit_DMA` ile gönderir
(`UART_Driver.c:82-118`). TX tamamlanma callback'i `tx_busy=false` yapıp sıradaki
chunk'ı başlatır (`UART_Driver.c:262-272`).

## 4. Durum Makinesi / Zamanlama / Hata

- **Durumlar (örtük):** `tx_busy`, `need_recover` bayrakları; ayrı enum yok
  (`UART_Driver.h:43,47`).
- **Kritik bölge:** TX kuyruğu erişimleri PRIMASK ile korunur
  (`UART_Driver.c:7-20,84-116,227-242`).
- **Hata kurtarma:** `HAL_UART_ErrorCallback` → `need_recover=true`; ana döngüde
  `UartRaw_Process()` → `UartRaw_Recover()` → `HAL_UART_Abort`, IDLE disable,
  ring flush, `stats.recoveries++`, DMA yeniden başlatma, TX kick
  (`UART_Driver.c:146-164,173-185`).
- **Zamanlama:** Sürücü içinde zaman aşımı yoktur; IDLE algılama donanımsaldır.
  `HAL_GetTick()` kullanılmaz.
- **İstatistik (`UartRaw_Stats_t`, `UART_Driver.h:15-23`):** `rx_bytes_total`,
  `rx_sw_overflows`, `tx_enqueued`, `tx_sent_chunks`, `tx_dropped`, `recoveries`.

## 5. Entegrasyon Bulguları `[DOĞRULANMALI]`

1. **UART4 callback/IRQ eksikliği:** `main.c:976-984` içindeki
   `HAL_UART_TxCpltCallback`/`HAL_UART_ErrorCallback` yalnız
   `HMI_Display_*Callback`'e yönlenir; `HMI_Display_TxCpltCallback` içinde
   `UartRaw_TxCpltCallback(&s_uart, huart)` çağrılır ve `huart != &huart2` ise
   sürücü çıkar (`HMI_Display.c:367-381`, `UART_Driver.c:264-267`). Dolayısıyla
   LoRa `uart_raw` handle'ı TX tamamlanma/hata callback'i **almaz**; TX kuyruğu
   ilk chunk sonrası `tx_busy=true` kalabilir.
2. **IDLE kesmesi:** `UART4_IRQHandler` `stm32f4xx_it.c`'de yok; `.ioc` NVIC'te
   UART4 kesmesi etkin değil. `UartRaw_IRQHandler(&uart_raw)` hiç çağrılmaz; RX
   yalnız `UartRaw_Process` polling'i ile DMA'dan çekilebilir.
3. **DMA yokluğu:** `huart4.hdmarx == NULL` iken `UartRaw_Init` →
   `HAL_UART_Receive_DMA` çağrısı başarısız olabilir veya hataya yol açabilir;
   `E22_Init` içindeki ikinci `UartRaw_Init` çağrısı (`LoRa_Com.c:455`) bu durumu
   tekrar dener.
4. **USART2 çift handler:** `USART2_IRQHandler` önce `HMI_Display_IRQHandler()`
   (IDLE temizleme + pull), sonra `HAL_UART_IRQHandler(&huart2)` çağırır
   (`stm32f4xx_it.c:314-323`). Aynı kesmede HAL'ın IDLE/DMA davranışı test
   edilmelidir.
5. `UartRaw_Send` chunk başına ≤128 bayt sınırı koyar; daha uzun paketler üst
   katman tarafından parçalanmalıdır (LoRa paketleri ≤ 28 B olduğundan sorun
   değil).
6. Kuyruk doluluk kontrolü `next == tx_tail` olduğundan 16 slotun tamamı değil,
   15'i kullanılabilir (klasik ring tasarımı, `UART_Driver.c:228-230`).

## 6. Açık Sorular

- LoRa hattı UART4'te kalacaksa `.ioc`'ta UART4 DMA RX (circular) + NVIC
  `UART4_IRQn` eklenmeli ve `main.c` callback yönlendirmesi `uart_raw`'ı da
  kapsamalı mı? `[DOĞRULANMALI]`
- LoRa baud hızı 9600'e mi çekilecek, yoksa E22 register'ı 115200'e mi
  ayarlanacak? `[DOĞRULANMALI]`
- `UartRaw_Recover` içinde `HAL_UART_Abort` çağrısı TX DMA'yı da iptal eder ve
  `tx_active_buf`'taki mevcut chunk kaybolabilir; kabul edilebilir mi?
  `[DOĞRULANMALI]`
