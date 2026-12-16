# Malzeme Listesi (BOM)

**Kaynak:** `hw/exports/bom.csv` — KiCad 10 `kicad-cli sch export bom` ile
`hw/BMT_Hidrocar_AKS.kicad_sch` (tek flat şema) üzerinden üretilmiştir
(`scripts/export-docs.ps1`). Varsayılan alanlar: `Reference,Value,Footprint,QUANTITY,DNP`.

| Özellik | Değer |
|---|---|
| Satır sayısı (başlık dahil) | 78 (`bom.csv:1-78`) |
| Malzeme satırı | 77 |
| Toplam adet (`Qty` toplamı) | 136 |
| DNP işaretli satır | 0 |
| Kolonlar | `Refs, Value, Footprint, Qty, DNP` (`bom.csv:1`) |

## 1. Öne çıkan bileşenler

| Ref (BOM satırı) | Değer | Footprint / paket | Qty | Not |
|---|---|---|---:|---|
| U1 (`bom.csv:73`) | STM32F407VGTx | `LQFP-100_14x14mm_P0.5mm` | 1 | Ana MCU |
| U2 (`bom.csv:74`) | AMS1117-3.3 | `SOT-223-3_TabPin2` | 1 | 3.3 V LDO |
| U3 (`bom.csv:75`) | AT24CS64-SSHM | `SOIC-8_3.9x4.9mm_P1.27mm` | 1 | 8 KB I2C EEPROM (I2C2) |
| U4 (`bom.csv:76`) | TJA1051T-3 | `SOIC-8_3.9x4.9mm_P1.27mm` | 1 | CAN transceiver |
| Y1 (`bom.csv:77`) | LSE Crystal | `Crystal_SMD_3215-2Pin_3.2x1.5mm` | 1 | 32.768 kHz LSE (PC14/PC15) |
| Y2 (`bom.csv:78`) | HSE Crystal | `Crystal_SMD_5032-2Pin_5.0x3.2mm` | 1 | 25 MHz HSE (PH0/PH1, `.ioc`/`main.c:273-280`) |
| Q1-Q3 (`bom.csv:59`) | NPN | `SOT-23-3` | 3 | Röle sürücü transistörleri (PE11-PE13) |
| L1 (`bom.csv:57`) | 100 ohm @ 100 MHz | `L_0805_2012Metric` | 1 | Ferrit boncuk |
| L2 (`bom.csv:58`) | 220 Ohm @ 100 MHz | `L_0805_2012Metric` | 1 | Ferrit boncuk |
| D3,D6,D8 (`bom.csv:17`) | D | `D_SMA` | 3 | Güç/şarj hattı diyotları |
| D1/D2 (`bom.csv` LED satırları) | PWR_Led / LORA_AUX_Led | LED 0805 | 1+1 | |
| D9-D12 | User_Led_1..4 | LED 1206 | 4 | PE1-PE4 |

> **Not:** Kristal değerleri BOM'da jenerik (`HSE Crystal` / `LSE Crystal`) geçiyor;
> frekanslar `.ioc` ve `main.c`'den doğrulanmalıdır (`[DOĞRULANMALI]`: Y1 için 32.768 kHz
> varsayımı `.ioc` LSE ayarına dayanır; Y2 25 MHz `main.c:277-280` PLLM=25 ile uyumludur).

## 2. Konnektörler

| Ref | Değer | Footprint | Qty |
|---|---|---|---:|
| J1 | STLink_Jumper | PinHeader 1x05 2.54 mm | 1 |
| J2 | USART2 | JST XH 1x04 2.50 mm | 1 |
| J3 | USART3 | JST XH 1x04 | 1 |
| J4 | UART4 | JST XH 1x04 | 1 |
| J5 | USART6 | JST XH 1x04 | 1 |
| J6 | SPI1 | JST XH 1x06 | 1 |
| J7 / J17 / J19 | RELAY1/2/3_IN | TerminalBlock 1x02 5.00 mm | 3 |
| J10 | I2C1 | JST XH 1x04 | 1 |
| J11 | I2C3 | JST XH 1x04 | 1 |
| J12, J20, J22-J27 | CAN1_1 … CAN1_8 | JST XH 1x02 | 8 |
| J13 | Lora_E32/22/220 | PinHeader 1x07 2.54 mm | 1 |
| J14 | ADC1_IN0 | JST XH 1x03 | 1 |
| J15 | UART5 | JST XH 1x04 | 1 |
| J16 | ADC2_IN0 | JST XH 1x03 | 1 |
| J18 | ADC3_IN0 | JST XH 1x03 | 1 |
| J21 | Micro_SD_Card | Hirose DM3AT-SF-PEJM5 | 1 |
| J30, J31, J34, J35 | BC_OUT_+, BC_IN_+, BC_IN_-, BC_OUT_- | PinSocket 1x01 2.54 mm | 4 |
| J33 | PWR_Socket | TerminalBlock 1x02 5.00 mm | 1 |
| SW1 | RST_Button | SW_PUSH 6 mm | 1 |
| SW2 | User_Button_1 | SW_PUSH 6 mm | 1 |
| SW3 | User_Button_2 | SW_PUSH 6 mm | 1 |

## 3. Pasif ağırlıklı satırlar (özet)

BOM'un kalanı kondansatör ve direnç gruplarıdır; en büyük gruplar:

- `C1,C4,C6-C13,C20,C25,C28,C34,C36,C37,C39,C40` — 100 nF, `C_0504_1310Metric`, 18 adet
  (`bom.csv:2`).
- `C30-C32,C35` — 47 µF, `C_0504_1310Metric`, 4 adet (`bom.csv:12`).
- `C2,C3,C5` — 1 µF tantal, `CP_EIA-3216-10`, 3 adet (`bom.csv:3`).
- Diğer kondansatörler: `C14,C15` 2.2 µF; `C16,C17` 6.8 pF; `C18,C19` 20 pF;
  `C21,C29` 47 µF; `C22` 22 µF; `C23` 470 µF; `C24,C27` 10 µF; `C26` 10 pF;
  `C33` 10 nF; `C38` 100 nF (`bom.csv:4-14`).

Tam liste için `hw/exports/bom.csv` kullanılmalıdır.

## 4. Açık Sorular

- BOM'da kristal frekansları yazılı değildir; Y1/Y2 için şema sembol değerleri
  net frekans içermiyor `[DOĞRULANMALI]`.
- `hw/exports/bom.csv` git'te takip edilmemiş (untracked) çıktıdır; commit edilip
  edilmeyeceği kullanıcı kararına bağlıdır.
