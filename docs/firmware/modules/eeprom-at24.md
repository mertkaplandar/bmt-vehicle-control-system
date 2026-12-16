# `EEPROM_AT24` — I2C AT24 EEPROM Sürücüsü

**Dosyalar:** `fw/Core/Inc/EEPROM_AT24.h`, `fw/Core/Src/EEPROM_AT24.c`
**Bağımlılık:** `I2C_Driver` (`I2C_DrvHandle_t`, `I2C_Drv_Master_*`) (`EEPROM_AT24.h:4,29`)

## 1. Sorumluluk / Kapsam

- AT24CS64 uyumlu I2C EEPROM'lar için **asenkron, callback tabanlı** okuma,
  sayfa hizalı yazma ve tüm bellek alanını `0xFF` ile silme işlemleri sağlar
  (`EEPROM_AT24.c:75-93,162-195,261-289`).
- Yazma sonrası isteğe bağlı **okuma-geri-doğrulama** (`verify_after_write`)
  ve isteğe bağlı **WP (write protect) pin** kontrolü (`EEPROM_AT24.h:28-45,48-50`).
- Çok parçalı (sayfa sınırını aşan) yazma işlemlerini zincirleme callback'lerle
  sürdürür (`EEPROM_AT24.c:95-160`).
- **Sabitler (`EEPROM_AT24.h:8-14`):** 7-bit adres `0x50` (yazma `0xA0`, okuma
  `0xA1`), kapasite `8192` B (AT24CS64 = 64 Kbit), sayfa boyutu `32` B,
  `EEPROM_AT24_MAX_WRITE_TIME_MS = 5U` (tanımlı; kodda kullanımı yok `[DOĞRULANMALI]`).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Öğe | Değer | Kanıt |
|---|---|---|
| Çevre birimi | I2C2 (`hi2c2`) | `main.c:206`; `hw/exports/bom.csv:75` U3 AT24CS64 |
| Pinler | PB10 SCL, PB11 SDA | `.ioc:219-222`; netlist U3.6/U3.5 |
| Hız | `I2C_SPEED_STANDARD` (100 kHz) — init'te açıkça ayarlanır | `EEPROM_AT24.c:21`; `I2C_Driver.h:40-46` |
| I2C handle | Modül kendi `dev->i2c_drv` handle'ını `I2C_Drv_Init` + `SetSpeed` ile kurar | `EEPROM_AT24.c:20-21` |
| Kesme | `I2C2_EV/ER_IRQHandler` → `eeprom_at24_handle.i2c_drv` | `stm32f4xx_it.c:384-407` |
| WP pini | `InitWithWP` / `SetWriteProtect` / `IsWriteProtected`; donanımda WP bağlı mı `[DOĞRULANMALI]` | `EEPROM_AT24.c:26-38,53-63` |

`main.c` demo koşumunda `EEPROM_AT24_Init(&eeprom_at24_handle, &hi2c2, true)`
(`main.c:206`; `verify_after_write=true`) ve `EEPROM_AT24_Process(&eeprom_at24_handle)`
(`main.c:237`) çağrılır; demo koşumda `Write`/`Read`/`EraseAll` çağrısı yoktur.

## 3. Arayüzler ve Veri Akışı

| API (`EEPROM_AT24.h:47-67`) | Davranış | Kanıt |
|---|---|---|
| `EEPROM_AT24_Init(dev, hi2c, verify_after_write)` | Sıfırlar; `I2C_Drv_Init` + `SetSpeed(STANDARD)`; WP devre dışı | `EEPROM_AT24.c:12-24` |
| `EEPROM_AT24_InitWithWP(dev, hi2c, verify, wp_port, wp_pin)` | Init + WP etkin; WP pini `RESET` (yazma açık) | `EEPROM_AT24.c:26-38` |
| `EEPROM_AT24_DeInit(dev)` | `I2C_Drv_DeInit`; WP pasif | `EEPROM_AT24.c:40-45` |
| `EEPROM_AT24_Process(dev)` | `I2C_Drv_Process(&dev->i2c_drv)` | `EEPROM_AT24.c:47-51` |
| `EEPROM_AT24_Write(dev, addr, data, len, cb, arg)` | Sayfa hizasına göre ilk parçayı `I2C_Drv_Master_MemWrite` ile başlatır; kalanı callback zinciri yazar | `EEPROM_AT24.c:162-195` |
| `EEPROM_AT24_Read(dev, addr, data, len, cb, arg)` | `I2C_Drv_Master_MemRead` (2 bayt adres) ile okur; callback `read_complete` | `EEPROM_AT24.c:75-93,68-73` |
| `EEPROM_AT24_EraseAll(dev, cb, arg)` | Tüm 8 KB alanı sayfa sayfa `0xFF` yazıp isteğe bağlı doğrular | `EEPROM_AT24.c:261-289,198-259` |
| `EEPROM_AT24_SetWriteProtect(dev, protect)` | WP pini `SET`/`RESET` | `EEPROM_AT24.c:53-57` |
| `EEPROM_AT24_IsWriteProtected(dev)` | WP pini `SET` ise `true` | `EEPROM_AT24.c:59-63` |
| `EEPROM_AT24_GetCapacity/GetPageSize` | 8192 / 32 | `EEPROM_AT24.c:65-66` |

**Argüman kontrolleri (`EEPROM_AT24.c:77-80,164-167,263-265`):**
`dev/data` NULL değil, `len>0`, `mem_addr + len <= 8192`, `operation_pending`
false, WP etkinse yazma korumalı değil olmalıdır. (Read yolunda WP kontrolü
kodda da bulunmakta; yorum "Read allowed even when WP" diyor → çelişki, §5.)

