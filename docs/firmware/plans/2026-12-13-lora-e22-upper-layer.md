# LoRa E22 Üst Katman Sürücüsü Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Mevcut `UART_Driver` (UartRaw) üzerine inşa edilen, LoRa E22 modülü için paket seviyesinde üst katman sürücüsü oluşturmak. Paketleme (HEADER-PAYLOAD-CRC-FOOTER), E22 konfigürasyonu (M0/M1 + register yazma), handshake, heartbeat (CRC echo-back), otomatik yeniden bağlanma ve kullanıcı callback'lerini sağlar.

**Architecture:** Katmanlı mimari: `UartRaw` (DMA RX circular + TX queue + IDLE IRQ) → `LoRa_E22` (state machine RX parse, TX queue yönetimi, heartbeat timer, config protokolü). `Core/` altında yer alır, `Drivers/User_Drivers/` alt katmanını kullanır. CubeMX USER CODE blokları korunur.

**Tech Stack:** STM32F407VGT6, STM32CubeIDE, HAL FW_F4 V1.28.3, GNU Tools 14.3.rel1, bare-metal C99

**Spec:** `docs/superpowers/specs/2026-12-13-lora-e22-upper-layer-design.md`

## Global Constraints

- CubeMX generation sonrası kaybolmaması için kod `Core/` altında, USER CODE blokları dışında yazılmaz (yeni dosyalar tamamen manuel)
- `UartRaw_Handle_t` parametre olarak alınır (hangi UART olursa olsun)
- M0/M1 pinleri `GPIO_TypeDef* + uint16_t pin` olarak alınır, `HAL_GPIO_WritePin` ile kontrol
- Dynamic allocation yok, static buffer'lar, `bool`/`uint8_t`/`uint16_t`/`uint32_t`/`float` kullan
- Build: STM32CubeIDE Debug config, clean build tek doğrulama
- `.gitignore` sadece `/.settings/` ignore eder, build artifact'ler commitlenir (dikkatli commit)

## Review Focus

1. **UART DMA/IDLE konfigürasyonu eksikse:** `UartRaw_Init` false döner, `E22_Init` bunu kontrol etmezse sessizce başarısız olur → Task 1 testinde `UartRaw_Init` false simüle edilip `E22_Init` false dönmeli
2. **RX state machine frame hatasında:** Garbage byte gelirse `RX_WAIT_HEADER`'a dönmeli, buffer overflow koruması olmalı → Task 3 testinde 0xAA olmayan byte akışıyla frame error sayacı artmalı
3. **CRC hesaplama yanlışsa:** Payload toplam %256 yanlış olursa geçerli paket drop olur → Task 2 testinde bilinen payload için CRC doğrulanmalı
4. **Heartbeat timeout race condition:** `last_heartbeat_ms` güncellenirken `E22_Process` timeout kontrol ederse kesme güvenliği → Task 5 testinde `HAL_GetTick` mock ile timeout tetiklenmeli
5. **TX queue doluysa telemetri drop:** `UartRaw_Send` false döner, `E22_SendTelemetry` false dönmeli, istatistik artmalı → Task 4 testinde queue dolu simülasyonu

---

### Task 1: LoRa_E22_Driver.h - Header ve Veri Tipleri

**Files:**
- Create: `Core/Inc/LoRa_E22_Driver.h`

**Interfaces:**
- Consumes: `UartRaw_Handle_t` (from `Drivers/User_Drivers/Inc/UART_Driver.h`)
- Produces: `E22_Handle_t`, `E22_Config_t`, `E22_Telemetry_t`, `E22_Callbacks_t`, `E22_Encoding_t`, `E22_ConfigMode_t`, tüm API fonksiyon prototipleri

- [ ] **Step 1: Write the failing test**

