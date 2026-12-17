# Kart Notları — BMT Hidrocar AKS (rev v2.0)

**Kaynaklar:** `hw/BMT_Hidrocar_AKS.kicad_pcb`, `hw/BMT_Hidrocar_AKS.kicad_sch`,
`hw/BMT_Hidrocar_AKS.kicad_pro`, `fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc`,
`hw/exports/bom.csv`.

## 1. PCB / şema temel bilgileri

| Özellik | Değer | Kanıt |
|---|---|---|
| Şema sayfası | Tek flat şema, A2 | `hw/BMT_Hidrocar_AKS.kicad_sch` (`paper "A2"`) |
| Şema revizyonu | v2.0 — 2026-10-09 | `hw/BMT_Hidrocar_AKS.kicad_sch` title block |
| PCB sayfa boyutu | A4 | `hw/BMT_Hidrocar_AKS.kicad_pcb:9` (`paper "A4"`) |
| Katman sayısı | 2 bakır katman (F.Cu, B.Cu) | `kicad_pcb` layers bloğu (0/2 signal) |
| Kart kalınlığı | 1.6 mm | `kicad_pcb:6` (`(thickness 1.6)`) |
| Footprint sayısı | 146 | `kicad_pcb` footprint özeti |
| Via sayısı | 325 | `kicad_pcb` via özeti |
| Segment sayısı | 1723 | `kicad_pcb` segment özeti |
| Zone sayısı | 6 | `kicad_pcb` zone özeti |
| KiCad sürümü | 10.0 (generator_version "10.0") | `kicad_pcb:4` |

> Kart revizyonu/tarihi "v2.0 (2026-10-09)" bilgisi şema title block'tan alınmıştır;
> `kicad_pcb` dosyasında ayrı bir revizyon alanı yoktur.

## 2. Güç ve temel devreler

- **Besleme girişi:** J33 `PWR_Socket` (1x02 terminal) → VDD/GND. VDD hattı
  U1'in tüm VDD pinlerine, U2 (AMS1117-3.3) girişine ve çevre birim konnektörlerine
  dağıtılır (netlist).
- **3.3 V regülatör:** U2 AMS1117-3.3 (`bom.csv:74`), SOT-223.
- **Analog besleme:** L1 (100 Ω @ 100 MHz) ile VDD → VDDA ayrıştırma; C1-C4
  VDDA dekuplaj kondansatörleri (netlist).
- **HSE:** Y2 + C18/C19 → PH0/PH1; `.ioc` ve `main.c:273-280` 25 MHz HSE, PLLM=25,
  PLLN=336, PLLP=2 → 168 MHz SYSCLK.
- **LSE:** Y1 + C16/C17 → PC14/PC15; `.ioc` LSE etkin (RTC/clock kaynağı olarak
  ayrıntı `[DOĞRULANMALI]`).
- **Reset/Boot:** SW1 + R11 + C20 → NRST; BOOT0 (R3/R4) ve PB2/BOOT1 (R9/R10).
- **SWD:** J1 (5 pin: VDD, GND, SWCLK, SWDIO, NRST).
- **Batarya/şarj uçları:** J30/J31/J34/J35 (BC_OUT_+, BC_IN_+, BC_IN_-, BC_OUT_-)
  ve D3/D6/D8 diyotları; şarj topolojisi `[DOĞRULANMALI]`.

## 3. Arayüzler

