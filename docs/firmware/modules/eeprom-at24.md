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
  `EEPROM_AT24_MAX_WRITE_TIME_MS = 5U` (tanımlı; kodda kullanılmıyor).
- **Düzeltilen doğrulama akışı:** `verify_len` alanı ile parça uzunluğu ayrı tutulur;
  `verify_phase` bayrağı ile doğrulama sırasında tekrar kuyruklama engellenir;
  WP pini **okumayı engellemez** (yalnız yazma/silme kilitlenir).

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Öğe | Değer | Kanıt |
|---|---|---|
| Çevre birimi | I2C2 (`hi2c2`) | `main.c:220`; `hw/exports/bom.csv:75` U3 AT24CS64 |
| Pinler | PB10 SCL, PB11 SDA | `.ioc:219-222`; netlist U3.6/U3.5 |
| Hız | `I2C_SPEED_STANDARD` (100 kHz) — init'te açıkça ayarlanır | `EEPROM_AT24.c:21`; `I2C_Driver.h:40-46` |
| I2C handle | Modül kendi `dev->i2c_drv` handle'ını `I2C_Drv_Init` + `SetSpeed` ile kurar (I2C2'nin tek handle'ı) | `EEPROM_AT24.c:20-21` |
| Kesme | `I2C2_EV/ER_IRQHandler` → `eeprom_at24_handle.i2c_drv` | `stm32f4xx_it.c:384-407` |
| WP pini | **GND'ye çekili** — yazma koruması pasif; `InitWithWP` kullanılmayacak, `IsWriteProtected` her zaman `false` | `EEPROM_AT24.c:26-38,53-63` |

`main.c` demo koşumunda `EEPROM_AT24_Init(&eeprom_at24_handle, &hi2c2, true)`
(`main.c:220`; `verify_after_write=true`) ve `EEPROM_AT24_Process(&eeprom_at24_handle)`
(`main.c:266`) çağrılır; demo koşumda `Write`/`Read`/`EraseAll` çağrısı yoktur.

## 3. Arayüzler ve Veri Akışı

| API (`EEPROM_AT24.h:47-67`) | Davranış | Kanıt |
|---|---|---|
| `EEPROM_AT24_Init(dev, hi2c, verify_after_write)` | Sıfırlar; `I2C_Drv_Init` + `SetSpeed(STANDARD)`; WP devre dışı | `EEPROM_AT24.c:12-24` |
| `EEPROM_AT24_InitWithWP(dev, hi2c, verify, wp_port, wp_pin)` | Init + WP etkin; WP pini `RESET` (yazma açık) | `EEPROM_AT24.c:26-38` |
| `EEPROM_AT24_DeInit(dev)` | `I2C_Drv_DeInit`; WP pasif | `EEPROM_AT24.c:40-45` |
| `EEPROM_AT24_Process(dev)` | `I2C_Drv_Process(&dev->i2c_drv)` | `EEPROM_AT24.c:47-51` |
| `EEPROM_AT24_Write(dev, addr, data, len, cb, arg)` | Sayfa hizasına göre ilk parçayı `I2C_Drv_Master_MemWrite` ile başlatır; kalanı callback zinciri yazar | `EEPROM_AT24.c:169-203` |
| `EEPROM_AT24_Read(dev, addr, data, len, cb, arg)` | `I2C_Drv_Master_MemRead` (2 bayt adres) ile okur; **WP kontrolü yok** (yalnız yazma/silme kilitlenir); callback `read_complete` | `EEPROM_AT24.c:75-93,68-73` |
| `EEPROM_AT24_EraseAll(dev, cb, arg)` | Tüm 8 KB alanı sayfa sayfa `0xFF` yazıp isteğe bağlı doğrular | `EEPROM_AT24.c:275-303,198-259` |
| `EEPROM_AT24_SetWriteProtect(dev, protect)` | WP pini `SET`/`RESET` | `EEPROM_AT24.c:53-57` |
| `EEPROM_AT24_IsWriteProtected(dev)` | WP pini `SET` ise `true` | `EEPROM_AT24.c:59-63` |
| `EEPROM_AT24_GetCapacity/GetPageSize` | 8192 / 32 | `EEPROM_AT24.c:65-66` |

**Argüman kontrolleri (`EEPROM_AT24.c:77-83,171-177,277-283`):**
`dev/data` NULL değil, `len>0`, `mem_addr + len <= 8192`, `operation_pending`
false, **WP etkinse yazma/silme** korumalı değil olmalıdır. **Read WP kontrolü yok.**

**Yazma zinciri (`EEPROM_AT24.c:95-150,169-203`):**
- İlk parça boyutu `page_remaining = 32 - (mem_addr % 32)` ile sınırlıdır,
  `chunk = min(len, page_remaining)`; `verify_len = chunk` kaydedilir.
- `current_mem_addr += chunk`, `write_src += chunk`, `remaining_len -= chunk`.
- `eeprom_at24_write_page_complete`: `ok` değilse `ERR_TIMEOUT`;
  `verify_after_write && !is_erase_op && !verify_phase` ise **doğrulama
  okumasını kuyruklar** (`verify_phase=true`); aksi halde `remaining_len>0` iken
  sonraki sayfa boyutu parçayı yazar, bitince `EEPROM_AT24_OK` döner.
