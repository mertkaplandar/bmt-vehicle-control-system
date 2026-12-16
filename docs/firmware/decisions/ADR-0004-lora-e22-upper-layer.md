# ADR-0004 — LoRa E22 İçin `UartRaw` Üzerinde Paket Katmanı (`LoRa_Com`)

| Alan | Değer |
|---|---|
| Durum | Kabul edildi (uygulama mevcut; UART4/baud/bağlantı riskleri açık) `[DOĞRULANMALI]` |
| Tarih | 2026-12-13 (plan) / 2026-12-16 (ADR'ye dönüştürme) |
| Kaynak plan | `docs/firmware/plans/2026-12-13-lora-e22-upper-layer.md` |
| İlgili | `docs/firmware/modules/lora-com.md`, `docs/firmware/lora-com-protocol.md`, `docs/firmware/drivers/uart-driver.md` |

## Bağlam

E22-900T22D (E22 serisi) LoRa modülü UART üzerinden saydam (transparent) veri
aktarımı yapar; mod kontrolü M0/M1 ve (opsiyonel) AUX pinleriyle sağlanır.
Projede modül konnektörü J13 `Lora_E32/22/220` olarak tanımlıdır. Firmware
mevcut `UART_Driver` (`UartRaw`) alt katmanı üzerine paket seviyesinde bir üst
katman gerektirir: çerçeveleme, CRC, telemetri kodlama, handshake ve heartbeat.

Protokol spesifikasyonu `docs/firmware/lora-com-protocol.md` içinde ayrıntılıdır
(HEADER `0xAA`, FOOTER `0x55`, CRC8 = payload toplamı % 256; mesaj tipleri
TELEMETRY `0x01`, PING `0x02`, CRC_ECHO `0x03`).

## Karar

1. `Core/{Inc,Src}/LoRa_Com.{h,c}` altında, herhangi bir `UartRaw_Handle_t`
   alan (UART'a sabit bağlı olmayan) üst katman yazılır (`LoRa_Com.c:419-460`).
2. Paket yapısı: `HEADER(1) | PAYLOAD(N) | CRC(1) | FOOTER(1)`; CRC payload
   baytlarının toplamı % 256'dır (`LoRa_Com.c:11-18,54-162`).
3. İki kodlama modu desteklenir: varsayılan `FIXED_POINT` (×100, `int16_t` LE) ve
   `FLOAT32` (IEEE754 LE); telemetriye 4 baytlık timestamp ve 2 baytlık sequence
   eklenir (`LoRa_Com.c:24-48,98-131`).
4. RX için 4 durumlu durum makinesi (WAIT_HEADER/PAYLOAD/CRC/FOOTER) ve 64 B
   tampon kullanılır; tip başına beklenen uzunluk kontrol edilir
   (`LoRa_Com.c:277-413`).
5. Handshake: PING gönder (device_id STM32 UID_BASE `0x1FFF7A10`); PING veya
   TELEMETRY alınınca CRC_ECHO yanıtı döndürülür; link/heartbeat durum bayrakları
   güncellenir (`LoRa_Com.c:132-145,346-394,502-527`).
6. Heartbeat: varsayılan 1000 ms periyot / 3000 ms timeout
   (`LoRa_Com.c:441-442,474-495`); timeout'ta `on_heartbeat_lost` callback'i
   tetiklenir ve `E22_StartHandshake` ile otomatik yeniden başlanır. `main.c`
   bu callback'te `E22_StartHandshake` çağırır (`main.c:110-113`) — otomatik
   çağrı (`LoRa_Com.c:485`) ile birlikte çift tetikleme yaratıp yaratmadığı
   incelenmelidir `[DOĞRULANMALI]`.
7. E22 register konfigürasyonu: M0/M1 ile config modu, 10 baytlık `0xC0`/`0xC2`
   yazma (`0xC1` okuma) çerçevesi; yanıt için 100 ms bekleme
   (`LoRa_Com.c:631-778`).
8. M0/M1 pinleri `GPIO_TypeDef* + uint16_t` olarak geçirilir; dinamik bellek
   kullanılmaz (`LoRa_Com.h:116-138`).

## Sonuçlar

**Olumlu**
- Mevcut `UartRaw` sürücüsü yeniden kullanılır; E22 protokolü uygulamadan
  ayrılır.
- Çerçeveleme/CRC/heartbeat ve bağlantı kurtarma tanımlıdır; protokol spec'i
  ile tutarlıdır (FIXED_POINT 20 B, FLOAT32 28 B, PING 16 B, CRC_ECHO 8 B).

**Olumsuz / Dikkat (statik bulgular, `[DOĞRULANMALI]`)**
- **UART4 callback/DMA/IDLE eksikliği:** `.ioc`'ta UART4 DMA ve `UART4_IRQn`
  yok; `stm32f4xx_it.c`'de `UART4_IRQHandler` yok; `main.c:976-984` HAL UART
  callback'leri yalnız `HMI_Display`'e yönleniyor. `UartRaw_Init` DMA başlatma
  (`UART_Driver.c:73`) NULL `hdmarx` ile başarısız olabilir; TX kuyruğu
  callback gelmeyince tıkanabilir.
- **Baud uyuşmazlığı:** `MX_UART4_Init` 115200 (`main.c:688`) vs başlık/protokol
  beklentisi 9600 (`LoRa_Com.h:14-16`).
- **Donanım bağlantısı:** J13.4/5 USART1 (PA10/PA9) netlerine bağlı; firmware
  UART4 (PA0/PA1) kullanıyor (`docs/hardware/pinmap.md` §2).
- **AUX yönü:** PD10 `.ioc`'ta `GPIO_Output`; AUX tipik olarak modül çıkışıdır.
- **Çift `UartRaw_Init` ve çift `UartRaw_Process`:** `main.c:209` +
  `LoRa_Com.c:455`; `main.c:241` + `LoRa_Com.c:469`.
- `e22_read_registers` başlıkta bildirilmemiştir (`LoRa_Com.c:699`).

## Alternatifler

- **Modülün kendi şeffaf modunu doğrudan kullanmak (paketleme yok):** basit
  ama çoklu mesaj tipi, sequence ve hata tespiti sunmaz.
- **İkili çerçeveleme (COBS/SLIP) veya FEC:** bu protokolde sabit header/footer
  ve basit checksum yeterli görülmüştür (`docs/firmware/lora-com-protocol.md`).
- **UART'ı doğrudan HAL ile sürmek:** `UartRaw` DMA+kuyruk altyapısı zaten var.

## Doğrulama ve Açık Sorular

- E22 hangi UART'a bağlanacak (UART4/USART1) ve baud hızı ne olacak?
  `[DOĞRULANMALI]`
- `.ioc`'ta UART4 için DMA RX circular + NVIC UART4 IRQ eklenecek mi?
  `[DOĞRULANMALI]`
- `HAL_UART_TxCpltCallback`/`ErrorCallback` yönlendirmesi `uart_raw` için de
  genişletilecek mi? `[DOĞRULANMALI]`
- Plan dokümanında referans verilen `docs/superpowers/specs/2026-12-13-lora-e22-upper-layer-design.md`
  bu depoda bulunmamaktadır `[DOĞRULANMALI]`.
- Doğrulama: STM32CubeIDE Debug build + hedefte E22 ile ping/heartbeat testi.
