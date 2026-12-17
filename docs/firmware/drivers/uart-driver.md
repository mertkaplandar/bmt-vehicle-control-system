# `UART_Driver` (`UartRaw`) — Alt Seviye UART Sürücüsü

**Dosyalar:** `fw/Drivers/User_Drivers/Inc/UART_Driver.h`,
`fw/Drivers/User_Drivers/Src/UART_Driver.c`

## 1. Sorumluluk / Kapsam

- HAL UART üzerine **DMA RX (256 B)** → yazılımsal ring buffer (512 B) ve
  **TX kuyruğu** (16 slot × 128 B) ekler (`UART_Driver.h:9-13,25-50`).
- IDLE hattı kesme bayrağı ile DMA pozisyonunu yazılımsal RX ring'e aktarır
  (`UART_Driver.c:37-60,248-260`).
- **DMA yoksa IT (kesme) tabanlı RX/TX fallback**: `prv_StartRx()` `hdmarx` NULL
  ise `HAL_UART_Receive_IT` ile bayt-bayt kesme başlatır; TX de `HAL_UART_Transmit_IT`
  kullanır (`UART_Driver.c:82-100,131-138`).
- Hollanda tipi (handle tabanlı) API: birden fazla UART örneği için ayrı
  `UartRaw_Handle_t` (`UART_Driver.h:53-66`).
- Protokol/paketleme yapmaz; ham bayt akışı sağlar. Üst katmanlar:
  `HMI_Display` (USART2, DMA) ve `LoRa_Com` (USART1, IT modu).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Örnek | Pinler | DMA | NVIC / Kesme | Kullanım |
|---|---|---|---|---|
| USART2 | PA2 TX, PA3 RX (`.ioc:203-206`) | RX: DMA1_Stream5 (circular, `.ioc:55-64`), TX: DMA1_Stream6 (normal, `.ioc:65-74`) | `USART2_IRQHandler` (`stm32f4xx_it.c:314-323`) + DMA1_Stream5/6 | `HMI_Display` (`main.c:194`) |
| USART1 | PA9 TX, PA10 RX (J13.4/J13.5) | **`.ioc`'ta DMA tanımı yok** | `USART1_IRQHandler` (`stm32f4xx_it.c:434-437`), NVIC `main.c:230` | `LoRa_Com` (`main.c:222-240`) |
| UART4 | PA0 TX, PA1 RX (`.ioc:187-190`, J4 konnektörü) | **`.ioc`'ta DMA tanımı yok** | **`UART4_IRQHandler` yok; NVIC UART4_IRQn `.ioc`'de yok** | **Ayrı konnektör (J4), LoRa'da kullanılmıyor** |

- `huart->hdmarx` NULL olduğunda `prv_StartRx()` **IT moduna düşer**
  (`UART_Driver.c:92-100`): `HAL_UART_Receive_IT(drv->huart, &drv->rx_it_byte, 1U)`.
  `UartRaw_RxCpltCallback()` baytı yazılımsal ring'e push eder ve yeniden arm eder
  (`UART_Driver.c:292-312`).
- TX yolu da `hdmatx` NULL ise `HAL_UART_Transmit_IT` kullanır (`UART_Driver.c:136-138`).
- USART1 9600 8N1 olarak `main.c:224-228` (`HAL_UART_Init(&huart1)`) yeniden init edilir
  (E22 REG0 = 0x62 = 9600 8N1 ile uyumlu). USART2 hâlâ 115200 8N1 (CubeMX default).

## 3. Arayüzler ve Veri Akışı

**Public API (`UART_Driver.h:53-69`):**

| Fonksiyon | Davranış |
|---|---|
| `UartRaw_Init(drv, huart)` | Yapıyı sıfırlar, `huart` atar, `prv_StartRx()` başlatır (DMA varsa DMA, yoksa IT) (`UART_Driver.c:152-163`) |
| `UartRaw_Process(drv)` | Gerekirse `UartRaw_Recover`; DMA→SW RX aktarımı (DMA ise); TX kuyruğunu iter (`UART_Driver.c:196-218`) |
| `UartRaw_Recover(drv)` | IDLE kesmeyi kapatır, `HAL_UART_Abort`, RX/TX durumunu sıfırlar, `prv_StartRx()` ile yeniden başlatır (`UART_Driver.c:176-194`) |
| `UartRaw_FlushRx(drv)` | Yazılımsal RX ring head/tail sıfırlar (`UART_Driver.c:165-174`) |
| `UartRaw_Available`, `UartRaw_Read` | RX ring doluluk/okuma (`UART_Driver.c:220-248`) |
| `UartRaw_Send(drv, data, len)` | `len ≤ 128` için TX kuyruğuna kopyalar, `prv_KickTx` çağırır (`UART_Driver.c:250-274`) |
| `UartRaw_IRQHandler(drv)` | IDLE bayrağını temizler, DMA→SW RX aktarır (DMA örneği için) (`UART_Driver.c:278-290`) |
| `UartRaw_RxCpltCallback(drv, huart)` | **IT modunda** baytı SW ring'e push, yeniden arm eder (`UART_Driver.c:292-312`) |
| `UartRaw_TxCpltCallback(drv, huart)` | `huart == drv->huart` ise `tx_busy=false`, `prv_KickTx` (`UART_Driver.c:314-324`) |
| `UartRaw_ErrorCallback(drv, huart)` | `need_recover=true` (`UART_Driver.c:326-334`) |