- `verify_phase=true` iken `write_page_complete` doğrulama dalına **girmez**
  (döngü koruması).

**Doğrulama tamamlanması (`EEPROM_AT24.c:152-167`):** `chunk = verify_len`;
`memcmp(verify_buffer, write_src - chunk, chunk)` karşılaştırması; başarılıysa
`eeprom_at24_write_page_complete(true, dev)` → zincir devam eder.

**Okuma tamamlanması (`EEPROM_AT24.c:68-73`):** `operation_pending=false`;
callback `OK` veya `ERR_TIMEOUT`.

## 4. Durum Makinesi / Zamanlama / Hata

- **Durum:** `operation_pending`, `current_mem_addr`, `remaining_len`,
  `write_src`, `read_dst`, `is_erase_op`, `verify_buffer[32]`,
  `verify_len`, `verify_phase` (`EEPROM_AT24.h:35-46`). Aynı handle'da
  eşzamanlı tek işlem; ikinci istek `operation_pending` nedeniyle reddedilir.
- **Hata kodları (`EEPROM_AT24.h:16-24`):** `OK`, `ERR_BUSY`,
  `ERR_INVALID_ARG`, `ERR_I2C_QUEUE_FULL`, `ERR_WRITE_PROTECTED`,
  `ERR_VERIFY_FAILED`, `ERR_TIMEOUT`.
- **Zamanlama:** Kendi zamanlayıcısı yoktur; I2C işlem tamamlanması
  `I2C_Drv_Process` (`EEPROM_AT24_Process` içinde) ve HAL/I2C callback'lerine
  bağlıdır. `EEPROM_AT24_MAX_WRITE_TIME_MS` kodda kullanılmıyor.
- **Doğrulama (yazma):** Başarılı yazma sonrası `vaddr = current_mem_addr - verify_len`
  adresinden `verify_len` bayt okunur; `memcmp(verify_buffer, write_src - verify_len,
  verify_len)` ile karşılaştırılır. `verify_phase` bayrağı tekrarlı kuyruklamayı
  engeller.
- **Erase akışı:** `eeprom_at24_erase_page` `0xFF` deseniyle başlar; her sayfa
  yazımından sonra `verify_after_write && !verify_phase` ise doğrulama okuması
  yapılır (`verify_phase=true`); veri tamamen `0xFF` değilse `ERR_VERIFY_FAILED`.
  `verify_phase=true` iken `erase_page_complete` doğrulamayı tekrar kuyruklamaz.

## 5. Bilinen Statik Bulgular (Çözüldü)

1. **Doğrulama tamponu boyut alanı çakışması:** `EEPROM_AT24.h:44` `verify_len`
   alanı eklendi; `verify_buffer[0]` artık veri tamponu olarak kullanılır, parça
   uzunluğu `verify_len`'de ayrı tutulur. `EEPROM_AT24.c:189,143,201` güncellendi.
2. **Doğrulama sonrası tekrar-döngü riski:** `verify_phase` bayrağı
   (`EEPROM_AT24.h:45`) eklendi; `write_page_complete`/`erase_page_complete`
   `verify_phase=true` iken doğrulama dalına girmez. `verify_complete` callback'i
   `verify_phase=false` yapıp zinciri devam ettirir.
3. **Erase doğrulama döngüsü:** `erase_verify_complete` başarıda
   `erase_page_complete(true, dev)` çağırır; `verify_phase=true` olduğu için
   tekrar doğrulama kuyruklanmaz; sayfa ilerlemesi (`remaining_len`) normal
   devam eder.
4. **Read + WP kontrolü:** `EEPROM_AT24_Read` (`EEPROM_AT24.c:80`) WP kontrolü
   kaldırıldı; yorum "Read AT24'te WP pininden bağımsızdır" ile uyumlu.
5. **I2C2 çift handle:** `i2c2_drv` kaldırıldı; I2C2'nin tek handle'ı
   `eeprom_at24_handle.i2c_drv`. `main.c` ana döngüsünde `EEPROM_AT24_Process`
   çağrılır, `I2C_Drv_Process(&i2c2_drv)` yok.

## 6. Açık Sorular (Kullanıcı kararlarıyla çözüldü)

- **WP pini:** GND'ye çekili — yazma koruması **pasif**; `InitWithWP` kullanılmayacak,
  `IsWriteProtected` her zaman `false` dönecek.
- **Sayfa yazma süresi (~5 ms):** `I2C_Driver` callback tabanlı asenkron olduğu için
  ayrı bekleme/tick kontrolü gerekmiyor; `I2C_Drv_Process` ana döngüde çağrıldıkça
  işlemler zincirleniyor.
- `verify_after_write=true` **varsayılan kalacak**; her sayfa sonrası doğrulama
  okuması (+1 I2C işlem) güvenilirlik için kabul edilebilir.
