# ADR-0001 — SD Kart için `SpiRaw` Üzerinde Ham Sektör Sürücüsü (`SD_Tools`)

| Alan | Değer |
|---|---|
| Durum | Kabul edildi (uygulama mevcut; hedef doğrulama bekliyor `[DOĞRULANMALI]`) |
| Tarih | 2026-12-11 (plan) / 2026-12-16 (ADR'ye dönüştürme) |
| Kaynak plan | `docs/firmware/plans/2026-12-11-sd-spi-driver.md` |
| İlgili | `docs/firmware/modules/sd-tools.md`, `docs/firmware/drivers/spi-driver.md`, `docs/firmware/drivers/spi-driver.md` |

## Bağlam

STM32F407VGT6 üzerinde SD kart SPI3 hattına bağlanır (PB3 SCK, PB4 MISO,
PB5 MOSI, PA15 yazılımsal CS; `docs/hardware/pinmap.md`). Mevcut `SpiRaw`
(`SPI_Driver`) DMA tabanlı asenkron transfer ve kritik bölge/abort kurtarma
sağlar; SD kart için ek olarak SD fiziksel katman SPI modu (komut/yanıt, CRC7,
CRC16, veri token'ları, init zaman aşımları) ve 512 B sektör API'si gerekir.

Plan hedefi: `SD_SPI_Driver` adıyla ham sektör (512 B) SD sürücüsünü mevcut
`SpiRaw` üzerine inşa etmek; dosya sistemi, çoklu blok optimizasyonu ve wear
leveling yapmamak. Uygulamada bu modül `fw/Core/{Inc,Src}/SD_Tools.*` olarak
adlandırılmıştır (`docs/firmware/modules/sd-tools.md`).

## Karar

1. `SpiRaw` DMA asenkron API'si üzerinde **bloklayıcı bekleme döngüsü** (`prv_SpiXferBlocking`:
   `SpiRaw_TransmitReceiveAsync` + `SpiRaw_IsBusy`/`SpiRaw_Process` + timeout →
   `SpiRaw_Abort`, `SD_Tools.c:83-106`) içeren ince bir SD katmanı yazılır.
2. SD SPI protokolü uygulanır: CMD0, CMD8, CMD55+ACMD41, CMD58, CMD16, CMD9;
   veri okuma/yazma için CMD17/18/24/25; CRC7 komut, CRC16 veri doğrulaması
   (`SD_Tools.c:49-80,109-246,284-408`).
3. CS yazılımsal yönetilir (`SPI_RAW_CS_MANUAL`, `SpiRaw_CsWrite`).
4. Başlangıçta yavaş saat (prescaler `/128`) kullanılır, init sonrası
   `SpiRaw_SetPrescaler(..., /4)` ile hız artırılır (`SD_Tools.c:304-307,379-382`).
5. Kart tespiti opsiyonel CD parametresiyle API'ye girer ancak donanımda CD
   bağlı olmadığı için `SD_IsPresent()` her zaman `true` döner (`SD_Tools.c:422-430`).
6. Hata koşullarında `false` dönülür; init/komut/veri işlemleri `HAL_GetTick()`
   tabanlı zaman aşımlarıyla sınırlandırılır (`SD_Tools.h:8-11`).

## Sonuçlar

**Olumlu**
- Mevcut `SpiRaw` sürücüsü yeniden kullanılır; SD protokolü ile SPI altyapısı
  ayrılır.
- Zaman aşımları ve kurtarma (`SpiRaw_Abort`) tanımlıdır; sessiz kilitlenme
  riski plan düzeyinde ele alınmıştır.

**Olumsuz / Dikkat**
- Bloklayıcı bekleme döngüsü ana döngüyü uzatabilir (`SD_OP_TIMEOUT_MS=500`).
- Mevcut uygulamada statik bulgular: `SpiRaw_TransmitReceiveAsync` TX/RX
  tamponlarının ikisini de zorunlu tutarken `SD_Tools` okumada `tx=NULL`
  (`:187`), yazmada `rx=NULL` (`:212`) geçirir; `HAL_SPI_*Callback` yönlendirmesi
  yoktur; prescaler `/4` yorumu 21 MHz derken gerçek SPI3 saati (APB1 42 MHz)
  ile 10.5 MHz'dir (`docs/firmware/modules/sd-tools.md` §5).
- `SD_IsPresent` her zaman `true`; kart yokken hata erken yakalanmaz.

## Alternatifler

- **SDIO/4-bit yerine SPI:** donanımda yalnızca SPI3 bağlantısı vardır
  (`docs/hardware/pinmap.md`); SDIO pinleri ayrılmamıştır.
- **HAL `HAL_SD_*` kütüphanesi:** STM32F4 SDIO çevre birimi kullanılmıyor;
  kart SPI3'e bağlı.
- **Tam asenkron (non-blocking) SD katmanı:** uygulama karmaşıklığını artırır;
  plan ilk aşamada bloklayıcı ince katmanı seçmiştir.
- **CD pinli kart algılama:** donanımda CD hattı yok; pin atanması ertelenmiştir
  (`docs/hardware/pinmap.md`).

## Doğrulama ve Açık Sorular

- Tek doğrulama: STM32CubeIDE Debug build + hedefte SD kart ile okuma/yazma
  (`[DOĞRULANMALI]`).
- Plan dokümanında `SD_SPI_Driver.*` adı kullanılmış; uygulamada
  `SD_Tools.*` dosya adları kullanılıyor — isimlendirme farkı belgelenmelidir.
- İlgili spec/plan dosyaları arasında `docs/superpowers/specs/...` yolları
  geçmektedir; bu dosyalar bu depoda yoktur `[DOĞRULANMALI]`.
