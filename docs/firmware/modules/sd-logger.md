# `SD_Logger` ve FATFS Zaman Tabanı

**Dosyalar:** `fw/Core/Inc/SD_Logger.h`, `fw/Core/Src/SD_Logger.c`,
`fw/FATFS/App/fatfs.c`, `fw/FATFS/App/fatfs.h`
**Bağımlılık:** FatFs (`f_mount`, `f_open`, `f_write`, `f_sync`, `f_close`,
`f_opendir`/`f_readdir`, `USERFatFS`, `USERFile`, `USERPath`)

## 1. Sorumluluk / Kapsam

- **`SD_Logger`:** SD karttaki FatFs biriminde sıralı log dosyaları oluşturur
  (`log_NNN.txt`), printf-formatlı satır ekler ve kapatır (`SD_Logger.h:4-6`).
  - `SD_Logger_Init`: `f_mount(&USERFatFS, USERPath, 1)`, en büyük `log_XXX.txt`
    numarasını bulup bir sonrakiyle `FA_CREATE_ALWAYS | FA_WRITE` açar
    (`SD_Logger.c:29-39`).
  - `SD_Logger_Write(fmt, ...)`: `vsnprintf` ile 256 B tampona yazar, sonunda
    `\n` yoksa ekler, `f_write` + `f_sync`; hatalı durumda `false`
    (`SD_Logger.c:41-59`).
  - `SD_Logger_Close`: `f_close`, `g_log_file=NULL`, `f_mount(NULL, USERPath, 0)`
    (`SD_Logger.c:61-67`).
- **`fatfs.c` zaman tabanı:** `get_fattime()` (FatFs dosya zaman damgası) monotonic
  yazılımsal sayaç `g_boot_seconds`'tan tarih/saat üretir; `FatFS_TimeTick()`
  bu sayacı `HAL_GetTick()` ile günceller (`fatfs.c:26-29,46-75`).
  `MU_FATFS_Init` `USER_Driver`'ı bağlar (`fatfs.c:31-39`).

> **Durum:** `SD_Logger_*` fonksiyonları `main.c`/`Core/Src` içinde hiçbir yerden
> çağrılmıyor; `FatFS_TimeTick()` de çağrılmıyor (bkz. §5). Modül hazırlanmış
> ancak demo akışına bağlanmamıştır.

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

- `SD_Logger` doğrudan donanım erişmez; FatFs → `user_diskio` → `SD_Tools` →
  `SPI_Driver` (SPI3 + PA15 CS + DMA Stream0/7) zincirini kullanır
  (`docs/firmware/modules/sd-tools.md`).
- Zaman tabanı `HAL_GetTick()` (SysTick) kullanır; RTC bağımlılığı yoktur
  (`fatfs.c:46-75`).
- `.ioc` FATFS yapılandırması: `_CODE_PAGE=437`, `_USE_LFN=3`, `_FS_EXFAT=1`,
  `_FS_NORTC=0` (RTC olmadığından `get_fattime` kullanılır).

## 3. Arayüzler ve Veri Akışı

| API | Davranış | Kanıt |
|---|---|---|
| `SD_Logger_Init(void)` | Mount + sonraki `log_NNN.txt` dosyasını oluşturur; global `g_log_file=&USERFile` | `SD_Logger.c:29-39` |
| `SD_Logger_Write(const char *fmt, ...)` | Formatlı satır + `\n` ekle, `f_write` ve `f_sync` | `SD_Logger.c:41-59` |
| `SD_Logger_Close(void)` | `f_close`, dosya kapatma, unmount | `SD_Logger.c:61-67` |
| `get_fattime(void)` | FatFs `DWORD` timestamp; 1980 tabanlı bit alanları | `fatfs.c:46-66` |
| `FatFS_TimeTick(void)` | `g_boot_seconds` güncelleme | `fatfs.c:69-75` |

**Dosya numarası bulma (`prv_FindNextLogNumber`, `SD_Logger.c:9-27`):**
Kök dizini tarar; `strlen(fname)==11`, `log_` önek ve `.txt` sonek kontrolü
(`log_XXX.txt`, 3 hane); `atoi` ile en büyük numara + 1 döner. Dizini açamazsa
1 döner. `max_num+1` 3 haneyi aşarsa `%03u` 4+ haneye genişler, tarama koşulu
(`len==11`) bu dosyaları bir daha bulamaz `[DOĞRULANMALI]`.

