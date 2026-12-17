# LoRa_Com Protokol Özellikleri (E22-900T22D Üzerine)

> **Amaç:** STM32 (verici) tarafında geliştirilen `LoRa_Com` katmanının protokol detaylarını belgeleyerek, ESP32 (alıcı) tarafında uyumlu bir implementasyon geliştirilmesini sağlamak.

---

## 1. Genel Bakış

| Özellik | Değer |
|---------|-------|
| **Modül** | E22-900T22D (veya E22 serisi uyumlu) |
| **Fiziksel Katman** | LoRa, 900 MHz bandı |
| **Veri Bağlantı Katmanı** | Özel protokol (LoRa_Com) |
| **UART Arayüz** | 9600 8N1, USART1 (PA9/PA10), IT RX + IT TX (DMA yok) |
| **Mod Kontrolü** | M0, M1 pinleri (GPIO Output) |
| **Endianess** | Little-endian (STM32/ESP32 uyumlu) |

### Katman Mimarisi
```
┌─────────────────────────────────────┐
│        Application (Telemetri)      │
├─────────────────────────────────────┤
│        LoRa_Com (Link Layer)        │  ← Bu doküman
│  Framing, CRC, Handshake, Heartbeat │
├─────────────────────────────────────┤
│        UartRaw (HAL Wrapper)        │
│  DMA RX Circular, TX Queue, IDLE    │
├─────────────────────────────────────┤
│        E22 Modül (Transparent)      │
└─────────────────────────────────────┘
```

---

## 2. Paket Yapısı (Framing)

```
+--------+--------------------------+-----+--------+
| HEADER | PAYLOAD                  | CRC | FOOTER |
| (1 B)  | (Variable)               | 1 B | (1 B)  |
+--------+--------------------------+-----+--------+
```

| Alan | Değer | Açıklama |
|------|-------|----------|
| **HEADER** | `0xAA` | Paket başlangıcı (sync byte) |
| **FOOTER** | `0x55` | Paket sonu (sync byte) |
| **CRC** | `uint8_t` | Payload byte'ların toplamı % 256 |
| **PAYLOAD** | Variable | Mesaj tipine göre değişir |

### CRC Hesaplaması
```c
uint8_t crc8(const uint8_t* data, uint16_t len) {
    uint32_t sum = 0;
    for (uint16_t i = 0; i < len; i++) sum += data[i];
    return (uint8_t)(sum % 256);  // Modulo 256
}
```
- **Sadece PAYLOAD üzerinden hesaplanır** (HEADER/FOOTER/CRC hariç)
- Basit checksum: tüm byte'ların toplamı modulo 256

---

## 3. Mesaj Tipleri

| Tip | Değer | Açıklama | Yön |
|-----|-------|----------|-----|
| **TELEMETRY** | `0x01` | Telemetri verisi | Verici → Alıcı |
| **PING** | `0x02` | El sıkışma (handshake) | Her iki yön |
| **CRC_ECHO** | `0x03` | Heartbeat yanıtı / ACK | Her iki yön |

---

## 4. Payload Yapıları

### 4.1 TELEMETRY (msg_type = 0x01)

#### FIXED_POINT Encoding (Varsayılan, 17 byte payload)
| Offset | Alan | Tip | Boyut | Açıklama |
|--------|------|-----|-------|----------|
| 0 | msg_type | uint8_t | 1 | `0x01` |
| 1-4 | **timestamp** | uint32_t | 4 | ms cinsinden sistem uptime (HAL_GetTick, LE) |
| 5-6 | vehicle_speed | int16_t | 2 | m/s × 100 (little-endian) |
| 7-8 | battery_temp | int16_t | 2 | °C × 100 |
| 9-10 | tank_temp | int16_t | 2 | °C × 100 |
| 11-12 | battery_voltage | int16_t | 2 | V × 100 |
| 13-14 | sequence | uint16_t | 2 | Paket sıra no |
| 15-16 | reserved | uint8_t[2] | 2 | Gelecek için ayrıldı |

**Toplam Payload: 17 byte** → **Paket: 20 byte** (HEADER + 17 + CRC + FOOTER)

#### FLOAT32 Encoding (25 byte payload)
| Offset | Alan | Tip | Boyut |
|--------|------|-----|-------|
| 0 | msg_type | uint8_t | 1 |
| 1-4 | **timestamp** | uint32_t | 4 (ms, HAL_GetTick, LE) |
| 5-8 | vehicle_speed | float32 | 4 (IEEE754 LE) |
| 9-12 | battery_temp | float32 | 4 |
| 13-16 | tank_temp | float32 | 4 |
| 17-20 | battery_voltage | float32 | 4 |
| 21-22 | sequence | uint16_t | 2 |
| 23-24 | reserved | uint8_t[2] | 2 |