| Arayüz | MCU pinleri | Harici bağlantı | Not |
|---|---|---|---|
| CAN1 | PA11 RX, PA12 TX | U4 TJA1051T-3 → J12, J20, J22-J27 paralel (8× 2-pin) | `.ioc` CAN1 875 kbps; `CAN_Driver` timing'i yeniden yazar (`CAN_Driver.c:147-183`) |
| USART1 | PA9 TX, PA10 RX | J13.4/5 | **LoRa E22** — `UartRaw` IT modu, 9600 8N1 (`main.c:222-240`) |
| USART2 | PA2 TX, PA3 RX | J2 | HMI_Display kullanır (`main.c:194`), DMA RX/TX |
| USART3 | PD8 TX, PD9 RX | J3 | firmware'de kullanıcı yok |
| UART4 | PA0 TX, PA1 RX | J4 | **Ayrı konnektör; LoRa'da kullanılmıyor** |
| UART5 | PC12 TX, PD2 RX | J15 | firmware init var (`main.c:186`), kullanıcı yok |
| USART6 | PC6 TX, PC7 RX | J5 | firmware init var (`main.c:190`), kullanıcı yok |
| SPI1 | PA4 NSS, PA5 SCK, PA6 MISO, PA7 MOSI | J6 (6 pin) | firmware init var (`main.c:183`), kullanıcı yok |
| SPI3 | PB3 SCK, PB4 MISO, PB5 MOSI, PA15 CS | J21 microSD | `SD_Tools` + `user_diskio` kullanır; prescaler /4 = 10.5 MHz |
| I2C1 | PB6 SCL, PB7 SDA | J10 | `I2C_Drv` handle (`main.c:204-217`) |
| I2C2 | PB10 SCL, PB11 SDA | U3 AT24CS64 (8 KB EEPROM) | `EEPROM_AT24` (`main.c:220,266`); tek handle `eeprom_at24_handle.i2c_drv` |
| I2C3 | PA8 SCL, PC9 SDA | J11 | `I2C_Drv` handle (`main.c:204-217`) |
| ADC | PC0/PC1/PC2 | J14/J16/J18 (R26-R28 seri) | ADC1/2/3 init var (`main.c:177-179`), okuma yok |
| LoRa kontrol | PD10 AUX, PD11 M0, PD12 M1 | J13.3, JP5→J13.7, JP6→J13.6 | `LORA_M0/M1` output; `LORA_AUX` **`GPIO_Input`** (busy okunacak) |
| Kullanıcı I/O | PE1-PE4 LED, PE5/PE6 buton, PE11-PE13 röle | D9-D12, SW2/SW3, J7/J17/J19 | `MX_GPIO_Init` (`main.c:900-954`) |
| Kamera/uyku | — | pin başlığı yok | — |

## 4. Donanım–yazılım uyumsuzlukları (statik — çözüldü / kararlaştırıldı)

1. **LoRa UART bağlantısı (çözüldü):** J13 (LoRa header) pin 4/5 → USART1 (PA10/PA9)
   ile **eşleşiyor**. Firmware E22'yi **USART1** (`huart1`, PA9/PA10 → J13.4/5)
   üzerinden başlatıyor (`main.c:222-240`). UART4 (PA0/PA1 → J4) ayrı konnektördür.
2. **USART1 DMA/IRQ (çözüldü):** `.ioc`'ta USART1 DMA yok → `UartRaw` **IT modunda**
   çalışır (`HAL_UART_Receive_IT`/`Transmit_IT`). `USART1_IRQHandler`
   `stm32f4xx_it.c:434-437`, NVIC `main.c:230` etkinleştirildi. Callback
   yönlendirmesi `main.c:1005-1020` hem `HMI_Display` hem `UartRaw`'a.
3. **PC13 INT_LED:** `.ioc:242-245` ve `main.h:84-85` PC13'ü çıkış tanımlar; KiCad
   netlist'te U1.7 unconnected. **İleride LED eklenecek; şu an boş bırakıldı.**
4. **ADC etiketleri:** BOM'da `ADC1_IN0/ADC2_IN0/ADC3_IN0`, `.ioc`'ta IN10/IN11/IN12.
   Fiziksel netler PC0/PC1/PC2'ye gider; pinmap `.ioc` ile uyuşuyor, BOM etiketi
   farkı cosmetic.
5. **PA15 paylaşımı:** `.ioc`'ta `SPI3_NSS`, `main.h`'de `SD_CS_Pin` (GPIOA PIN15).
   SPI3 yazılımsal NSS (`SPI_NSS_SOFT`) olduğu için çakışma beklenmez;
   CubeMX yeniden üretiminde pin yönü korunmalıdır.
6. **PD10 LORA_AUX yönü:** **`GPIO_Input` olarak değiştirildi** (E22 busy çıkışı
   okunacak). `.ioc` + `main.c` CubeMX regenerasyonunda güncellenecek.
7. **EEPROM WP pini:** U3 AT24CS64 WP pini **GND'ye çekili** — yazma koruması **pasif**.
   `EEPROM_AT24_InitWithWP` kullanılmayacak; `IsWriteProtected` her zaman `false`.
8. **E22 9600 config:** `E22_Configure` REG0 = 0x62 (9600 8N1) yazıyor; **donanımda onaylandı**.
6. **I2C2 EEPROM + genel I2C2 handle:** kartta yalnız EEPROM (U3) I2C2'de; J10/J11
   harici I2C1/I2C3 başlıklarıdır.
7. **Kullanılmayan çevre birimleri:** `.ioc`'ta açık olan ADC1/2/3, SPI1, USART1/3/6,
   UART5, I2C1/3 (J10/J11) init edilir fakat `main.c` akışında veri alışverişi yoktur;
   bunlar planlanan kullanım için hazır bırakılmıştır.