**Zaman damgası hesabı (`fatfs.c:46-66`):** `g_boot_seconds` saniyeye bölünür:
`saniye = t % 86400` → saat/dakika/saniye; `gün = t / 86400`; başlangıç
`year=2026, month=1, day=1`. `while (day > 31) { day -= 31; month++; ... }`
ay uzunluklarını (28/30/31) hesaba katmaz; 31 günlük kaba ayda tarih kayar
(`[DOĞRULANMALI]` — log zaman damgası doğruluğu için kabul edilir mi?).

## 4. Durum Makinesi / Zamanlama / Hata

- **Durum:** `static FIL *g_log_file` (`NULL` = kapalı) (`SD_Logger.c:7`);
  `g_boot_seconds`, `g_last_tick` (`fatfs.c:27-28`).
- **Zamanlama:** `FatFS_TimeTick()` çağrıldıkça `HAL_GetTick()` farkını 1000 ms'ye
  tamamlayıp `g_boot_seconds`'a ekler (`fatfs.c:69-75`). Çağrılmadığı sürece
  `get_fattime()` sabit `2026-01-01 00:00:00` döner `[DOĞRULANMALI]`.
- **Hata durumları:**
  - Init'te `f_mount` veya `f_open` başarısız → `false`, `g_log_file` önceki
    değerinde kalır (önceki açık dosya varsa kapanmaz) (`SD_Logger.c:30-38`).
  - Write: `g_log_file==NULL`, `vsnprintf` hata/taşma (`len<=0 || len>=256`),
    `f_write` kısmi yazma (`bw != len`), `f_sync` hatası → `false`
    (`SD_Logger.c:42-58`).
  - Close: dosya yoksa `true`; `f_close` sonucu döner (`SD_Logger.c:61-67`).
- **Bayrak/istatistik yoktur.**

## 5. Bilinen Statik Bulgular `[DOĞRULANMALI]`

1. **`SD_Logger_*` demo akışına bağlı değil:** `main.c` ve diğer `Core/Src`
   dosyalarında `SD_Logger_` çağrısı bulunmuyor (grep). Log dosyası oluşturulmaz.
2. **`FatFS_TimeTick` çağrılmıyor:** `fatfs.c` dışında hiçbir çağrı yok; dosya
   tarihleri sabit 2026-01-01 00:00:00 kalır.
3. **31 gün sabit ay hesabı:** `get_fattime()` ay/gün taşması 31 gün üzerinden
   yapılıyor; gerçek takvimle 1–3 gün kayabilir.
4. **`f_mount(NULL, USERPath, 0)` parametreleri:** `SD_Logger_Close` mount'u
   kaldırırken `immediately=0` yani gecikmeli kaldırma kullanıyor
   (`SD_Logger.c:65`); tekrar init çağrısında davranış hedefte doğrulanmalı.
5. **Çoklu 3 haneden büyük numara:** `log_1000.txt` gibi dosyalar taramada
   bulunamaz.
6. **FATFS konfigürasyonu:** `.ioc`'ta `_USE_LFN=3` (heap kullanımı) ve
   `_FS_EXFAT=1`; projede heap ayarı (`_Min_Heap_Size`) boyutunun LFN/exFAT
   ihtiyacına yeterliliği linker script'ten doğrulanmalı `[DOĞRULANMALI]`.

## 6. Açık Sorular

- `SD_Logger_Init/Write/Close` nihai uygulamada nereden çağrılacak (boot,
  periyodik log görevi, hata kaydı)? `[DOĞRULANMALI]`
- `FatFS_TimeTick` nereden düzenli çağrılacak? RTC kullanılacak mı yoksa
  boot-relatif yazılımsal saat yeterli mi? `[DOĞRULANMALI]`
- Log dosyası rotasyonu/boyut limiti gerekiyor mu; `log_NNN` formatı yeterli mi?
  `[DOĞRULANMALI]`
- `SD_Logger_Write` her çağrıda `f_sync` yapıyor (SD karta flush); performans
  kabul edilebilir mi? `[DOĞRULANMALI]`