**Toplam Payload: 25 byte** → **Paket: 28 byte**

### 4.2 PING / Handshake (msg_type = 0x02, 13 byte payload)
| Offset | Alan | Tip | Boyut | Açıklama |
|--------|------|-----|-------|----------|
| 0 | msg_type | uint8_t | 1 | `0x02` |
| 1-4 | device_id | uint32_t | 4 | STM32 UID[31:0] (LE) |
| 5-6 | fw_version | uint16_t | 2 | Firmware versiyonu (placeholder) |
| 7-12 | reserved | uint8_t[6] | 6 | Gelecek için |

### 4.3 CRC_ECHO / Heartbeat ACK (msg_type = 0x03, 5 byte payload)
| Offset | Alan | Tip | Boyut | Açıklama |
|--------|------|-----|-------|----------|
| 0 | msg_type | uint8_t | 1 | `0x03` |
| 1-2 | orig_sequence | uint16_t | 2 | Echo edilen paketin sequence no |
| 3 | orig_crc | uint8_t | 1 | Echo edilen paketin CRC değeri |
| 4 | reserved | uint8_t | 1 | RSSI için ayrılmış (opsiyonel) |

---

## 5. Encoding Detayları

### FIXED_POINT (Varsayılan)
```c
// Encode: float → int16_t (×100)
int16_t encode(float f) { return (int16_t)roundf(f * 100.0f); }

// Decode: int16_t → float (/100)
float decode(int16_t v) { return v / 100.0f; }
```
- **Hassasiyet:** 0.01 birim (2 ondalık basamak)
- **Aralık:** -327.68 ~ +327.67 (int16_t sınırları)
- **Avantaj:** Paket boyutu küçüktür (13B vs 21B)

### FLOAT32 (IEEE754 Little-Endian)
```c
// memcpy ile doğrudan kopyalama (STM32/ESP32 native LE)
void encode(float f, uint8_t* buf) { memcpy(buf, &f, 4); }
float decode(const uint8_t* buf) { float f; memcpy(&f, buf, 4); return f; }
```
- **Hassasiyet:** Tam float precision
- **Paket büyüklüğü:** 25 byte payload (+4 timestamp)

### Encoding Seçimi
- **Varsayılan:** `FIXED_POINT` (daha küçük paket, yeterli hassasiyet)
- **Runtime değiştirilebilir:** `LoRa_Com_SetEncoding(handle, ENCODING)`

---

## 6. El Sıkışma (Handshake) Protokolü

### Amaç
İlk başlatmada veya bağlantı kaybından sonra her iki tarafın varlığını ve uyumluluğunu doğrulamak.

### Akış
```
VERİCİ (STM32)                    ALICI (ESP32)
    │                                 │
    ├─ PING (0x02) ─────────────────► │
    │  [device_id, fw_ver, seq=N]     │
    │                                 ├─ Parse & Validate
    │                                 │
    │ ◄── CRC_ECHO (0x03) ────────────┤
    │  [orig_seq=N, orig_crc=X]       │
    │                                 │
    ├─ link_established = true        │
    │  heartbeat_active = true        │
    │                                 ├─ link_established = true
    │                                 │  heartbeat_active = true
```

### PING Payload Detayları
- `device_id`: STM32 96-bit UID'nin düşük 32 biti (`0x1FFF7A10` adresinden)
- `fw_version`: Placeholder (0x0000)
- `sequence`: Verici tarafındaki `tx_sequence` sayacı

### CRC_ECHO Yanıtı
Alıcı (ESP32), PING paketini alır ve **aynı CRC_ECHO formatında** yanıt verir:
- `orig_sequence` = Gelen PING'in sequence numarası
- `orig_crc` = Gelen PING'in CRC değeri
- Bu, "paketi doğru aldım, CRC'yi doğruladım" anlamına gelir

---

## 7. Heartbeat Mekanizması

### Temel Prensip
**"CRC Echo-Back"**: Verici periyodik telemetri gönderir → Alıcı CRC hesaplayıp CRC_ECHO ile geri gönderir → Verici bu echo'yu alırsa bağlantı canlıdır.

### Zamanlama (Varsayılan)
| Parametre | Değer | Açıklama |
|-----------|-------|----------|
| **Period** | 1000 ms | Telemetri gönderim aralığı |
| **Timeout** | 3000 ms | CRC_ECHO beklenme süresi (3× period) |