**Yazma zinciri (`EEPROM_AT24.c:162-195,95-145`):**
- İlk parça boyutu `page_remaining = 32 - (mem_addr % 32)` ile sınırlıdır,
  `chunk = min(len, page_remaining)`.
- `current_mem_addr += chunk`, `write_src += chunk`, `remaining_len -= chunk`.
- `eeprom_at24_write_page_complete`: `ok` değilse `ERR_TIMEOUT`; `verify_after_write && !is_erase_op`
  ise doğrulama okumasını kuyruklar; aksi halde `remaining_len>0` iken sonraki
  sayfa boyutu parçayı yazar, bitince `EEPROM_AT24_OK` döner.

**Okuma tamamlanması (`EEPROM_AT24.c:68-73`):** `operation_pending=false`;
callback `OK` veya `ERR_TIMEOUT`.

## 4. Durum Makinesi / Zamanlama / Hata

- **Durum:** `operation_pending`, `current_mem_addr`, `remaining_len`,
  `write_src`, `read_dst`, `is_erase_op`, `verify_buffer[32]`
  (`EEPROM_AT24.h:35-45`). Aynı handle'da eşzamanlı tek işlem; ikinci istek
  `operation_pending` nedeniyle reddedilir.
- **Hata kodları (`EEPROM_AT24.h:16-24`):** `OK`, `ERR_BUSY`,
  `ERR_INVALID_ARG`, `ERR_I2C_QUEUE_FULL`, `ERR_WRITE_PROTECTED`,
  `ERR_VERIFY_FAILED`, `ERR_TIMEOUT`.
- **Zamanlama:** Kendi zamanlayıcısı yoktur; I2C işlem tamamlanması
  `I2C_Drv_Process` (`EEPROM_AT24_Process` içinde) ve HAL/I2C callback'lerine
  bağlıdır. `EEPROM_AT24_MAX_WRITE_TIME_MS` kodda kullanılmıyor.
- **Doğrulama (`EEPROM_AT24.c:106-116,147-160`):** Başarılı yazma sonrası
  `current_mem_addr - verify_buffer[0]` adresinden `verify_buffer[0]` bayt
  okunur; `memcmp(verify_buffer, write_src - chunk, chunk)` ile karşılaştırılır.
- **Erase akışı (`EEPROM_AT24.c:198-259,261-289`):** `eeprom_at24_erase_page`
  `0xFF` deseniyle başlar; her sayfa yazımından sonra isteğe bağlı doğrulama
  okuması yapılır, veri tamamen `0xFF` değilse `ERR_VERIFY_FAILED`.

## 5. Bilinen Statik Bulgular `[DOĞRULANMALI]`

1. **Doğrulama tamponu boyut alanı çakışması:** `verify_buffer[0]`, hem okunacak
   parça uzunluğu (`EEPROM_AT24.c:110,138,181`) hem de okunan ilk veri baytı olarak
   kullanılır. Okuma `verify_buffer`'a yazdığında `verify_buffer[0]` veriyle ezilir;
   sonra `eeprom_at24_verify_complete` `chunk = verify_buffer[0]` (artık okunan veri
   baytı) alır (`EEPROM_AT24.c:150-152`) ve karşılaştırma adresi/uzunluğu yanlış
   olabilir.
2. **Doğrulama sonrası tekrar-döngü riski:** Başarılı doğrulamada
   `eeprom_at24_verify_complete` → `eeprom_at24_write_page_complete(true, dev)`
   çağrılır (`:159`); `verify_after_write` hâlâ `true` ve `is_erase_op` false
   olduğundan aynı koşul yeniden doğrulama okuması kuyruklar (`:106-111`).
   `remaining_len` ilerlemediği için yazma tamamlanmadan döngü oluşabilir.
3. **Erase doğrulama döngüsü:** `eeprom_at24_erase_verify_complete` başarıda
   `eeprom_at24_erase_page_complete(true, dev)` çağırır (`:258`); `verify_after_write`
   true ise bu fonksiyon yeniden doğrulama okuması başlatır (`:208-218`), sayfa
   ilerlemesi (`:220-233`) atlanabilir → döngü riski.
4. **Read + WP kontrolü:** Yorum "Read allowed even when WP" (`EEPROM_AT24.c:80`)
   derken kod WP korumalıysa okumayı reddeder (`return false`).
5. **I2C2 çift handle:** `EEPROM_AT24_Init` içi `I2C_Drv_Init(&dev->i2c_drv, hi2c2)`
   (`EEPROM_AT24.c:20`) `main.c:202`'deki `i2c2_drv` handle'ı ile aynı `hi2c2`
   ve registry slotunu paylaşır (`docs/firmware/drivers/i2c-driver.md` §5.2).

## 6. Açık Sorular

- `verify_after_write` doğrulama akışı yukarıdaki çakışma/döngü bulguları
  giderilmeden mi kullanılacak? `[DOĞRULANMALI]`
- Kartta WP pini fiziksel olarak bağlı mı? `InitWithWP` kullanılacak mı?
  `[DOĞRULANMALI]`
- AT24CS64'ün 32 B sayfa yazma süresi (~5 ms) için bekleme/tick kontrolü
  `I2C_Driver`'a mı bırakılacak, burada mı uygulanacak? `[DOĞRULANMALI]`