**RX akışı (DMA modu — USART2):** DMA dairesel tamponu `dma_rx_buf[256]` doldurur.
IDLE kesmesinde `prv_PullDmaToSwRx()` `__HAL_DMA_GET_COUNTER` ile yazılmış konumu
hesaplar ve `dma_last_idx`'ten itibaren baytları `prv_SwRxPushByte()` ile
`sw_rx_buf[512]` ring'ine taşır (`UART_Driver.c:37-60,22-35`). `UartRaw_Process`
her döngüde aynı aktarımı çağırır. SW ring dolunca `stats.rx_sw_overflows++` ve
`need_recover=true` (`UART_Driver.c:25-31`).

**RX akışı (IT modu — USART1):** `HAL_UART_Receive_IT` ile tek bayt alınır.
`HAL_UART_RxCpltCallback` → `UartRaw_RxCpltCallback()` baytı
`prv_SwRxPushByte()` ile SW ring'e yazar ve `HAL_UART_Receive_IT` ile tekrar
arm eder (`UART_Driver.c:292-312`). `UartRaw_Process` polling gerekmez; callback
zaten ring'i doldurur.

**TX akışı (her iki mod):** `UartRaw_Send` kritik bölgede `tx_queue[tx_head]`'e
kopyalar; kuyruk dolu (`next == tx_tail`) ise `tx_dropped++` ve `false` döner
(`UART_Driver.c:257-263`). `prv_KickTx()`: `tx_busy` veya `need_recover` ise çıkar;
`tx_tail`'deki chunk'ı `tx_active_buf`'a kopyalar, `tx_busy=true`,
DMA varsa `HAL_UART_Transmit_DMA`, yoksa `HAL_UART_Transmit_IT` ile gönderir
(`UART_Driver.c:102-148`). TX tamamlanma callback'i `tx_busy=false` yapıp sıradaki
chunk'ı başlatır (`UART_Driver.c:314-324`).

## 4. Durum Makinesi / Zamanlama / Hata

- **Durumlar (örtük):** `tx_busy`, `need_recover` bayrakları; ayrı enum yok
  (`UART_Driver.h:43,47`).
- **Kritik bölge:** TX kuyruğu erişimleri PRIMASK ile korunur
  (`UART_Driver.c:7-20,104-129,257-270`).
- **Hata kurtarma:** `HAL_UART_ErrorCallback` → `need_recover=true`; ana döngüde
  `UartRaw_Process()` → `UartRaw_Recover()` → `HAL_UART_Abort`, IDLE disable (DMA ise),
  ring flush, `stats.recoveries++`, `prv_StartRx()` ile yeniden başlatma, TX kick
  (`UART_Driver.c:176-194,203-215`).
- **Zamanlama:** Sürücü içinde zaman aşımı yoktur; IDLE algılama donanımsaldır
  (DMA modu). IT modunda callback tabanlıdır. `HAL_GetTick()` kullanılmaz.
- **İstatistik (`UartRaw_Stats_t`, `UART_Driver.h:15-23`):** `rx_bytes_total`,
  `rx_sw_overflows`, `tx_enqueued`, `tx_sent_chunks`, `tx_dropped`, `recoveries`.

## 5. Entegrasyon Bulguları (Doğrulandı)

1. **USART1 (LoRa) callback/IRQ eklendi:** `main.c:1005-1020`
   `HAL_UART_TxCpltCallback`/`HAL_UART_RxCpltCallback`/`HAL_UART_ErrorCallback`
   hem `HMI_Display` hem `UartRaw` callback'lerine yönlendirir
   (`UartRaw_TxCpltCallback(&uart_raw, huart)`, `UartRaw_RxCpltCallback(&uart_raw, huart)`).
2. **USART1 IRQ Handler:** `stm32f4xx_it.c:434-437` `USART1_IRQHandler` eklendi,
   `HAL_UART_IRQHandler(&huart1)` çağırır. NVIC `main.c:230` etkinleştirildi.
3. **USART1 IT modu çalışıyor:** `huart1.hdmarx == NULL` olduğunda
   `UartRaw_Init` → `prv_StartRx()` → `HAL_UART_Receive_IT` başlatır
   (`UART_Driver.c:92-100`). Her RX byte callback'te ring'e push + yeniden arm.
4. **UART4 ayrı konnektör:** UART4 (PA0/PA1, J4) LoRa'da **kullanılmıyor**.
   LoRa USART1 (PA9/PA10, J13.4/J13.5) üzerindedir (`.ioc` + KiCad şeması onaylı).
5. **USART2 çift handler:** `USART2_IRQHandler` önce `HMI_Display_IRQHandler()`
   (IDLE temizleme + pull), sonra `HAL_UART_IRQHandler(&huart2)` çağırır
   (`stm32f4xx_it.c:314-323`). Her iki callback de `UartRaw_*Callback` çağırır;
   `HMI_Display` kendi `s_uart` handle'ını, `LoRa` kendi `uart_raw` handle'ını
   kullanır; `huart` karşılaştırması ile doğru handle işlenir.
6. `UartRaw_Send` chunk başına ≤128 bayt sınırı koyar; daha uzun paketler üst
   katman tarafından parçalanmalıdır (LoRa paketleri ≤ 28 B olduğundan sorun
   değil).
7. Kuyruk doluluk kontrolü `next == tx_tail` olduğundan 16 slotun tamamı değil,
   15'i kullanılabilir (klasik ring tasarımı, `UART_Driver.c:258-260`).

## 6. Açık Sorular

- `UartRaw_Recover` içinde `HAL_UART_Abort` çağrısı TX DMA'yı da iptal eder ve
  `tx_active_buf`'taki mevcut chunk kaybolabilir; kabul edilebilir mi?
  `[DOĞRULANMALI]`
- USART1 (LoRa) için DMA eklenirse `.ioc` + NVIC güncellenmeli; `prv_StartRxDma`
  otomatik seçilecek. `[DOĞRULANMALI]`