```c
// test_LoRa_E22_Driver.h compilation test
#include "LoRa_E22_Driver.h"
#include "UART_Driver.h"

void test_header_compiles(void) {
    E22_Handle_t h = {0};
    UartRaw_Handle_t uart = {0};
    GPIO_TypeDef* port = GPIOA;
    uint16_t pin = GPIO_PIN_0;
    E22_Callbacks_t cb = {0};
    E22_Config_t cfg = {0};
    E22_Telemetry_t tel = {0};
    
    // Enum değerleri
    E22_Encoding_t enc = E22_ENCODING_FIXED_POINT;
    E22_ConfigMode_t mode = E22_CONFIG_PERSISTENT;
    
    // Fonksiyon imzaları (link aşamasında çözülür, compile için yeterli)
    (void)E22_Init(&h, &uart, port, pin, port, pin, &cb);
    (void)E22_Process(&h);
    (void)E22_Configure(&h, &cfg, mode);
    (void)E22_SendTelemetry(&h, &tel);
    (void)E22_StartHandshake(&h);
    (void)E22_SendHeartbeat(&h);
    (void)E22_IsLinked(&h);
    (void)E22_IsHeartbeatActive(&h);
    E22_SetEncoding(&h, enc);
    E22_SetHeartbeatTiming(&h, 1000, 3000);
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: Build STM32CubeIDE Debug config  
Expected: FAIL - `LoRa_E22_Driver.h` not found

- [ ] **Step 3: Implement header in `Core/Inc/LoRa_E22_Driver.h`**

Tasarım belgesindeki "7. API Tasarımı → Veri Tipleri" ve "Fonksiyonlar" bölümlerinin birebir kodu. Include guard: `LORA_E22_DRV_H`. `#include "UART_Driver.h"` ve `stdint.h`, `stdbool.h`.

- [ ] **Step 4: Run test to verify it passes**

Run: Build STM32CubeIDE Debug config  
Expected: PASS (compile only, link hatası bekleyen fonksiyon gövdeleri için normal)

- [ ] **Step 5: Commit**

```bash
git add Core/Inc/LoRa_E22_Driver.h
git commit -m "feat(lora): add LoRa_E22_Driver.h with types and API prototypes"
```

---

### Task 2: LoRa_E22_Driver.c - CRC, Encoding, Paket Oluşturma/Parse Yardımcıları

**Files:**
- Create: `Core/Src/LoRa_E22_Driver.c`

**Interfaces:**
- Consumes: `LoRa_E22_Driver.h`, `UART_Driver.h`, `string.h`, `stdlib.h`
- Produces: `e22_crc8()`, `e22_encode_fixed_point()`, `e22_decode_fixed_point()`, `e22_encode_float32()`, `e22_decode_float32()`, `e22_build_packet()`, `e22_parse_packet()`

- [ ] **Step 1: Write the failing test**

```c
// test_crc_encoding.c (main.c'ye geçici eklenip silinecek)
#include "LoRa_E22_Driver.h"

void test_crc_encoding(void) {
    // CRC test: payload = {0x01, 0x02, 0x03, 0x04} -> sum=10 -> 10%256=10
    uint8_t payload[] = {0x01, 0x02, 0x03, 0x04};
    uint8_t crc = e22_crc8(payload, 4);
    assert(crc == 10);
    
    // Fixed-point encode: 12.34 -> 1234 -> 0x04D2 (little-endian: D2 04)
    int16_t fp = e22_encode_fixed_point(12.34f);
    assert(fp == 1234);
    
    float dec = e22_decode_fixed_point(1234);
    assert(fabsf(dec - 12.34f) < 0.01f);
    
    // Float32 encode/decode (IEEE754 little-endian)
    uint8_t buf[4];
    e22_encode_float32(12.34f, buf);
    float dec2 = e22_decode_float32(buf);
    assert(fabsf(dec2 - 12.34f) < 0.0001f);
    
    // Packet build: telemetry fixed-point
    E22_Telemetry_t tel = {12.5f, 25.0f, 30.0f, 48.2f};
    uint8_t pkt[64];
    uint16_t len = e22_build_packet(pkt, sizeof(pkt), 0x01, 1, &tel, E22_ENCODING_FIXED_POINT);
    assert(len > 0);
    assert(pkt[0] == 0xAA);  // HEADER
    assert(pkt[len-1] == 0x55);  // FOOTER
    
    // Packet parse
    E22_Telemetry_t rx_tel;
    uint16_t seq;
    uint8_t msg_type;
    bool ok = e22_parse_packet(pkt, len, &msg_type, &seq, &rx_tel, E22_ENCODING_FIXED_POINT);
    assert(ok);
    assert(msg_type == 0x01);
    assert(seq == 1);
    assert(fabsf(rx_tel.vehicle_speed - 12.5f) < 0.01f);
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: Build (fonksiyonlar henüz yok)  
Expected: FAIL - undefined reference

- [ ] **Step 3: Implement helpers in `Core/Src/LoRa_E22_Driver.c`**

Static inline fonksiyonlar:
- `e22_crc8(const uint8_t* data, uint16_t len)` → uint8_t (toplam % 256)
- `e22_encode_fixed_point(float f)` → int16_t (roundf(f * 100.0f))
- `e22_decode_fixed_point(int16_t v)` → float (v / 100.0f)
- `e22_encode_float32(float f, uint8_t* buf)` → void (memcpy &float, little-endian)
- `e22_decode_float32(const uint8_t* buf)` → float
- `e22_build_packet(uint8_t* buf, uint16_t max, uint8_t msg_type, uint16_t seq, const E22_Telemetry_t* tel, E22_Encoding_t enc)` → uint16_t (packet len, 0=error)
- `e22_parse_packet(const uint8_t* buf, uint16_t len, uint8_t* msg_type, uint16_t* seq, E22_Telemetry_t* tel, E22_Encoding_t enc)` → bool

Header/Footer sabitleri: `#define E22_HEADER 0xAA`, `#define E22_FOOTER 0x55`
Msg type sabitleri: `E22_MSG_TELEMETRY=0x01`, `E22_MSG_PING=0x02`, `E22_MSG_CRC_ECHO=0x03`

