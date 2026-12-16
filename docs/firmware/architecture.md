# Firmware Mimarisi

**Kapsam:** `fw/` altındaki STM32F407VGT6 firmware'inin katmanları, bağımlılık
ilişkileri, başlatma sırası, ana döngü akışı, kesme yönlendirmesi ve entegrasyon
bulguları.

**Kanıt kaynakları:** `fw/Core/Src/main.c`, `fw/Core/Src/stm32f4xx_it.c`,
`fw/Core/Src/stm32f4xx_hal_msp.c`, `fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc`,
`fw/Drivers/User_Drivers/{Inc,Src}/*`, `fw/Core/{Inc,Src}/*`, `fw/FATFS/*`.

> Bu kod tabanı **geliştirme aşamasındadır**: `main.c` bir demo/entegrasyon
> koşumudur, nihai uygulama akışı değildir. Bazı çağrıların dönüş değerleri bilinçli
> olarak yok sayılır (`(void)...`, ör. `main.c:197,201-203,206`).

## 1. Katmanlar

| Katman | Konum | Örnekler | Sorumluluk |
|---|---|---|---|
| CubeMX/HAL üretimi | `fw/Core/Src`, `fw/Drivers/STM32F4xx_HAL_Driver`, `fw/FATFS`, `fw/Middlewares` | `main.c` (MX init), `stm32f4xx_it.c`, `stm32f4xx_hal_msp.c` | Saat, GPIO, periferik init, kesme vektörleri |
| Alt seviye sürücüler | `fw/Drivers/User_Drivers/{Inc,Src}` | `CAN_Driver`, `UART_Driver`, `SPI_Driver`, `I2C_Driver` | HAL üzerine kuyruk/ring, durum makinesi, callback, hata kurtarma |
| Üst katman modüller | `fw/Core/{Inc,Src}` | `HMI_Display`, `CAN_Router`, `EEPROM_AT24`, `LoRa_Com`, `SD_Tools`, `SD_Logger` | Uygulama protokolleri, cihaz yönetimi, dosya/log |
| FATFS köprüsü | `fw/FATFS/App/fatfs.c`, `fw/FATFS/Target/user_diskio.c` | `USER_Driver` | `SD_Tools` ↔ FatFs diskio |
| Uygulama koşumu | `fw/Core/Src/main.c:193-252` | demo init/loop | Sürücü ve modülleri bağlar |

## 2. Bağımlılık grafiği (koddan)

```
main.c
 ├─ HMI_Display ──► UART_Driver (UartRaw) ──► HAL UART/DMA (USART2)
 ├─ CAN_Router  ──► CAN_Driver            ──► HAL CAN (CAN1)
 ├─ I2C_Drv ×3 (i2c1_drv,i2c2_drv,i2c3_drv) ─► HAL I2C (I2C1/2/3)
 ├─ EEPROM_AT24 ──► I2C_Drv (kendi i2c_drv handle'ı) ─► HAL I2C2
 ├─ LoRa_Com    ──► UART_Driver (uart_raw) ──► HAL UART (UART4)
 └─ (FATFS) user_diskio ──► SPI_Driver (SpiRaw) + SD_Tools ──► HAL SPI3/DMA
        ▲
        └─ fatfs.c (MX_FATFS_Init, USER_Driver)
```

Kanıt: `HMI_Display.c:200-220,331-347`; `CAN_Router.c:44-63`; `EEPROM_AT24.c:12-24,47-51`;
`LoRa_Com.c:419-460`; `user_diskio.c:38-39,73-82`; `fatfs.c:31-39`.
`SD_Logger` (`SD_Logger.c:29-67`) tanımlı olmasına rağmen `main.c` içinde çağrılmıyor
(`grep` ile `SD_Logger_` yalnızca kendi dosyalarında).

## 3. Sistem saati ve temel yapılandırma

- **MCU:** STM32F407VGT6, LQFP100.
- **HSE 25 MHz → SYSCLK 168 MHz:** `main.c:273-280` PLLM=25, PLLN=336, PLLP=2;
  `main.c:288-295` AHB /1, APB1 /4 (42 MHz), APB2 /2 (84 MHz), Flash latency 5.
