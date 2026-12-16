# ADR-0006 — HMI Ekranı İçin ASCII Çerçeve Tabanlı `HMI_Display` Katmanı

| Alan | Değer |
|---|---|
| Durum | Kabul edildi (uygulama mevcut; hedef doğrulama bekliyor `[DOĞRULANMALI]`) |
| Tarih | 2026-12-16 (mevcut koddan ve entegrasyon belgesinden türetildi) |
| İlgili | `docs/firmware/modules/hmi-display.md`, `docs/firmware/modules/hmi-display-integration.md`, `docs/firmware/drivers/uart-driver.md` |

## Bağlam

Araç kontrol sisteminde operatör ekranı (HMI) USART2 (PA2 TX, PA3 RX, J2)
üzerinden 115200 8N1 ile bağlanır. Ekran iki yönlü ASCII çerçeve değişimi
yapar: MCU'dan araç telemetrisi gönderilir, ekrandan batarya ve hidrojen
yüzdeleri alınır. UART alt katmanı (`UartRaw`) DMA RX + yazılımsal ring +
TX kuyruğu sağlar.

## Karar

1. `Core/{Inc,Src}/HMI_Display.{h,c}` modülü `UartRaw_Handle_t` üzerine ince
   bir ASCII protokol katmanı olarak yazılır (`HMI_Display.c:17,200-220`).
2. **TX formatı:** `<` + 6 adet 2 ondalıklı sayı (virgülle ayrılmış) + `gear` +
   `>`; varsayılan periyot 500 ms (`HMI_Display.h:8-26`; `HMI_Display.c:285-329`).
   `printf_float` bağımlılığından kaçınmak için sabit 2 ondalıklı özel
   formatlayıcı kullanılır (`HMI_Display.c:55-90`).
3. **RX formatı:** `$battery_pct,hydrogen_pct>`; her iki alan 0–100 tamsayı ve
   1–3 hane; satır tamponu 32 B (`HMI_Display.c:118-196,7`).
4. RX ayrıştırma iki durumlu durum makinesiyle (`WAIT_START`/`COLLECT`) yapılır;
   geçerli pakette `HMI_RxCallback_t` tetiklenir (`HMI_Display.c:11-15,147-156`).
5. Kesme/callback entegrasyonu: `USART2_IRQHandler` içinde
   `HMI_Display_IRQHandler()` (`stm32f4xx_it.c:314-323`), `HAL_UART_TxCpltCallback`
   ve `HAL_UART_ErrorCallback` yönlendirmesi `main.c:976-984`.
6. Çerçeve ayarları `SetFrameConfig` ile değiştirilebilir; `'\0'` alanlar
   değiştirilmez (`HMI_Display.c:228-251`).

## Sonuçlar

**Olumlu**
- Metin tabanlı protokol insan tarafından okunabilir ve hata ayıklaması kolaydır.
- `UartRaw` sayesinde DMA RX ve non-blocking TX kuyruğu kullanılır.
- `SetFrameConfig`/`SetRxCallback` esneklik sağlar; bağımlılık azdır.

**Olumsuz / Dikkat**
- Metin formatı ikili protokole göre daha yüksek bant genişliği kullanır
  (115200 bps'de 500 ms'de bir kısa çerçeve için sorun değil).
- `main.c` demo koşumunda RX callback'i kayıtlı değildir ve TX verisi
  güncellenmez; ekrandan gelen veriler uygulamada tüketilmez `[DOĞRULANMALI]`.
- `USART2_IRQHandler` önce `HMI_Display_IRQHandler` (IDLE bayrağını temizler)
  sonra `HAL_UART_IRQHandler(&huart2)` çağırır; çift işleme riski hedefte
  doğrulanmalıdır `[DOĞRULANMALI]`.
- `HMI_Display` singleton'dır (static durum); ikinci bir ekran hattı için
  çoklu örnek desteği yoktur.

## Alternatifler

- **İkili çerçeve (binary struct):** daha kompakt ama hata ayıklama zor ve
  ekran firmware'iyle uzlaşma gerektirir; ASCII format HMI tarafında yaygın.
- **JSON veya Modbus ASCII:** ayrıştırma için ek kütüphane/maliyet getirir.
- **Doğrudan HAL UART kullanımı:** `UartRaw` ring/DMA altyapısı yeniden
  kullanılmaz; kesme tabanlı TX/RX yönetimi uygulamaya dağılır.

## Doğrulama ve Açık Sorular

- Ekran tarafı protokolü (115200 8N1, `<...>` / `$...>`) HMI geliştiricisiyle
  teyit edilmeli `[DOĞRULANMALI]`.
- `HMI_Display_SetRxCallback` ve `SetTxData` nihai uygulamada nereden
  çağrılacak? `[DOĞRULANMALI]`
- Doğrulama: STM32CubeIDE Debug build + gerçek ekran veya USB-UART terminali
  ile çerçeve testi.