- [ ] **Step 4: Run test to verify it passes**

Run: Build + test fonksiyonu main'de çağrılıp assert'ler geçmeli  
Expected: PASS

- [ ] **Step 5: Commit**

```bash
git add Core/Src/LoRa_E22_Driver.c
git commit -m "feat(lora): add CRC, encoding, packet build/parse helpers"
```

---

### Task 3: E22_Init, E22_Process, RX State Machine

**Files:**
- Modify: `Core/Src/LoRa_E22_Driver.c` (append)

**Interfaces:**
- Consumes: Task 1 types, Task 2 helpers, `UartRaw_Available/Read/Process`
- Produces: `E22_Init()`, `E22_Process()`, `e22_rx_process()` (static), RX state machine

- [ ] **Step 1: Write the failing test**

```c
// test_init_process.c (main.c'ye geçici)
#include "LoRa_E22_Driver.h"
#include "UART_Driver.h"

void test_init_process(void) {
    UartRaw_Handle_t uart = {0};
    E22_Handle_t h = {0};
    E22_Callbacks_t cb = {0};
    
    // UART init başarısız simülasyonu (huart=NULL)
    bool ok = E22_Init(&h, NULL, GPIOA, GPIO_PIN_0, GPIOA, GPIO_PIN_1, &cb);
    assert(!ok);
    
    // UART init OK ama UartRaw_Init false döner (DMA yok)
    uart.huart = (UART_HandleTypeDef*)0x1;  // dummy non-null
    ok = E22_Init(&h, &uart, GPIOA, GPIO_PIN_0, GPIOA, GPIO_PIN_1, &cb);
    // UartRaw_Init false dönecek çünkü hdmarx=NULL
    assert(!ok);
    
    // Başarılı init için UartRaw mock'lanmalı (integration testte)
    // Burada sadece handle alanları dolu mu diye bakalım
    assert(h.uart == &uart);
    assert(h.m0_port == GPIOA && h.m0_pin == GPIO_PIN_0);
    assert(h.m1_port == GPIOA && h.m1_pin == GPIO_PIN_1);
    assert(h.encoding == E22_ENCODING_FIXED_POINT);
    assert(h.heartbeat_period_ms == 1000);  // default
    assert(h.heartbeat_timeout_ms == 3000); // default
    assert(h.link_established == false);
    assert(h.heartbeat_active == false);
    assert(h.rx_state == RX_WAIT_HEADER);
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: Build  
Expected: FAIL - `E22_Init`/`E22_Process` not defined

- [ ] **Step 3: Implement in `Core/Src/LoRa_E22_Driver.c`**

```c
// E22_Init: handle'ı sıfırla, UART/M0/M1/callback kopyala, default timing/encoding ata
// M0=0, M1=0 (Normal mod) başlat
// UartRaw_Init çağır, false dönerse false döndür

