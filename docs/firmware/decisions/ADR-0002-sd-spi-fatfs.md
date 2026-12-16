# ADR-0002 — SD Kart Üzerinde FATFS (exFAT/LFN) ve Yazılımsal Zaman Damgası

| Alan | Değer |
|---|---|
| Durum | Kabul edildi (uygulama mevcut; hedef doğrulama bekliyor `[DOĞRULANMALI]`) |
| Tarih | 2026-12-11 (plan) / 2026-12-16 (ADR'ye dönüştürme) |
| Kaynak plan | `docs/firmware/plans/2026-12-11-sd-spi-fatfs.md` |
| İlgili | `docs/firmware/modules/sd-tools.md`, `docs/firmware/modules/sd-logger.md` |

## Bağlam

SD kart ham sektör sürücüsü (ADR-0001) üzerinde dosya sistemi ve loglama
gereklidir. `.ioc` FatFs yapılandırması `_CODE_PAGE=437`, `_USE_LFN=3`,
`_FS_EXFAT=1`, `_FS_NORTC=0` değerlerini içerir. Kartta CD pini yoktur ve
kartta RTC pili/donanım saati bulunmamaktadır (`.ioc`'ta LSE/32.768 kHz
kristal sembolü olsa da firmware RTC kullanmıyor; `docs/hardware/board-notes.md`).

Hedef: SD kart üzerinde FATFS (exFAT + LFN) kullanmak ve dosya zaman
damgalarını boot-relatif yazılımsal sayaçla üretmek.

## Karar

1. `SpiRaw` → `SD_Tools` (ham 512 B sektör, bloklayıcı) → `user_diskio.c`
   (`Diskio_drvTypeDef USER_Driver`) → FATFS → basit log sarmalayıcı katmanı
   kullanılır (`fatfs.c:31-39`; `user_diskio.c:53-64,73-177`).
2. `USER_initialize` `SpiRaw_Init(&g_spi, &hspi3, SD_CS_GPIO_Port, SD_CS_Pin)`
   ve `SD_Init(&g_sd, &g_spi, NULL, 0, true)` çağırır
   (`user_diskio.c:73-83`).
3. `USER_read`/`USER_write` doğrudan `SD_ReadSectors`/`SD_WriteSectors`'a
   yönlendirilir; `USER_ioctl` sektör sayısı/boyutu/blok boyu bilgisini döner
   (`user_diskio.c:108-176`).
4. **Zaman damgası:** RTC yerine `g_boot_seconds` monotonik yazılımsal sayacı
   kullanılır; `get_fattime()` bu sayacı `2026-01-01 00:00:00` başlangıcına
   ekleyerek FatFs `DWORD` formatına çevirir (`fatfs.c:46-66`). Sayaç
   `FatFS_TimeTick()` ile `HAL_GetTick()`'ten güncellenir (`fatfs.c:69-75`).
5. Loglama için `SD_Logger_Init/Write/Close` arayüzü sağlanır; her açılışta
   bir sonraki `log_NNN.txt` dosyası oluşturulur ve her yazımda `f_sync` yapılır
   (`SD_Logger.c:29-67`).

## Sonuçlar

**Olumlu**
- RTC donanımı/pili gerektirmez; log dosyaları geçerli FatFs zaman damgası alır.
- Katmanlar net ayrılmıştır; FATFS yapılandırması CubeMX üretimiyle uyumludur.

**Olumsuz / Dikkat**
- Yazılımsal saat boot'a göre sıfırdan başlar; gerçek takvim zamanı değildir
  ve yeniden başlatmada sıfırlanır.
- `get_fattime()` ay hesabı 31 gün sabit varsayar (`fatfs.c:62`); uzun süreli
  çalışmada tarih kayabilir `[DOĞRULANMALI]`.
- `FatFS_TimeTick()` mevcut kodda hiçbir yerden çağrılmıyor; bu nedenle
  `g_boot_seconds` ilerlemez ve tüm dosyalar 2026-01-01 00:00:00 damgası alır
  (`docs/firmware/modules/sd-logger.md` §5).
- CD pini atanmadı; `USER_status` daima kart var varsayar (`SD_IsPresent` → `true`).
- `SD_Logger_*` mevcut `main.c` akışına bağlı değildir `[DOĞRULANMALI]`.

## Alternatifler

- **RTC + LSE ile gerçek saat:** donanımda 32.768 kHz kristal (Y1) var ancak
  firmware'de RTC init kullanılmıyor; pil/yedekleme ve sürücü eklenmesi gerekir.
- **LittleFS/özel ham log formatı:** FatFs zaten `.ioc`'ta yapılandırılmış ve
  standart dosya erişimi (PC'de okunabilir log) sağlar.
- **`_FS_NORTC=1` (sabit zaman):** dosya zaman damgaları tamamen sabit olurdu;
  boot-relatif saat daha bilgilendiricidir.

## Doğrulama ve Açık Sorular

- `FatFS_TimeTick()` çağrısı nereye eklenecek (ana döngü / SysTick / görev)?
  `[DOĞRULANMALI]`
- Plan dokümanında `Log_API` ve `SD_SPI_Driver` adları geçiyor; uygulamada
  `SD_Logger` ve `SD_Tools` kullanılmıştır.
- `_USE_LFN=3` için heap boyutu yeterli mi? `[DOĞRULANMALI]`
- Hedef SD kart markası/boyutu ve exFAT formatlama testi hedefte yapılmalıdır.
