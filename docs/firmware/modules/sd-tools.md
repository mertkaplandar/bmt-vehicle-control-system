# `SD_Tools` + `user_diskio` — SD Kart SPI Sürücüsü ve FATFS Köprüsü

**Dosyalar:** `fw/Core/Inc/SD_Tools.h`, `fw/Core/Src/SD_Tools.c`,
`fw/FATFS/Target/user_diskio.c`, `fw/FATFS/App/fatfs.c`
**Bağımlılık:** `SPI_Driver` (`SpiRaw`, `SpiRaw_TransmitReceiveAsync`,
`SpiRaw_SetPrescaler`, `SpiRaw_CsWrite`), `HAL_GetTick` (`SD_Tools.h:4`; `SD_Tools.c:87-105`)

## 1. Sorumluluk / Kapsam

- `SpiRaw` DMA asenkron API'si üzerinde **bloklayıcı (wait-loop)** SD SPI modu
  katmanı: 512 B sektör okuma/yazma, kart init (CMD0/CMD8/CMD55/ACMD41/CMD58/
  CMD16/CMD9), CSD'den kapasite/tipe ayrıştırma (`SD_Tools.c:284-408,249-280`).
- Ham sektör API'si: `SD_Init/DeInit/IsPresent`, `SD_ReadSector(s)`,
  `SD_WriteSector(s)`, `SD_GetInfo` (`SD_Tools.h:31-39`).
- `user_diskio.c`, FatFs `Diskio_drvTypeDef USER_Driver` üzerinden `USER_initialize`,
  `USER_status`, `USER_read`, `USER_write`, `USER_ioctl` çağrılarını
  `SD_Tools`'a köprüler (`user_diskio.c:53-64,73-177`).
- `fatfs.c` `MX_FATFS_Init` ile `USER_Driver`'ı `USERPath`'e bağlar
  (`fatfs.c:31-39`); `USERFatFS`, `USERFile`, `USERPath` global tanımlıdır
  (`fatfs.c:21-24`).
- **Düzeltilen entegrasyon:** SPI HAL callback yönlendirmesi `main.c` USER CODE 4'te,
  NULL tamponları için dummy tamponlar `SD_Tools.c` içinde, prescaler yorumu düzeltilmiştir.

## 2. Kullanılan Donanım / Çevre Birimleri / Pinler

| Öğe | Değer | Kanıt |
|---|---|---|
| Çevre birimi | SPI3 (`hspi3`) | `main.c:58,184,650-665`; `user_diskio.c:79` |
| Pinler | PB3 SCK, PB4 MISO (pull-up), PB5 MOSI | `.ioc:223-233`; `stm32f4xx_hal_msp.c` |
| CS | PA15 (`SD_CS_Pin` = GPIOA PIN15) — yazılımsal, aktif-düşük | `main.h:101-103`; `user_diskio.c:79-80`; `.ioc` `SPI3_NSS` |
| DMA | RX DMA1_Stream0, TX DMA1_Stream7 | `.ioc:30-54`; `main.c:59-60` |
| Kesme | `DMA1_Stream0/7_IRQHandler` + `SPI3_IRQHandler` | `stm32f4xx_it.c:216-225,328-337,342-351` |
| SPI modu | Master, 2LINES, 8-bit, CPOL Low, CPHA 1Edge, MSB first, NSS soft | `main.c:650-658` |
| Başlangıç prescaler | /128 (`SPI3` APB1 42 MHz → ~328 kHz) | `main.c:657`; `SD_Tools.c:304-307` |
| Veri prescaler | Init sonrası /4 (**~10.5 MHz**; eski yorum "21 MHz" düzeltildi) | `SD_Tools.c:379-382` |
| Kart soketi | J21 microSD (Hirose DM3AT-SF-PEJM5); CD pini bağlı değil | `hw/exports/bom.csv`; `SD_Tools.c:422-430` |

## 3. Arayüzler ve Veri Akışı

**SD sabitleri (`SD_Tools.h:8-19`, `SD_Tools.c:4-36`):** `SD_SECTOR_SIZE=512`,
`SD_INIT_TIMEOUT_MS=2000`, `SD_OP_TIMEOUT_MS=500`, `SD_MAX_INIT_RETRIES=1000`,
`SD_DATA_TOKEN_TIMEOUT_MS=100`, komutlar CMD0/8/9/16/17/18/24/25/55/58, ACMD41.

**Public API (`SD_Tools.h:31-39`):**

