# Donanım Pin Haritası

**Kaynaklar:**
- `fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc` (pin sinyalleri, GPIO etiketleri, NVIC/DMA)
- `fw/Core/Inc/main.h:74-104` (üretilmiş GPIO pin makroları + elle eklenen `SD_CS_*`)
- `hw/BMT_Hidrocar_AKS.kicad_sch` / `hw/BMT_Hidrocar_AKS.kicad_pcb`
- KiCad netlist çıktısı (`kicad-cli sch export netlist`) ve `hw/exports/bom.csv`

> **Not:** Pin işlevleri için birincil kaynak `.ioc`'tur; fiziksel bağlantı için KiCad
> netlist'i kullanılmıştır. Uyuşmayan noktalar ayrıca işaretlenmiştir.

## 1. MCU (U1 — STM32F407VGT6, LQFP100)

| Pin | Port | `.ioc` sinyali / işlev | Bağlı net / konnektör (KiCad) | Firmware kullanımı |
|---:|---|---|---|---|
| 1 | PE2 | `USER_LED_2` (GPIO_Output) | `/PE2_USER_LED_2` → R34.2 | — (main.h:74-75) |
| 2 | PE3 | `USER_LED_3` (GPIO_Output) | `/PE3_USER_LED_3` → R35.2 | — (main.h:76-77) |
| 3 | PE4 | `USER_LED_4` (GPIO_Output) | `/PE4_USER_LED_4` → R36.2 | — (main.h:78-79) |
| 4 | PE5 | `USER_BUTTON_1` (GPIO_Output) | `/PE5_USER_BUTTON_1` → SW2.1, R31.1, C36.2 | — (main.h:80-81) |
| 5 | PE6 | `USER_BUTTON_2` (GPIO_Output) | `/PE6_USER_BUTTON_2` → SW3.1, R32.1, C37.2 | — (main.h:82-83) |
| 6 | VBAT | VBAT | `/VBAT` → C5.1, R2.2 | — |
| 7 | PC13 | `INT_LED` (GPIO_Output) | **`unconnected-(U1-PC13-Pad7)`** | main.h:84-85 tanımlı; donanımda bağlı değil `[DOĞRULANMALI]` |
| 8-9 | PC14/PC15 | LSE (OSC32_IN/OUT) | Y1 + C16/C17 | — |
| 10,20,27,74,99 | VSS | GND | GND | — |
| 11,19,28,50,75,100 | VDD | VDD | VDD | — |
| 12-13 | PH0/PH1 | HSE | Y2 + C18/C19 | `SystemClock_Config()` HSE 25 MHz (`main.c:273-280`) |
| 14 | NRST | NRST | `/NRST` → J1.5, SW1.1, R11.1, C20.2 | — |
| 15-17 | PC0/PC1/PC2 | ADC1_IN10 / ADC2_IN11 / ADC3_IN12 | R26→J14.3, R27→J16.3, R28.2→J18.3 | `MX_ADC1/2/3_Init` (`main.c:177-179`) |
| 18 | PC3 | — | unconnected | — |
| 21 | PA0 | UART4_TX (Asynchronous) | `/PA0_UART4_TX` → J4.3 | LoRa `huart4` (`main.c:185,209-219`) |
| 22 | PA1 | UART4_RX (Asynchronous) | `/PA1_UART4_RX` → J4.4 | LoRa `huart4` |
| 23 | PA2 | USART2_TX | `/PA2_USART2_TX` → J2.3 | HMI TX (`main.c:194`) |
| 24 | PA3 | USART2_RX | `/PA3_USART2_RX` → J2.4 | HMI RX |
| 29 | PA4 | SPI1_NSS | `/PA4_SPI1_NSS` → J6.6 | `MX_SPI1_Init` (`main.c:183`) |
| 30 | PA5 | SPI1_SCK | `/PA5_SPI1_SCK` → J6.5 | SPI1 |
| 31 | PA6 | SPI1_MISO | `/PA6_SPI1_MISO` → J6.4 | SPI1 |
| 32 | PA7 | SPI1_MOSI | `/PA7_SPI1_MOSI` → J6.3 | SPI1 |
| 33-36 | PC4/PC5/PB0/PB1 | — | unconnected | — |
| 37 | PB2 | BOOT1 | `/PB2_BOOT1` → R9.1, R10.2 | — |
| 38-41 | PE7-PE10 | — | unconnected | — |
| 42-44 | PE11/PE12/PE13 | `RELAY_1/2/3` (GPIO_Output) | `/PE11_RELAY1_Trig`→R14.1, `/PE12_RELAY2_Trig`→R19.1, `/PE13_RELAY3_Trig`→R17.1 | main.h:86-91 |
| 45-46 | PE14/PE15 | — | unconnected | — |
| 47 | PB10 | I2C2_SCL | `/PB10_I2C2_SCL` → R38.1, U3.6 | EEPROM I2C2 (`hi2c2`) |
| 48 | PB11 | I2C2_SDA | `/PB11_I2C2_SDA` → R37.1, U3.5 | EEPROM I2C2 |
| 49 | VCAP_1 | VCAP | C15.1 | — |
| 51-54 | PB12-PB15 | — | unconnected | — |
| 55 | PD8 | USART3_TX | `/PD8_USART3_TX` → J3.3 | `MX_USART3_UART_Init` (`main.c:189`) |
| 56 | PD9 | USART3_RX | `/PD9_USART3_RX` → J3.4 | USART3 |
| 57 | PD10 | `LORA_AUX` (GPIO_Output) | `/PD10_LORA_AUX` → J13.3, R13.2 | main.h:92-93; **çıkış** yapılandırılmış (`main.c:945-949`) |
| 58 | PD11 | `LORA_M0` (GPIO_Output) | `/PD11_LORA_M0` → JP5.1 → J13.7 | `E22_Init`/`e22_set_mode` |
| 59 | PD12 | `LORA_M1` (GPIO_Output) | `/PD12_LORA_M1` → JP6.1 → J13.6 | `E22_Init`/`e22_set_mode` |
| 60-62 | PD13-PD15 | — | unconnected | — |
| 63 | PC6 | USART6_TX | `/PC6_USART6_TX` → J5.3 | `MX_USART6_UART_Init` (`main.c:190`) |
| 64 | PC7 | USART6_RX | `/PC7_USART6_RX` → J5.4 | USART6 |
| 65 | PC8 | — | unconnected | — |
| 66 | PC9 | I2C3_SDA | `/PC9_I2C3_SDA` → J11.4 | I2C3 (`hi2c3`) |
| 67 | PA8 | I2C3_SCL | `/PA8_I2C3_SCL` → J11.3 | I2C3 |
| 68 | PA9 | USART1_TX | `/PA9_USART1_TX` → J13.5 | `MX_USART1_UART_Init` (`main.c:187`) |
| 69 | PA10 | USART1_RX | `/PA10_USART1_RX` → J13.4 | USART1 |
| 70 | PA11 | CAN1_RX | `/PA11_CAN1_RX` → U4.4 (TJA1051T-3) | CAN1 `hcan1` (`main.c:180,197`) |
| 71 | PA12 | CAN1_TX | `/PA12_CAN1_TX` → U4.1 | CAN1 |
| 72 | PA13 | SWDIO | `/PA13_SWDIO` → J1.4 | SWD |
| 73 | VCAP_2 | VCAP | C14.1 | — |
| 76 | PA14 | SWCLK | `/PA14_SWDCLK` → J1.3 | SWD |
| 77 | PA15 | SPI3_NSS | `/PA15_SPI3_NSS` → J21.2, R25.2 | **SD kart CS** (`main.h:101-103`, `user_diskio.c:78`) |
| 78-79 | PC10/PC11 | — | unconnected | — |
| 80 | PC12 | UART5_TX | `/PC12_UART5_TX` → J15.3 | `MX_UART5_Init` (`main.c:186`) |
| 81-88 | PD0-PD7 | — | unconnected | — |
| 89 | PB3 | SPI3_SCK | `/PB3_SPI3_SCK` → R20.2 → J21.5 | SD kart SPI3 |
| 90 | PB4 | SPI3_MISO | `/PB4_SPI3_MISO` → R21.2, R24.2 → J21.7 | SD kart SPI3 (`.ioc`: pull-up) |
| 91 | PB5 | SPI3_MOSI | `/PB5_SPI3_MOSI` → R22.1, R23.2 → J21.3 | SD kart SPI3 |
| 92 | PB6 | I2C1_SCL | `/PB6_I2C1_SCL` → J10.3 | I2C1 (`hi2c1`) |
| 93 | PB7 | I2C1_SDA | `/PB7_I2C1_SDA` → J10.4 | I2C1 |
| 94 | BOOT0 | BOOT0 | `/BOOT0` → R3.2, R4.2 | — |
| 95-98 | PB8/PB9/PE0/PE1 | PE1 = `USER_LED_1` | `/PE1_USER_LED_1` → R33.2 | main.h:98-99 |