- **HAL:** STM32Cube FW_F4 V1.28.3 (proje `.ioc` / `AGENTS.md`).
- **Temel init (`main.c:161-192`):** `HAL_Init` → `SystemClock_Config` → `MX_GPIO_Init`
  → `MX_DMA_Init` → ADC1/2/3 → CAN1 → I2C1 → I2C3 → SPI1 → SPI3 → UART4 → UART5 →
  USART1 → USART2 → USART3 → USART6 → I2C2 → `MX_FATFS_Init`.

## 4. Başlatma sırası — kullanıcı kodu (`main.c:193-220`)

| Sıra | Satır | Çağrı | Not |
|---:|---|---|---|
| 1 | 194 | `HMI_Display_Init(&huart2)` | USART2 + DMA Stream5/6 |
| 2 | 197 | `(void)can_driver_init(&hcan1)` | CAN1 timing/filtre/başlatma |
| 3 | 198 | `CAN_Router_Init(router_devices, 1)` | Cihaz: "Motor", ID 0x201/0x202, hb_index=0, timeout=500 ms (`main.c:76-93`) |
| 4 | 201-203 | `I2C_Drv_Init(&i2c1/2/3_drv, &hi2c1/2/3)` | 3 ayrı handle |
| 5 | 206 | `EEPROM_AT24_Init(&eeprom_at24_handle, &hi2c2, true)` | Kendi iç `i2c_drv` handle'ını oluşturur, `verify_after_write=true` |
| 6 | 209 | `UartRaw_Init(&uart_raw, &huart4)` | LoRa UART hattı |
| 7 | 210-211 | `E22_Init(&lora, &uart_raw, M0, M1, &cbs)` | `E22_Init` içi `UartRaw_Init`'i tekrar çağırır (`LoRa_Com.c:455`) |
| 8 | 212 | `E22_SetHeartbeatTiming(&lora, 1000, 3000)` | 1 s periyot / 3 s timeout |
| 9 | 213 | `E22_SetEncoding(&lora, E22_ENCODING_FIXED_POINT)` | Varsayılan sabit nokta |
| 10 | 216-217 | `E22_Configure(&lora, &cfg, E22_CONFIG_PERSISTENT)` | addh=0x00, addl=0x01, netid=0x12, reg0=0x62, reg1=0x17, reg2=0x17, reg3=0x00 |
| 11 | 219 | `E22_StartHandshake(&lora)` | PING paketi |

İlgili callback'ler: `hb_lost` → `E22_StartHandshake` (`main.c:110-113`); `hb_restored`
boş (`main.c:114-116`); router callback'leri `main.c:957-974`.

## 5. Ana döngü (`main.c:224-252`)

```text
while (1) {
  HMI_Display_Process();          // USART2 RX parse + 500 ms TX
  CAN_Router_Process();           // CAN RX kuyruğu + heartbeat
  I2C_Drv_Process(&i2c1_drv);     // I2C1 master kuyruğu
  I2C_Drv_Process(&i2c2_drv);     // I2C2 (genel handle)
  I2C_Drv_Process(&i2c3_drv);     // I2C3
  EEPROM_AT24_Process(&handle);   // kendi iç i2c_drv'sini process eder
  UartRaw_Process(&uart_raw);     // LoRa UART TX/RX (tekrar: E22_Process içinde de var)
  E22_Process(&lora);             // RX state machine + heartbeat + UartRaw_Process
  her >100 ms: E22_SendTelemetry(sabit demo verisi)  // main.c:245-250
}
```

## 6. Kesme (IRQ) haritası