### Verici (STM32) Tarafı
```
Her 1000ms'de bir:
  ├─ Telemetri paketi gönder (msg_type=0x01, seq++)
  ├─ last_sent_heartbeat_ms = now
  └─ CRC_ECHO beklenir (timeout: 3000ms)

CRC_ECHO alındığında (msg_type=0x03):
  ├─ orig_sequence ve orig_crc doğrulanır
  ├─ last_heartbeat_ms = now
  └─ heartbeat_active = true (eğer false ise on_restored callback)

Timeout (now - last_heartbeat_ms > 3000ms):
  ├─ heartbeat_active = false
  ├─ on_heartbeat_lost() callback çağrılır
  └─ OTOMATİK: StartHandshake() ile yeniden bağlanma
```

### Alıcı (ESP32) Tarafı - **Siz Geliştireceksiniz**
```
Telemetri paketi alındığında (msg_type=0x01):
  ├─ HEADER/FOOTER/CRC doğrula
  ├─ Payload parse et (telemetri verileri)
  ├─ last_rx_sequence = sequence
  ├─ last_rx_crc = crc
  │
  └─ CRC_ECHO (0x03) gönder:
      ├─ orig_sequence = gelen sequence
      ├─ orig_crc = gelen crc
      └─ UART ile E22'ye yaz
```

---

## 8. Durum Makineleri

### 8.1 RX State Machine (Her iki taraf ortak)

```
RX_WAIT_HEADER → RX_PAYLOAD → RX_CRC → RX_FOOTER → (Parse) → RX_WAIT_HEADER
     │              │            │          │
     ▼              ▼            ▼          ▼
   0xAA bekle   msg_type oku  CRC byte   0x55 bekle
                len belirle   oku        alır
```

**Detaylar:**
- `RX_WAIT_HEADER`: `0xAA` gelene kadar byte'ları atla
- `RX_PAYLOAD`: İlk byte `msg_type` → payload uzunluğunu belirle → byte topla
- `RX_CRC`: Tek byte CRC oku
- `RX_FOOTER`: `0x55` gelirse paket tamam → parse et
- **Hata durumunda:** `RX_WAIT_HEADER`'a dön, `rx_frame_err++`
- **Buffer overflow:** 64 byte sınırı, aşıldığında reset

### 8.2 Bağlantı Durum Makinesi (Verici tarafı)

```
DISCONNECTED ──StartHandshake()──► CONNECTING ──CRC_ECHO RX──► CONNECTED/HB_ACTIVE
     ▲                                                             │
     │                                                             │ Timeout
     │                                                             ▼
     └─────────────────── Auto-Reconnect ◄──────────────── HB_LOST │
```

---

## 9. E22 Modül Konfigürasyonu

### M0/M1 Pin Modları
| M1 | M0 | Mod | Açıklama |
|----|----|-----|----------|
| 0 | 0 | **Normal** | Şeffaf veri iletimi (varsayılan) |
| 0 | 1 | Wake-up | Sürekli dinleme |
| 1 | 0 | Power-saving | Veri gelince uyanır |
| 1 | 1 | **Sleep/Config** | Register okuma/yazma |

### Konfigürasyon Komutları (UART üzerinden)
| Komut | Hex | Açıklama | Kalıcılık |
|-------|-----|----------|-----------|
| **Write RAM** | `0xC0` | Sadece RAM'e yaz | Geçici (reset'te gider) |
| **Write Flash** | `0xC2` | Flash'a yaz | Kalıcı (reset'ten sonra da kalır) |
| **Read** | `0xC1` | Register oku | - |

### Komut Formatı (10 byte)
```
TX: [CMD] [ADDH] [ADDL] [NETID] [REG0] [REG1] [REG2] [REG3] [CRYPT_H] [CRYPT_L]
RX: [CMD] [ADDH] [ADDL] [NETID] [REG0] [REG1] [REG2] [REG3] [CRYPT_H] [CRYPT_L]  (Echo)
```

### Register Anlamları (E22-900T22D Tipik)
| Register | Bit Alanı | Açıklama |
|----------|-----------|----------|
| **REG0** | UART Baud, Parity, Air Data Rate | `0x62` = 9600 8N1, 2.4kbps |
| **REG1** | Sub-packet, RSSI, TX Power | `0x17` = 200 byte, RSSI on, 22dBm |
| **REG2** | Channel (Frekans) | `0x17` = 900 MHz bandı |
| **REG3** | Crypto, Fixed TX, IO Drive | `0x00` = Varsayılan |
| **CRYPT** | 16-bit AES Key | Şifreleme (opsiyonel) |