| Fonksiyon | Davranış | Kanıt |
|---|---|---|
| `SD_Init(sd, spi, cd_port, cd_pin, cd_active_low)` | Handle sıfırlar; CS manual + high; prescaler /128; 80+ saat; CMD0/8/55+41/58/16/9; CSD parse; başarıda `initialized=true` ve prescaler /4 | `SD_Tools.c:284-408` |
| `SD_DeInit(sd)` | CS high + `SpiRaw_DeInit`; `initialized=false` | `SD_Tools.c:410-420` |
| `SD_IsPresent(sd)` | CD pini yok; **her zaman `true`** | `SD_Tools.c:422-430` |
| `SD_ReadSector(sd, lba, buf)` | `SD_ReadSectors(...,1)` | `SD_Tools.c:432-435` |
| `SD_WriteSector(sd, lba, buf)` | `SD_WriteSectors(...,1)` | `SD_Tools.c:437-440` |
| `SD_ReadSectors(sd, lba, buf, count)` | CMD17 (`count=1`) / CMD18 (`>1`); blok başına `prv_ReadBlock`; çoklu okumada stop token | `SD_Tools.c:442-486` |
| `SD_WriteSectors(sd, lba, buf, count)` | CMD24/CMD25; blok başına `prv_WriteBlock`; çoklu yazmada stop token + busy bekleme | `SD_Tools.c:488-537` |
| `SD_GetInfo(sd, info)` | `total_sectors`, `capacity_bytes`, `type` | `SD_Tools.c:539-550` |

**Köprü (`user_diskio.c`):**
- `USER_initialize` (`:73-83`): `pdrv != 0` → `STA_NOINIT`; `SpiRaw_Init(&g_spi,
  &hspi3, SD_CS_GPIO_Port, SD_CS_Pin)` ve `SD_Init(&g_sd, &g_spi, NULL, 0, true)`;
  başarıda `RES_OK` (return tipi `DSTATUS` iken `RES_OK=0` tesadüfen `STA_NOINIT`
  değerine denk gelir `[DOĞRULANMALI]`).
- `USER_status` (`:90-98`): `pdrv != 0` → `STA_NOINIT`; `SD_IsPresent` ? 0 : `STA_NOINIT`.
- `USER_read` (`:108-119`): `SD_ReadSectors` → `RES_OK`/`RES_ERROR`.
- `USER_write` (`#if _USE_WRITE == 1`, `:130-141`): `SD_WriteSectors`.
- `USER_ioctl` (`#if _USE_IOCTL == 1`, `:152-176`): `CTRL_SYNC`→`RES_OK`,
  `GET_SECTOR_COUNT`→`g_sd.total_sectors`, `GET_SECTOR_SIZE`→512,
  `GET_BLOCK_SIZE`→1, diğer→`RES_PARERR`.

**Düşük seviye akış (`prv_SpiXferBlocking`, `SD_Tools.c:83-106`):**
- CS low → `SpiRaw_TransmitReceiveAsync(sd->spi, tx, rx, len, NULL)` →
  `SpiRaw_IsBusy` döngüsünde `SpiRaw_Process` + timeout kontrolü → timeout'ta
  `SpiRaw_Abort` + CS high + `false`; başarıda CS high + `true`.
- `prv_SendCmd` (`:109-151`): 6 baytlık komut (start/tr bit + cmd + 4 B arg +
  CRC7) gönderir; R1 yanıtı `0xFF` olmayana kadar 1 bayt okur (timeout 10 ms/çağrı);
  `resp_len>1` ise kalan yanıt baytlarını okur.
- `prv_ReadBlock` (`:174-196`): 0xFE token bekler, `len+2` bayt okur, CRC16
  doğrular.
- `prv_WriteBlock` (`:199-246`): token gönderir, veri + CRC16 gönderir, 1 bayt
  veri yanıtı okur (`(response & 0x1F) == 0x05`), `0xFF` busy-bitene kadar bekler.

**Kritik sayısal tespit:** SPI3 APB1 üzerinde 42 MHz'dir (`main.c:292`).
Prescaler /128 ≈ 328 kHz (init), /4 = **10.5 MHz** (veri). Eski kod yorumu
`SD_Tools.c:379` "4 = 21 MHz @ 42 MHz APB1" yazıyordu (APB2 84 MHz / 4 = 21 MHz
olurdu). Gerçek SPI3 saati `/4 = 10.5 MHz`'dir — yorum düzeltildi.
SD kart init sonrası yüksek hızda çalışıp çalışmadığı hedefte ölçülmeli `[DOĞRULANMALI]`.

## 4. Durum Makinesi / Zamanlama / Hata