`.ioc` NVIC etkin kesmeleri (`fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc:166-187`):
SysTick, CAN1_TX/RX0/RX1/SCE, DMA1_Stream0/5/6/7, SPI3, USART2. (I2C EV/ER ve DMA
kesmeleri `.ioc` NVIC satırlarında listelenmemiş; `stm32f4xx_it.c`'de handler'ları
vardır `[DOĞRULANMALI]` — NVIC enable durumu `.ioc`'tan teyit edilmeli.)

| IRQ | `stm32f4xx_it.c` satırı | Handler davranışı |
|---|---|---|
| DMA1_Stream0 | 216-225 | `HAL_DMA_IRQHandler(&hdma_spi3_rx)` |
| DMA1_Stream5 | 230-239 | `HAL_DMA_IRQHandler(&hdma_usart2_rx)` |
| DMA1_Stream6 | 244-253 | `HAL_DMA_IRQHandler(&hdma_usart2_tx)` |
| DMA1_Stream7 | 328-337 | `HAL_DMA_IRQHandler(&hdma_spi3_tx)` |
| CAN1_TX / RX0 / RX1 / SCE | 258-309 | `HAL_CAN_IRQHandler(&hcan1)` |
| USART2 | 314-323 | `HMI_Display_IRQHandler()` (IDLE→`UartRaw_IRQHandler`) **ve** `HAL_UART_IRQHandler(&huart2)` |
| SPI3 | 342-351 | `HAL_SPI_IRQHandler(&hspi3)` |
| I2C1/2/3 EV | 356-421 | `I2C_Drv_EV_IRQHandler(...)` **ve** `HAL_I2C_EV_IRQHandler(&hi2cX)` |
| I2C1/2/3 ER | 370-435 | `I2C_Drv_ER_IRQHandler(...)` **ve** `HAL_I2C_ER_IRQHandler(&hi2cX)` |
| DMA1_Stream0/6/2/3/4/7 (DMA I2C dalı) | 437-521 | `#if I2C_DRV_USE_DMA` (varsayılan 0) — `hdma_i2c*` referansları `main.h:63-70`'te `#if`'li |
| SysTick | 195-204 | `HAL_IncTick()` |

> **Not:** `UART4_IRQHandler`, `USART1/3/6_IRQHandler`, `UART5_IRQHandler`,
> `I2C*_EV/ER` dışındaki birçok periferik için handler `stm32f4xx_it.c`'de yoktur;
> `.ioc`'ta da yalnız USART2 NVIC'i açıktır.

## 7. HAL callback tanımları (çakışma analizi)

| Callback | Tanım yeri | Yönlendirme |
|---|---|---|
| `HAL_CAN_RxFifo0/1MsgPending`, `HAL_CAN_TxMailboxComplete`, `HAL_CAN_Error` | `CAN_Driver.c:435-463` (weak override) | `hcan == &hcan1` kontrolü ile `can_driver_*` |
| `HAL_UART_TxCpltCallback`, `HAL_UART_ErrorCallback` | `main.c:976-984` | Yalnız `HMI_Display_*` (içeride `huart == &huart2` kontrolü, `HMI_Display.c:367-381`) |
| `HAL_SPI_TxRxCplt/TxCplt/RxCplt/ErrorCallback` | **Tanım yok** | `SpiRaw_*Callback` (`SPI_Driver.c:383-423`) çağrılmıyor |
| `HAL_I2C_MasterTx/Rx`, `MemTx/Rx`, `ErrorCallback` | `I2C_Driver.c:659-752` | `s_drv_registry` üzerinden `prv_FindDrv(hi2c)` |
| `HAL_I2C_SlaveTx/Rx`, Addr, Listen | `I2C_Driver.c:757-908` (özet) | registry üzerinden slave handle |

## 8. Entegrasyon bulguları (statik inceleme, hedefte doğrulanmalı)

Aşağıdaki maddeler **kodun mevcut hali** üzerinden çıkarılmıştır; hangisi ürün hatası
hangisi bilinçli geçici durum olduğu kullanıcı kararıyla netleşmelidir.
Etiket: `[DOĞRULANMALI]`.

1. **LoRa / UART4 hattı çalışmama riski:**
   - `.ioc`'ta UART4 için DMA tanımı yoktur (`Dma.*` yalnız USART2 RX/TX ve SPI3
     RX/TX, `.ioc:30-74`); NVIC'te `UART4_IRQn` yoktur (`.ioc:166-187`).
   - `UartRaw_Init` → `prv_StartRxDma` → `HAL_UART_Receive_DMA(drv->huart, ...)`
     (`UART_Driver.c:73`) `huart->hdmarx` NULL iken çağrılır; `prv_PullDmaToSwRx`
     NULL kontrolü yapar (`UART_Driver.c:39`) ama `prv_StartRxDma` yapmaz.
   - `stm32f4xx_it.c`'de `UART4_IRQHandler` yoktur; dolayısıyla `UartRaw_IRQHandler`
     UART4 için hiç çağrılmaz, IDLE tabanlı RX boşaltma yapılmaz.
   - `HAL_UART_TxCpltCallback` yalnız `HMI_Display_TxCpltCallback`'e gider
     (`main.c:976-979`); `UartRaw_TxCpltCallback` UART4 handle'ı için çağrılmaz.
     `UartRaw_Send` ilk chunk'ı `HAL_UART_Transmit_DMA` ile gönderir, `tx_busy`
     TX tamamlanma callback'i gelmeyince true kalır (`UART_Driver.c:108-117,262-272`).
   - Baud uyuşmazlığı: `MX_UART4_Init` 115200 (`main.c:688`), `LoRa_Com.h:16` ve
     `docs/firmware/lora-com-protocol.md:14` 9600 bekliyor.
   - Donanımda J13 LoRa header'ı USART1'e (PA9/PA10) bağlı, firmware UART4 (PA0/PA1)
     kullanıyor (`docs/hardware/pinmap.md` §2 notu).