// E22_Process:
// 1. UartRaw_Process(h->uart) çağır
// 2. e22_rx_process(h) - RX state machine:
//    - UartRaw_Available/Read ile byte'ları al
//    - RX_WAIT_HEADER: 0xAA bekle
//    - RX_PAYLOAD: msg_type oku, payload len belirle (msg_type'e göre), byte topla
//    - RX_CRC: CRC byte al, hesapla, karşılaştır
//    - RX_FOOTER: 0x55 bekle, OK ise paket işle (telemetry/handshake/heartbeat)
//    - Hata durumunda: rx_state = RX_WAIT_HEADER, hata sayacı++
// 3. Heartbeat timer kontrolü: now - last_heartbeat > timeout -> heartbeat_lost
// 4. Periyodik heartbeat gönderim: link_established && heartbeat_active && period doldu -> E22_SendHeartbeat
```

- [ ] **Step 4: Run test to verify it passes**

Run: Build + test fonksiyonu  
Expected: PASS (init false case'leri, handle alanları doğru)

- [ ] **Step 5: Commit**

```bash
git add Core/Src/LoRa_E22_Driver.c
git commit -m "feat(lora): add E22_Init, E22_Process, RX state machine"
```

---

### Task 4: TX Fonksiyonları - E22_SendTelemetry, E22_SendHeartbeat, E22_StartHandshake

**Files:**
- Modify: `Core/Src/LoRa_E22_Driver.c` (append)

**Interfaces:**
- Consumes: Task 1-3, `UartRaw_Send`, `e22_build_packet`
- Produces: `E22_SendTelemetry()`, `E22_SendHeartbeat()`, `E22_StartHandshake()`

- [ ] **Step 1: Write the failing test**

```c
// test_tx.c (main.c'ye geçici)
#include "LoRa_E22_Driver.h"
#include "UART_Driver.h"