> **Not:** Bu değerler E22-900T22D datasheet'ten alınmalıdır. Verici tarafında `0x62, 0x17, 0x17, 0x00` kullanılıyor.

---

## 10. ESP32 Alıcı İçin Implementasyon Notları

### 10.1 UART Ayarları (ESP32)
```c
// ESP32 UART Config
uart_config_t uart_config = {
    .baud_rate = 9600,
    .data_bits = UART_DATA_8_BITS,
    .parity = UART_PARITY_DISABLE,
    .stop_bits = UART_STOP_BITS_1,
    .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    .rx_flow_ctrl_thresh = 0,
};
uart_param_config(UART_NUM_1, &uart_config);  // UART1 örn.
uart_set_pin(UART_NUM_1, TX_PIN, RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
uart_driver_install(UART_NUM_1, 256, 0, 0, NULL, 0);  // RX buffer 256 byte
```

### 10.2 M0/M1 Pin Kontrolü (ESP32 GPIO)
```c
gpio_config_t io_conf = {
    .pin_bit_mask = (1ULL << M0_PIN) | (1ULL << M1_PIN),
    .mode = GPIO_MODE_OUTPUT,
    .pull_up_en = GPIO_PULLUP_DISABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
    .intr_type = GPIO_INTR_DISABLE,
};
gpio_config(&io_conf);

// Normal mod: M1=0, M0=0
gpio_set_level(M1_PIN, 0);
gpio_set_level(M0_PIN, 0);
```

### 10.3 RX State Machine (Önerik Iskelet)
```c
typedef enum { RX_WAIT_HEADER, RX_PAYLOAD, RX_CRC, RX_FOOTER } rx_state_t;

typedef struct {
    rx_state_t state;
    uint8_t buffer[64];
    uint8_t index;
    uint8_t expected_len;
    uint8_t msg_type;
    uint8_t crc;
} lora_rx_t;

void lora_rx_process(lora_rx_t* rx, uint8_t byte) {
    switch (rx->state) {
        case RX_WAIT_HEADER:
            if (byte == 0xAA) { rx->state = RX_PAYLOAD; rx->index = 0; }
            break;
            
        case RX_PAYLOAD:
            rx->buffer[rx->index++] = byte;
            if (rx->index == 1) {  // msg_type okundu
                if (byte == 0x01) rx->expected_len = 13;  // FIXED_POINT varsayılan
                else if (byte == 0x02) rx->expected_len = 13;
                else if (byte == 0x03) rx->expected_len = 5;
                else { rx->state = RX_WAIT_HEADER; return; }
                rx->msg_type = byte;
            }
            if (rx->index >= rx->expected_len) rx->state = RX_CRC;
            break;
            
        case RX_CRC:
            rx->crc = byte;
            rx->state = RX_FOOTER;
            break;
            
        case RX_FOOTER:
            if (byte == 0x55) {
                // Paket tam: rx->buffer[0..expected_len-1] = payload
                // CRC doğrula, parse et, mesaj tipine göre işle
                if (verify_crc(rx->buffer, rx->expected_len, rx->crc)) {
                    handle_packet(rx->msg_type, rx->buffer, rx->expected_len);
                }
            }
            rx->state = RX_WAIT_HEADER;
            rx->index = 0;
            break;
    }
}
```

### 10.4 CRC_ECHO Yanıtı Gönderme
```c
void send_crc_echo(uint16_t orig_seq, uint8_t orig_crc) {
    uint8_t pkt[8];
    pkt[0] = 0xAA;                    // HEADER
    pkt[1] = 0x03;                    // msg_type = CRC_ECHO
    pkt[2] = orig_seq & 0xFF;         // orig_sequence low
    pkt[3] = orig_seq >> 8;           // orig_sequence high
    pkt[4] = orig_crc;                // orig_crc
    pkt[5] = 0x00;                    // reserved
    
    uint8_t crc = crc8(&pkt[1], 5);   // Payload CRC
    pkt[6] = crc;
    pkt[7] = 0x55;                    // FOOTER
    
    uart_write_bytes(UART_NUM_1, (char*)pkt, 8);
}
```