2. **SPI3 / SD hattı:**
   - `HAL_SPI_*` callback'lerinden `SpiRaw_*Callback`'e yönlendirme hiçbir `Core`
     dosyasında yok (grep: yalnız `SPI_Driver.c` tanımları). Bu nedenle async SPI
     transferleri tamamlanma callback'i almaz; `SD_Tools`'un bekleme döngüsü
     (`SD_Tools.c:94-102`) timeout'a düşüp `SpiRaw_Abort` çağırabilir.
   - `SD_Tools.prv_SpiXferBlocking`, okumada `tx=NULL` (`SD_Tools.c:187`), yazmada
     `rx=NULL` (`SD_Tools.c:212`) gönderiyor; `SpiRaw_TransmitReceiveAsync` NULL tx/rx
     kabul etmiyor (`SPI_Driver.c:87-92`).
3. **I2C hattı:**
   - `I2C1/2/3_EV/ER_IRQHandler` önce `I2C_Drv_EV/ER_IRQHandler` çağırıyor, o da
     içinde `HAL_I2C_EV/ER_IRQHandler` çağırıyor (`I2C_Driver.c:565-581`); ardından
     `stm32f4xx_it.c:361,375,...` aynı HAL handler'ı bir kez daha çağırıyor →
     çift işleme.
   - `I2C_DRV_USE_DMA` 1 yapılırsa `I2C_Driver.c` içindeki `#if` bloğu HAL callback
     sembollerini yeniden tanımlıyor (`I2C_Driver.c:1008-1209`, başlık notu
     `I2C_Driver.h:181-193`) ve `stm32f4xx_it.c:437-521` içindeki `hdma_i2c*`
     değişkenleri `main.h:63-70` dışında tanımsız kalıyor; ayrıca `DMA1_Stream0/7`
     handler'ları SPI3 handler'larıyla çakışıyor.
   - I2C2 için iki handle: `main.c:202` `i2c2_drv`, `main.c:206` ise
     `eeprom_at24_handle.i2c_drv` (içinde `I2C_Drv_Init(&dev->i2c_drv, hi2c2)`,
     `EEPROM_AT24.c:20`). Registry slotu son kaydolan handle'ı tutar
     (`I2C_Driver.c:43-50`), `I2C2_EV/ER` handler'ları ise EEPROM handle'ını kullanır
     (`stm32f4xx_it.c:387,401`). `I2C_Drv_Process(&i2c2_drv)` ile EEPROM handle'ı
     aynı `hi2c2` üzerinde paralel kuyruk/state tutabilir `[DOĞRULANMALI]`.
   - `I2C2_EV/ER` NVIC `.ioc`'ta etkin görünmüyor (`[DOĞRULANMALI]`).