- **Durum:** `SD_Handle_t` (`SD_Tools.h:21-29`): `spi`, `cd_port/pin`,
  `cd_active_low`, `initialized`, `card_type`, `total_sectors`. `SD_Init` tüm
  yapıyı sıfırdan kurar.
- **Zamanlama:** Tüm timeout'lar `HAL_GetTick()` tabanlıdır; init 2000 ms,
  işlem 500 ms, data token 100 ms, tek SPI çağrısı 10 ms. `prv_SpiXferBlocking`
  bekleme döngüsü bloklayıcıdır; ana döngüde uzun işlemler sürebilir.
  `SD_Init` içindeki `ACMD41` döngüsü 1000 deneme × (CMD55+ACMD41+≥1 ms) bekler.
- **Hata:** bool dönüşler (`false`), ayrı hata kodu yoktur. Hatalı yolda
  `prv_SendCmd`/`prv_ReadBlock` `false` döndürür; `SD_ReadSectors` çoklu okumada
  hata sonrası stop token gönderir (`SD_Tools.c:462-469`).
- **Kart tipi (`SD_Tools.c:249-280`):** CSD struct 0 → SDSC (v1), struct 1 →
  SDHC/SDXC (v2); kapasite `(c_size+1)*512KB`, `capacity > 2GB` → SDXC.
  `SD_ReadSectors/WriteSectors` SDSC'de adres = `lba*512`, diğerlerinde `lba`
  (`SD_Tools.c:450,496`); `SDHC/SDXC` blok adreslemesi doğru, SDSC için
  byte adresleme ayrıca `CMD16` bloğu 512 yapılmıştır.

## 5. Bilinen Statik Bulgular (Çözüldü)

1. **SPI HAL callback yönlendirmesi eklendi:** `main.c:1022-1040` (USER CODE 4)
   `HAL_SPI_TxRxCpltCallback`/`TxCpltCallback`/`RxCpltCallback`/`ErrorCallback`
   `SpiRaw_TxRxCpltCallback(&g_spi, hspi)` vb. çağırır. `g_spi`
   `user_diskio.c:40` global (extern); `SpiRaw_*Callback` guard'ları
   `drv==NULL || hspi != drv->hspi` ile güvenli.
2. **NULL tampon argümanları düzeltildi:** `SD_Tools.c:38-42` static dummy
   tamponlar `s_spi_dummy_tx[514]`, `s_spi_dummy_rx[514]` eklendi (512 B sektör
   + 2 B CRC). `prv_SpiXferBlocking` içinde `tx=NULL` → 0xFF dummy TX,
   `rx=NULL` → dummy RX yönlendirilir; `len > 514` kontrolü. Okuma/yazma/CRC
   transferleri artık `SpiRaw_TransmitReceiveAsync` çağırır ve `false` dömez.
3. **Prescaler hızı:** Yorum `SD_Tools.c:379` "4 = 10.5 MHz @ 42 MHz APB1" olarak
   düzeltildi.
4. **`SD_IsPresent` sabit `true`:** CD yok; `USER_status` her zaman kart var
   varsayar. Kart yoksa okuma/yazma sessizce hata verir.
5. **`USER_initialize` dönüş tipi:** `DSTATUS` döndürürken başarıda `RES_OK`
   (0) dönüyor; `STA_NOINIT = 1` olduğundan 0 "hazır" anlamına gelir, tesadüfen
   doğrudur ancak okunabilirlik için `0`/`STA_NOINIT` sabitleri tercih edilmeli.
6. **`cd_port=NULL`:** `user_diskio.c:80` `SD_Init(..., NULL, 0, true)` çağırır;
   `SD_Init` `cd_port`'u saklar ama `SD_IsPresent` kullanmadığından davranış
   değişmez; ileride CD desteği eklenirse NULL kontrolü gerekir.
7. **Tek transfer boyu:** `SD_Tools` SPI transferleri 512+2 baytı aşmaz;
   `SpiRaw` `uint16_t len` sınırı içindedir.

## 6. Açık Sorular (Kullanıcı kararlarıyla çözüldü / tasarım kararları)

- **Hedef SD kart:** Klasik micro SD (SDHC); CSD `SD_Init` sırasında parse edilip
  `SD_GetInfo()` ile teyit edilecek.
- **J21 soket (Hirose DM3AT-SF-PEJM5):** Standart micro SD kart için uygun;
  takılabilirlik hedefte teyit edilecek.
- **SPI3 10.5 MHz:** SD kart ile çalışırken osiloskop ile sinyal bütünlüğü
  doğrulanacak (CRC hatası yoksa uygun).