> **Not (ADC kanal etiketleri):** KiCad konnektör değerleri `ADC1_IN0`, `ADC2_IN0`,
> `ADC3_IN0` (`bom.csv:36,38,40`) iken `.ioc` kanalları `IN10`, `IN11`, `IN12`'dir
> (`fw/BMT_Hidrocar_AKS_STM32F407VGT6.ioc:2,9,15`). Fiziksel pin bağlantısı netlist'te
> PC0/PC1/PC2 üzerindedir; etiket adları uyuşmuyor `[DOĞRULANMALI]`.

## 2. Konnektörler ve Arayüzler

| Konnektör | BOM değeri | Pinler (KiCad netlist) |
|---|---|---|
| J1 | STLink_Jumper (1x05) | 1 VDD, 2 GND, 3 PA14/SWCLK, 4 PA13/SWDIO, 5 NRST |
| J2 | USART2 (JST XH 1x04) | 1 VDD, 2 GND, 3 PA2 TX, 4 PA3 RX |
| J3 | USART3 (JST XH 1x04) | 1 VDD, 2 GND, 3 PD8 TX, 4 PD9 RX |
| J4 | UART4 (JST XH 1x04) | 1 VDD, 2 GND, 3 PA0 TX, 4 PA1 RX |
| J5 | USART6 (JST XH 1x04) | 1 VDD, 2 GND, 3 PC6 TX, 4 PC7 RX |
| J6 | SPI1 (JST XH 1x06) | 1 VCC, 2 GND, 3 PA7 MOSI, 4 PA6 MISO, 5 PA5 SCK, 6 PA4 NSS |
| J10 | I2C1 (JST XH 1x04) | 1 VDD, 2 GND, 3 PB6 SCL, 4 PB7 SDA |
| J11 | I2C3 (JST XH 1x04) | 1 VDD, 2 GND, 3 PA8 SCL, 4 PC9 SDA |
| J13 | Lora_E32/22/220 (1x07 2.54) | 1 GND, 2 besleme (Net-(J13-Pin_2)), 3 PD10 LORA_AUX, 4 PA10 USART1_RX, 5 PA9 USART1_TX, 6 JP6 → PD12 M1, 7 JP5 → PD11 M0 |
| J14 | ADC1_IN0 (JST XH 1x03) | 1 VDD, 2 GND, 3 R26 → PC0 |
| J15 | UART5 (JST XH 1x04) | 1 VDD, 2 GND, 3 PC12 TX, 4 PD2 RX |
| J16 | ADC2_IN0 (JST XH 1x03) | 1 VDD, 2 GND, 3 R27 → PC1 |
| J18 | ADC3_IN0 (JST XH 1x03) | 1 VDD, 2 GND, 3 R28 → PC2 |
| J21 | Micro_SD_Card (Hirose DM3AT-SF-PEJM5) | 1 DAT2(R39), 2 PA15 CS, 3 CMD(R22), 4 VDD, 5 CLK(R20), 6/SH GND, 7 DAT0(R21), 8/9/10 DAT1(R40); DAT3/CD hat üzerinden PA15'e bağlı |
| J7/J17/J19 | RELAY1/2/3_IN (terminal 1x02) | Röle çıkış terminalleri; Q1-Q3 NPN sürücüler (`bom.csv:59`), R14/R19/R17 taban yolları |
| J12/J20/J22-J27 | CAN1_1 … CAN1_8 (JST XH 1x02) | Paralel CAN_H/CAN_L hatları (U4 pin7/6) |
| J30/J31/J34/J35 | BC_OUT_+/BC_IN_+/BC_IN_-/BC_OUT_- (1 pin socket) | Batarya/şarj bağlantı noktaları (netlere göre) |
| J33 | PWR_Socket (terminal 1x02) | 1 VDD, 2 GND |