4. **EEPROM_AT24 doğrulama akışı:** `verify_after_write=true` (`main.c:206`) ile
   `eeprom_at24_write_page_complete` doğrulama okumasını başlatır
   (`EEPROM_AT24.c:106-116`); okunan veri `verify_buffer[0]`'ı ezdiği için
   `eeprom_at24_verify_complete` chunk boyutunu/offseti yanlış hesaplar
   (`EEPROM_AT24.c:150-152`). Doğrulama başarılı olunca tekrar
   `eeprom_at24_write_page_complete(true, dev)` çağrılır (`:159`), bu da aynı koşul
   `verify_after_write && !is_erase_op` yüzünden yeniden verify kuyruklar
   (`:106-111`) → ilerleme olmadan tekrar riski. Benzer şekilde erase verify
   (`:208-218,240-259`) döngü riski taşır. `[DOĞRULANMALI]`
5. **USART2 çift HAL işleme:** `USART2_IRQHandler` önce `HMI_Display_IRQHandler` →
   `UartRaw_IRQHandler` (IDLE bayrağını temizler, `UART_Driver.c:255-258`), sonra
   `HAL_UART_IRQHandler(&huart2)` çağırır (`stm32f4xx_it.c:314-323`). IDLE
   bayrağı temizlendikten sonra HAL'ın da görmesi beklenmez; ancak aynı IRQ içinde
   iki handler'ın çalışması dikkatle test edilmelidir `[DOĞRULANMALI]`.
6. **FATFS zaman tabanı:** `FatFS_TimeTick()` (`fatfs.c:69-75`) hiçbir yerden
   çağrılmıyor (grep: yalnız tanım); `g_boot_seconds` ilerlemez, `get_fattime()`
   (`fatfs.c:46-66`) sabit 2026-01-01 + 0 saniye döndürür `[DOĞRULANMALI]`.
7. **SD_Logger bağlı değil:** `SD_Logger_Init/Write/Close` (`SD_Logger.c:29-67`)
   `main.c`'den çağrılmıyor; `MX_FATFS_Init` sadece `USER_Driver`'ı bağlar
   (`fatfs.c:31-39`).
8. **Demolar:** `main.c:245-250` her 100 ms sabit telemetri yollar; gerçek ölçüm
   kaynağı yoktur. `main.c` içinde ADC okuması, LED/buton/röle kullanımı yoktur
   (`MX_GPIO_Init` pinleri yapılandırır: `main.c:900-954`).
9. **DMA/I2C `.ioc` uyumu:** `.ioc`'ta I2C DMA yok ve `I2C_DRV_USE_DMA=0`
   (`I2C_Driver.h:12-14`); IT modu kullanılır.

## 9. Açık Sorular

1. LoRa modülü hangi UART'a bağlanacak: UART4 (J4) mı, USART1 (J13) mi? Buna göre
   `.ioc`'ta DMA/NVIC ve `main.c` yönlendirmesi (IDLE, TX cplt, error) güncellenecek.
2. UART baud hızı 9600 mı 115200 mü? E22 modül register konfigürasyonu (reg0=0x62)
   ile UART baud'u arasındaki ilişki `[DOĞRULANMALI]`.
3. `SD_Tools`/`SpiRaw` async tamamlanma callback'leri `main.c`'de
   `HAL_SPI_*` callback'lerine yönlendirilecek mi?
4. I2C2 için tek handle kullanımı (EEPROM ile paylaşım) mı, ayrı kullanım mı?
5. EEPROM `verify_after_write` ve erase doğrulama akışı düzeltilmeden mi test
   edilecek?
6. `FatFS_TimeTick` çağrısı nereye eklenecek; RTC kullanılacak mı yoksa boot-relatif
   sayaç mı?
7. `PC13 INT_LED`, `PD10 LORA_AUX` yönü ve ADC konnektör etiketleri donanım revizyonu
   ile teyit edilmeli.