void test_tx_functions(void) {
    // Mock UartRaw_Send için basit bir wrapper
    // Gerçek testte UartRaw_Handle tx_queue dolu simüle edilecek
    
    E22_Handle_t h = {0};
    h.uart = (UartRaw_Handle_t*)0x1;  // dummy
    h.tx_sequence = 0;
    h.encoding = E22_ENCODING_FIXED_POINT;
    
    // E22_SendTelemetry - NULL check
    assert(!E22_SendTelemetry(NULL, NULL));
    assert(!E22_SendTelemetry(&h, NULL));
    
    E22_Telemetry_t tel = {10.0f, 20.0f, 25.0f, 12.0f};
    // UartRaw_Send mock'sız çağrı -> link error, ama compile OK
    
    // E22_StartHandshake - sequence artırır, PING paketi build eder
    h.tx_sequence = 5;
    // E22_StartHandshake(&h); -> tx_sequence=6 olur
    
    // E22_SendHeartbeat - CRC_ECHO paketi (msg_type=0x03)
    // E22_SendHeartbeat(&h);
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: Build  
Expected: FAIL - fonksiyonlar tanımsız

- [ ] **Step 3: Implement in `Core/Src/LoRa_E22_Driver.c`**

```c
// E22_SendTelemetry:
// - NULL check
// - e22_build_packet ile telemetry paketi oluştur (msg_type=0x01, seq=tx_sequence++)
// - UartRaw_Send(h->uart, packet, len) -> bool döndür
// - Başarısızsa istatistik tx_fail++

// E22_SendHeartbeat:
// - CRC_ECHO paketi (msg_type=0x03, orig_sequence=last_rx_sequence, orig_crc=last_rx_crc)
// - UartRaw_Send

// E22_StartHandshake:
// - PING paketi (msg_type=0x02, device_id=STM32 UID low 32-bit, fw_version=1)
// - UartRaw_Send
// - link_established=false, heartbeat_active=false
```

STM32 UID okuma: `uint32_t uid = *(uint32_t*)UID_BASE;` (UID_BASE = 0x1FFF7A10)

- [ ] **Step 4: Run test to verify it passes**

Run: Build  
Expected: PASS (compile, link için UartRaw_Send mock gerekebilir)

- [ ] **Step 5: Commit**

```bash
git add Core/Src/LoRa_E22_Driver.c
git commit -m "feat(lora): add TX functions - telemetry, heartbeat, handshake"
```

---

### Task 5: Heartbeat Mantığı, Timeout, Callback'ler, Yeniden Bağlanma

**Files:**
- Modify: `Core/Src/LoRa_E22_Driver.c` (append)

**Interfaces:**
- Consumes: Task 1-4, `HAL_GetTick`, callback fonksiyon pointer'ları
- Produces: Heartbeat timeout detection, `on_heartbeat_lost`, `on_heartbeat_restored`, auto-reconnect

- [ ] **Step 1: Write the failing test**

```c
// test_heartbeat.c (main.c'ye geçici)
#include "LoRa_E22_Driver.h"

static bool lost_called = false;
static bool restored_called = false;
static void* lost_ctx = NULL;
static void* restored_ctx = NULL;

void on_lost(void* ctx) { lost_called = true; lost_ctx = ctx; }
void on_restored(void* ctx) { restored_called = true; restored_ctx = ctx; }

void test_heartbeat_logic(void) {
    E22_Handle_t h = {0};
    E22_Callbacks_t cb = {.on_heartbeat_lost = on_lost, .on_heartbeat_restored = on_restored, .user_ctx = &h};
    h.callbacks = cb;
    h.link_established = true;
    h.heartbeat_active = true;
    h.heartbeat_timeout_ms = 3000;
    h.last_heartbeat_ms = 0;  // simüle: 3sn önce
    
    // HAL_GetTick mock: 4000 ms -> timeout
    // E22_Process içinde timeout kontrolü
    // lost_called == true, lost_ctx == &h
    
    // Yeniden bağlanma: h.link_established=true, h.heartbeat_active=false
    // E22_StartHandshake çağrılır (auto)
    // Handshake başarılı simüle -> restored_called == true
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: Build  
Expected: FAIL - logic not implemented

- [ ] **Step 3: Implement in `Core/Src/LoRa_E22_Driver.c`**

`E22_Process` içinde (RX işledikten sonra):
```c
uint32_t now = HAL_GetTick();
if (h->link_established && h->heartbeat_active) {
    if (now - h->last_heartbeat_ms > h->heartbeat_timeout_ms) {
        h->heartbeat_active = false;
        if (h->callbacks.on_heartbeat_lost) {
            h->callbacks.on_heartbeat_lost(h->callbacks.user_ctx);
        }
        // DEFAULT: Auto-reconnect
        E22_StartHandshake(h);
    }
}

// Periyodik heartbeat GÖNDERİM (bizim tarafımızdan):
if (h->link_established && h->heartbeat_active) {
    if (now - h->last_sent_heartbeat_ms > h->heartbeat_period_ms) {
        E22_SendHeartbeat(h);
        h->last_sent_heartbeat_ms = now;
    }
}
```

CRC_ECHO paketi alındığında (RX state machine'de `msg_type==0x03`):
```c
h->last_heartbeat_ms = now;
if (!h->heartbeat_active) {
    h->heartbeat_active = true;
    if (h->callbacks.on_heartbeat_restored) {
        h->callbacks.on_heartbeat_restored(h->callbacks.user_ctx);
    }
}
```

- [ ] **Step 4: Run test to verify it passes**

Run: Build + test (HAL_GetTick mock için test harness veya manual)  
Expected: PASS - callback tetiklenmeli, auto-reconnect çağrılmalı

- [ ] **Step 5: Commit**

```bash
git add Core/Src/LoRa_E22_Driver.c
git commit -m "feat(lora): add heartbeat timeout, callbacks, auto-reconnect"
```

---

### Task 6: E22 Konfigürasyon - E22_Configure, M0/M1 Mod Kontrolü, Register Yazma

**Files:**
- Modify: `Core/Src/LoRa_E22_Driver.c` (append)

**Interfaces:**
- Consumes: Task 1, `HAL_GPIO_WritePin`, `HAL_Delay`, `UartRaw_Send/FlushRx`
- Produces: `E22_Configure()`, `e22_set_mode()`, `e22_write_registers()`, `e22_read_registers()`

- [ ] **Step 1: Write the failing test**

```c
// test_config.c (main.c'ye geçici)
#include "LoRa_E22_Driver.h"

void test_configure(void) {
    E22_Handle_t h = {0};
    h.m0_port = GPIOA; h.m0_pin = GPIO_PIN_0;
    h.m1_port = GPIOA; h.m1_pin = GPIO_PIN_1;
    h.uart = (UartRaw_Handle_t*)0x1;
    
    E22_Config_t cfg = {
        .addh = 0x00, .addl = 0x01, .netid = 0x12,
        .reg0 = 0x62, .reg1 = 0x17, .reg2 = 0x17, .reg3 = 0x00,
        .crypt = 0x0000
    };
    
    // E22_Configure(&h, &cfg, E22_CONFIG_PERSISTENT);
    // -> M1=1,M0=1 (Sleep) -> C2 komutu gönder -> register yaz -> M1=0,M0=0 (Normal)
    // -> UartRaw_FlushRx -> response bekle (0xC2 echo)
    
    // E22_Configure(&h, &cfg, E22_CONFIG_TEMPORARY);
    // -> C0 komutu (RAM only)
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: Build  
Expected: FAIL - `E22_Configure` not defined

- [ ] **Step 3: Implement in `Core/Src/LoRa_E22_Driver.c`**

E22 Komut Protokolü (PDF'e göre tipik):
- **Config komutu:** `C0` (RAM) veya `C2` (Flash) + ADDH + ADDL + NETID + REG0 + REG1 + REG2 + REG3 + CRYPT_H + CRYPT_L
- **Response:** Aynı komut byte'ı echo (C0/C2) + durum

```c
// e22_set_mode(h, mode): M1/M1 pinlerini ayarla
//   MODE_SLEEP: M1=1, M0=1
//   MODE_NORMAL: M1=0, M0=0
//   HAL_Delay(10) // mod değiştirme sonrası

// e22_write_registers(h, cfg, persistent):
//   cmd = persistent ? 0xC2 : 0xC0
//   tx_buf[0] = cmd; tx_buf[1..9] = config bytes
//   UartRaw_FlushRx(h->uart)
//   UartRaw_Send(h->uart, tx_buf, 10)
//   // Response bekle (blocking with timeout 100ms)
//   // UartRaw_Process + UartRaw_Available/Read loop
//   // response[0] == cmd ise OK

// E22_Configure:
//   e22_set_mode(h, MODE_SLEEP)
//   ok = e22_write_registers(h, cfg, mode==E22_CONFIG_PERSISTENT)
//   e22_set_mode(h, MODE_NORMAL)
//   return ok
```

- [ ] **Step 4: Run test to verify it passes**

Run: Build (donanımda test için gerçek modül gerekir, compile-only test)  
Expected: PASS compile

- [ ] **Step 5: Commit**

```bash
git add Core/Src/LoRa_E22_Driver.c
git commit -m "feat(lora): add E22_Configure with M0/M1 control and register write"
```

---

### Task 7: Yardımcı API - GetStats, ResetStats, SetEncoding, SetHeartbeatTiming, IsLinked, IsHeartbeatActive

**Files:**
- Modify: `Core/Src/LoRa_E22_Driver.c` (append)

**Interfaces:**
- Consumes: Task 1 handle yapısı
- Produces: `E22_GetStats()`, `E22_ResetStats()`, `E22_SetEncoding()`, `E22_SetHeartbeatTiming()`, `E22_IsLinked()`, `E22_IsHeartbeatActive()`

- [ ] **Step 1: Write the failing test**

```c
// test_helpers.c (main.c'ye geçici)
#include "LoRa_E22_Driver.h"

void test_helpers(void) {
    E22_Handle_t h = {0};
    h.link_established = true;
    h.heartbeat_active = true;
    h.encoding = E22_ENCODING_FIXED_POINT;
    h.heartbeat_period_ms = 1000;
    h.heartbeat_timeout_ms = 3000;
    
    assert(E22_IsLinked(&h) == true);
    assert(E22_IsHeartbeatActive(&h) == true);
    
    E22_SetEncoding(&h, E22_ENCODING_FLOAT32);
    assert(h.encoding == E22_ENCODING_FLOAT32);
    
    E22_SetHeartbeatTiming(&h, 500, 2000);
    assert(h.heartbeat_period_ms == 500);
    assert(h.heartbeat_timeout_ms == 2000);
    
    E22_Stats_t stats;
    E22_GetStats(&h, &stats);
    // all zero initially
    
    E22_ResetStats(&h);
    // still zero
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: Build  
Expected: FAIL - fonksiyonlar tanımsız

- [ ] **Step 3: Implement in `Core/Src/LoRa_E22_Driver.c`**

Basit getter/setter'lar. `E22_Stats_t` struct'ında: `tx_ok, tx_fail, rx_ok, rx_crc_err, rx_frame_err, hb_lost, hb_restored`. Her TX/RX/Heartbeat olayında ilgili sayaç artırılır.

- [ ] **Step 4: Run test to verify it passes**

Run: Build  
Expected: PASS

- [ ] **Step 5: Commit**

```bash
git add Core/Src/LoRa_E22_Driver.c
git commit -m "feat(lora): add helper APIs - stats, encoding, timing, status"
```

---

### Task 8: CubeMX Konfigürasyonu ve Main Entegrasyon Örneği

**Files:**
- Modify: `Core/Src/main.c` (USER CODE bölümlerine ekleme)
- Document: CubeMX ayarları (README veya comment)

**Interfaces:**
- Consumes: Tüm Task'ler
- Produces: Çalışan main örneği

- [ ] **Step 1: CubeMX ayarlarını doğrula**

CubeMX'de yapılması gerekenler (kullanıcı yapacak, plan sadece belirtir):
1. UART peripheral (USART2/UART4/UART5):
   - Asynchronous, 9600 8N1 (veya E22 config'teki baud)
   - **DMA: Add RX → Circular, Buffer Size 256**
   - **NVIC: UART Global Interrupt Enable**
2. M0, M1 pinleri: GPIO_Output, No Pull, Low Speed, Initial Level: Low (Normal mod)
3. Clock: UART ve GPIO clock enable
4. Generate Code

- [ ] **Step 2: main.c'ye entegrasyon örneği ekle (USER CODE 0/1/2/3 blokları)**

```c
/* USER CODE BEGIN PV */
#include "LoRa_E22_Driver.h"
#include "UART_Driver.h"

UartRaw_Handle_t uart_raw;
E22_Handle_t lora;

void hb_lost(void* ctx) {
    // LED toggle, log, etc.
    E22_StartHandshake((E22_Handle_t*)ctx);
}
void hb_restored(void* ctx) {
    // LED normal
}
/* USER CODE END PV */

/* USER CODE BEGIN 2 */
UartRaw_Init(&uart_raw, &huart4);  // UART4 örneği
E22_Callbacks_t cbs = {.on_heartbeat_lost=hb_lost, .on_heartbeat_restored=hb_restored, .user_ctx=&lora};
E22_Init(&lora, &uart_raw, M0_GPIO_Port, M0_Pin, M1_GPIO_Port, M1_Pin, &cbs);
E22_SetHeartbeatTiming(&lora, 1000, 3000);
E22_SetEncoding(&lora, E22_ENCODING_FIXED_POINT);

// İsteğe bağlı config (boot'ta bir kere)
E22_Config_t cfg = {.addh=0x00, .addl=0x01, .netid=0x12, .reg0=0x62, .reg1=0x17, .reg2=0x17, .reg3=0x00};
E22_Configure(&lora, &cfg, E22_CONFIG_PERSISTENT);

E22_StartHandshake(&lora);
/* USER CODE END 2 */

/* USER CODE BEGIN 3 */
while (1) {
    UartRaw_Process(&uart_raw);
    E22_Process(&lora);
    
    // 100ms'de bir telemetri gönder (örnek)
    static uint32_t last_tx = 0;
    if (HAL_GetTick() - last_tx > 100) {
        E22_Telemetry_t tel = {.vehicle_speed=12.5f, .battery_temp=25.0f, .tank_temp=30.0f, .battery_voltage=48.2f};
        E22_SendTelemetry(&lora, &tel);
        last_tx = HAL_GetTick();
    }
}
/* USER CODE END 3 */
```

- [ ] **Step 3: Build ve flash test**

Run: STM32CubeIDE Debug build → Flash → ST-LINK debug  
Expected: Clean build, modülle haberleşme (hardware test)

- [ ] **Step 4: Commit**

```bash
git add Core/Src/main.c
git commit -m "feat(lora): add main.c integration example in USER CODE blocks"
```

---

### Task 9: Clean Build Doğrulaması ve Final Commit

**Files:**
- All modified/created files

**Interfaces:**
- Consumes: Complete implementation
- Produces: Verified clean build

- [ ] **Step 1: Clean build**

Run: STM32CubeIDE → Project → Clean → Build Debug  
Expected: **0 errors, 0 warnings**

- [ ] **Step 2: Static analysis (opsiyonel)**

Run: `cppcheck --enable=all Core/Src/LoRa_E22_Driver.c Core/Inc/LoRa_E22_Driver.h`  
Expected: No critical issues

- [ ] **Step 3: Final commit**

```bash
git add Core/Inc/LoRa_E22_Driver.h Core/Src/LoRa_E22_Driver.c
git commit -m "feat(lora): complete LoRa E22 upper layer driver

- Packet framing: HEADER(0xAA) PAYLOAD CRC FOOTER(0x55)
- CRC8: payload sum % 256
- Telemetry: speed, battery_temp, tank_temp, battery_voltage (fixed-point x100 or float32)
- E22 config via M0/M1 + UART commands (C0/C2), persistent/temporary modes
- Handshake: custom PING/PONG (CRC_ECHO)
- Heartbeat: periodic telemetry + CRC echo-back, timeout detection
- Callbacks: on_heartbeat_lost (auto-reconnect), on_heartbeat_restored
- Non-blocking TX via UartRaw queue, DMA RX + IDLE IRQ parsing
"
```

---

## Plan Summary

| Task | Component | Files | Est. Effort |
|------|-----------|-------|-------------|
| 1 | Header & Types | `Core/Inc/LoRa_E22_Driver.h` | 1h |
| 2 | CRC, Encoding, Packet Build/Parse | `Core/Src/LoRa_E22_Driver.c` | 2h |
| 3 | Init, Process, RX State Machine | `Core/Src/LoRa_E22_Driver.c` | 2h |
| 4 | TX Functions | `Core/Src/LoRa_E22_Driver.c` | 1h |
| 5 | Heartbeat, Timeout, Callbacks, Reconnect | `Core/Src/LoRa_E22_Driver.c` | 2h |
| 6 | E22 Configure, M0/M1, Registers | `Core/Src/LoRa_E22_Driver.c` | 2h |
| 7 | Helper APIs | `Core/Src/LoRa_E22_Driver.c` | 1h |
| 8 | CubeMX + Main Integration | `Core/Src/main.c` (USER CODE) | 1h |
| 9 | Clean Build Verification | All | 0.5h |
| **Total** | | | **~12.5h** |

---

**Plan complete and saved to `docs/superpowers/plans/2026-12-13-lora-e22-upper-layer.md`. Please review the plan. Which execution approach would you prefer?**

- **Subagent-driven** - A fresh subagent implements each task and a fresh reviewer checks it before the next one starts, then a whole-branch review at the end. Most thorough; costs a fresh context per task and per review.
- **Native** - I implement every task myself in this session, the way this harness runs work, then one fresh reviewer on the most capable model checks the whole branch. Cheapest and fastest; no independent review until the end. Runs well with a mid-tier session model, since the plan carries the design.

**For this plan I recommend Native, because the tasks are tightly coupled through a single C file (LoRa_E22_Driver.c) with shared state machine and helpers - a single context implementing sequentially avoids interface mismatch risk. Does the plan capture what you want, and which approach should we use?**