> **J13 notu:** LoRa modül konnektörü 7 pinlidir; besleme pini (pin2) doğrudan VDD
> değil, `Net-(J13-Pin_2)` (C23-C26, L2 üzerinden) hattına bağlıdır. `J13.4/J13.5`
> USART1 pinlerine bağlıdır; firmware ise LoRa'yı UART4 (`huart4`, PA0/PA1, J4) ile
> sürer (`main.c:209-219`). Bu bağlantı farkı hedef donanımda doğrulanmalıdır
> `[DOĞRULANMALI]`.

## 3. Açık Sorular / Doğrulanacaklar

- `PC13 INT_LED` `.ioc`'ta çıkış olarak tanımlı, `main.h:84-85`'te makro var; ancak
  KiCad netlist'te U1 pin 7 `unconnected` görünüyor. Şema/PCB'de LED bağlantısı
  olup olmadığı `[DOĞRULANMALI]`.
- `PD10 LORA_AUX` `.ioc`/`main.h`'de **GPIO_Output** olarak yapılandırılmış
  (`main.c:945-949`); E22 AUX genellikle modül çıkışıdır (input). Yön uyumsuzluğu
  `[DOĞRULANMALI]`.
- LoRa modülünün hangi UART'a bağlanacağı: J13 → USART1 (PA9/PA10) mı, UART4
  (J4, PA0/PA1) mı? Firmware `huart4` kullanıyor; `LoRa_Com.h:14-16` yorumu ve
  `docs/firmware/lora-com-protocol.md:14` 9600 baud, DMA RX circular + IDLE IRQ
  bekliyor; `.ioc`'ta UART4 için DMA/NVIC yok, baud 115200 (`main.c:688`).
  `[DOĞRULANMALI]`.
- `PA15` aynı anda hem SPI3_NSS (`.ioc:202`) hem de SD kart CS (`main.h:101-103`)
  olarak kullanılıyor; `MX_SPI3_Init` `NSS=SOFT` seçmiş (`main.c:656`), bu nedenle
  yazılımsal CS olarak kullanımı tutarlıdır. Yine de `PA15`'in `.ioc`'ta
  `SPI3_NSS` sinyaliyle işaretli olması nedeniyle CubeMX yeniden üretiminde
  `GPIO_Output` davranışı kontrol edilmelidir `[DOĞRULANMALI]`.
- USART1 (J13.4/5) ve UART4 (J4) pinleri donanımda ayrı ayrı dışarı alınmış;
  hangisinin E22 modülüne fiziksel olarak lehimlendiği `[DOĞRULANMALI]`.