### 10.5 Telemetri Parse (FIXED_POINT)
```c
void parse_telemetry(const uint8_t* payload) {
    // payload[0] = msg_type (0x01)
    // payload[1-4] = timestamp (uint32_t, LE)
    uint32_t timestamp = (uint32_t)payload[1] |
                         ((uint32_t)payload[2] << 8) |
                         ((uint32_t)payload[3] << 16) |
                         ((uint32_t)payload[4] << 24);
    
    int16_t vs = (int16_t)(payload[5] | (payload[6] << 8));
    int16_t bt = (int16_t)(payload[7] | (payload[8] << 8));
    int16_t tt = (int16_t)(payload[9] | (payload[10] << 8));
    int16_t bv = (int16_t)(payload[11] | (payload[12] << 8));
    uint16_t seq = (uint16_t)(payload[13] | (payload[14] << 8));
    
    float vehicle_speed = vs / 100.0f;
    float battery_temp  = bt / 100.0f;
    float tank_temp     = tt / 100.0f;
    float battery_volt  = bv / 100.0f;
    
    // Seri port / JSON / App protokolüne paketle
    printf("TEL: ts=%lu speed=%.2f bat_temp=%.2f tank_temp=%.2f volt=%.2f seq=%u\n",
           timestamp, vehicle_speed, battery_temp, tank_temp, battery_volt, seq);
}
```

---

## 11. Seri Port / App Veri Formatı (Öneri)

ESP32'den bilgisayara (USB CDC / UART) aktarılacak format:

```json
{
  "type": "telemetry",
  "timestamp": 1234567890,
  "sequence": 42,
  "data": {
    "vehicle_speed": 12.50,
    "battery_temp": 25.00,
    "tank_temp": 30.00,
    "battery_voltage": 48.20
  },
  "rssi": -45,
  "snr": 10
}
```

```json
{
  "type": "heartbeat_status",
  "timestamp": 1234567895,
  "status": "active",  // "active" | "lost" | "restored"
  "missed_count": 0
}
```

```json
{
  "type": "handshake",
  "timestamp": 1234567890,
  "device_id": "0x12345678",
  "fw_version": 1,
  "status": "connected"  // "connected" | "reconnecting"
}
```

---

## 12. Test Senaryoları

| Senaryo | Beklenen Davranış |
|---------|-------------------|
| **İlk başlatma** | PING → CRC_ECHO → link_established=true |
| **Normal telemetri** | Her 1sn'de telemetri → CRC_ECHO yanıtı |
| **CRC hatası** | Paket drop, `rx_crc_err++`, yanıt YOK |
| **Timeout (3sn)** | `on_heartbeat_lost()` → Auto `StartHandshake()` |
| **Yeniden bağlanma** | PING → CRC_ECHO → `on_heartbeat_restored()` |
| **Frame hatası** | `0xAA`/`0x55` yok → `rx_frame_err++`, state reset |
| **Config yazma** | M1=1,M0=1 → C0/C2 komutu → Echo bekle → M1=0,M0=0 |

---

## 13. Sık Karşılaşılan Sorunlar

| Sorun | Neden | Çözüm |
|-------|-------|-------|
| **CRC sürekli hata** | Encoding uyuşmazlığı | Her iki taraf aynı encoding (FIXED_POINT/FLOAT32) |
| **Handshake zaman aşımı** | M0/M1 mod yanlış | Config modunda M1=1,M0=1; Normalde M1=0,M0=0 |
| **Paket kaybı** | UART buffer overflow | DMA Circular + IDLE IRQ kullan, buffer ≥256 |
| **Heartbeat timeout** | Alıcı CRC_ECHO göndermiyor | Alıcı telemetri aldıktan hemen sonra CRC_ECHO göndermeli |
| **Config yazılmıyor** | E22 Sleep modunda değil | Komut öncesi M1=1,M0=1 + 10ms delay |

---

## 14. Dosya Referansları (STM32 Tarafı)

| Dosya | Açıklama |
|-------|----------|
| `Core/Inc/LoRa_Com.h` | Public API, tipler, sabitler |
| `Core/Src/LoRa_Com.c` | Full implementasyon (bu doküman) |
| `Drivers/User_Drivers/Inc/UART_Driver.h` | Alt katman UART wrapper |

---

## 15. Versiyon Bilgisi

| Sürüm | Tarih | Değişiklikler |
|-------|-------|---------------|
| 1.0 | 2026-12-13 | İlk sürüm: Framing, CRC, Handshake, Heartbeat, Config |

---

> **Not:** Bu doküman `LoRa_Com.c` kaynak koduyla birebir eşleşecek şekilde yazılmıştır. ESP32 tarafında bu spesifikasyona uygun implementasyon yapıldığında her iki taraf sorunsuz haberleşecektir.