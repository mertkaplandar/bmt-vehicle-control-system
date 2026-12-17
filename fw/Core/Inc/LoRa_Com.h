#ifndef LORA_COM_H
#define LORA_COM_H

#include "UART_Driver.h"
#include <stdint.h>
#include <stdbool.h>

/* ============================================================================
 * CubeMX Configuration Requirements (USER DOCUMENTATION)
 * ============================================================================
 * This communication layer requires the following CubeMX configuration.
 * These settings must be configured in the .ioc file and regenerated.
 *
 * UART PERIPHERAL (USART1 / PA9 TX, PA10 RX on J13.4/J13.5):
 *   - Mode: Asynchronous
 *   - Baud Rate: 9600 8N1 (E22 REG0 = 0x62 ile uyumlu; main.c USER CODE 2'de ayarlanır)
 *   - Word Length: 8 bits
 *   - Parity: None
 *   - Stop Bits: 1
 *   - DMA Settings (opsiyonel):
 *       * Monitör .ioc'inde USART1 DMA'sı yoktur; UartRaw bu örnekte IT (kesme) moduna
 *         düşer. DMA eklenirse RX: Circular, 256 B (UART_RAW_DMA_RX_SIZE) kullanılır.
 *   - NVIC: USART1 global interrupt etkin olmalı (main.c USER CODE 2'de açılır,
 *           USART1_IRQHandler stm32f4xx_it.c USER CODE 1'dedir).
 *
 * M0/M1 GPIO PINS (Mode Control Pins):
 *   - Pin Mode: GPIO_Output
 *   - Pull: No Pull
 *   - Speed: Low
 *   - Initial Level: Low (Normal mode: M1=0, M0=0)
 *   - User Labels: M0, M1 (for easy reference in code)
 *
 * AUX GPIO PIN (Optional, for busy detection):
 *   - Pin Mode: GPIO_Input
 *   - Pull: No Pull
 *   - User Label: AUX
 *
 * CLOCK CONFIGURATION:
 *   - UART peripheral clock enabled
 *   - GPIO port clocks enabled (for M0/M1/AUX pins)
 *
 * NOTE: USER CODE blocks in main.c are preserved across CubeMX regeneration.
 *       Add your LoRa initialization and processing code in those blocks.
 * ============================================================================ */

/* ============================================================================
 * Sabitler
 * ============================================================================ */

#define E22_HEADER          0xAA
#define E22_FOOTER          0x55
#define E22_MSG_TELEMETRY   0x01
#define E22_MSG_PING        0x02
#define E22_MSG_CRC_ECHO    0x03

/* ============================================================================
 * Enum Tipleri
 * ============================================================================ */

typedef enum {
    E22_ENCODING_FIXED_POINT = 0,
    E22_ENCODING_FLOAT32     = 1
} E22_Encoding_t;

typedef enum {
    E22_CONFIG_TEMPORARY  = 0x00,
    E22_CONFIG_PERSISTENT = 0x01
} E22_ConfigMode_t;

typedef enum {
    RX_WAIT_HEADER = 0,
    RX_PAYLOAD     = 1,
    RX_CRC         = 2,
    RX_FOOTER      = 3
} E22_RxState_t;

/* ============================================================================
 * Veri Yapıları
 * ============================================================================ */

typedef struct {
    uint32_t timestamp;      // ms cinsinden sistem başlangıcından itibaren geçen süre (HAL_GetTick)
    float vehicle_speed;
    float battery_temp;
    float tank_temp;
    float battery_voltage;
} E22_Telemetry_t;

typedef struct {
    uint8_t addh;
    uint8_t addl;
    uint8_t netid;
    uint8_t reg0;
    uint8_t reg1;
    uint8_t reg2;
    uint8_t reg3;
    uint16_t crypt;
} E22_Config_t;

typedef struct {
    uint32_t tx_ok;
    uint32_t tx_fail;
    uint32_t rx_ok;
    uint32_t rx_crc_err;
    uint32_t rx_frame_err;
    uint32_t hb_lost;
    uint32_t hb_restored;
} E22_Stats_t;

typedef struct {
    void (*on_heartbeat_lost)(void *user_ctx);
    void (*on_heartbeat_restored)(void *user_ctx);
    void *user_ctx;
} E22_Callbacks_t;

typedef struct {
    UartRaw_Handle_t *uart;
    GPIO_TypeDef *m0_port;
    uint16_t m0_pin;
    GPIO_TypeDef *m1_port;
    uint16_t m1_pin;
    E22_Encoding_t encoding;
    uint32_t heartbeat_period_ms;
    uint32_t heartbeat_timeout_ms;
    E22_Callbacks_t callbacks;
    uint16_t tx_sequence;
    uint16_t last_rx_sequence;
    uint32_t last_heartbeat_ms;
    uint32_t last_sent_heartbeat_ms;
    bool link_established;
    bool heartbeat_active;
    E22_RxState_t rx_state;
    uint8_t rx_buffer[64];
    uint8_t rx_expected_len;
    uint8_t rx_index;
    uint8_t rx_crc;
    E22_Stats_t stats;
} E22_Handle_t;

/* ============================================================================
 * API Fonksiyon Prototipleri
 * ============================================================================ */

/**
 * @brief LoRa E22 handle'ını başlatır
 * @param h Handle pointer
 * @param uart UartRaw handle pointer
 * @param m0_port M0 pin portu
 * @param m0_pin M0 pin numarası
 * @param m1_port M1 pin portu
 * @param m1_pin M1 pin numarası
 * @param callbacks Callback fonksiyonları (NULL olabilir)
 * @return true başarılı, false başarısız
 */
bool E22_Init(E22_Handle_t *h, UartRaw_Handle_t *uart,
              GPIO_TypeDef *m0_port, uint16_t m0_pin,
              GPIO_TypeDef *m1_port, uint16_t m1_pin,
              const E22_Callbacks_t *callbacks);

/**
 * @brief Periyodik işleme fonksiyonu (main loop'ta çağrılmalı)
 * @param h Handle pointer
 */
void E22_Process(E22_Handle_t *h);

/**
 * @brief E22 modülünü konfigürasyon modunda ayarlar
 * @param h Handle pointer
 * @param cfg Konfigürasyon yapısı
 * @param mode TEMPORARY (RAM) veya PERSISTENT (Flash)
 * @return true başarılı, false başarısız
 */
bool E22_Configure(E22_Handle_t *h, const E22_Config_t *cfg, E22_ConfigMode_t mode);

/**
 * @brief Telemetri paketi gönderir
 * @param h Handle pointer
 * @param telemetry Telemetri verisi
 * @return true kuyruğa alındı, false hata (kuyruk dolu vb.)
 */
bool E22_SendTelemetry(E22_Handle_t *h, const E22_Telemetry_t *telemetry);

/**
 * @brief Handshake başlatır (PING paketi gönderir)
 * @param h Handle pointer
 * @return true kuyruğa alındı, false hata
 */
bool E22_StartHandshake(E22_Handle_t *h);

/**
 * @brief Heartbeat (CRC_ECHO) paketi gönderir
 * @param h Handle pointer
 * @return true kuyruğa alındı, false hata
 */
bool E22_SendHeartbeat(E22_Handle_t *h);

/**
 * @brief Link kuruldu mu kontrolü
 * @param h Handle pointer
 * @return true link kurulu, false link yok
 */
bool E22_IsLinked(const E22_Handle_t *h);

/**
 * @brief Heartbeat aktif mi kontrolü
 * @param h Handle pointer
 * @return true aktif, false pasif
 */
bool E22_IsHeartbeatActive(const E22_Handle_t *h);

/**
 * @brief Encoding modunu ayarlar
 * @param h Handle pointer
 * @param encoding FIXED_POINT veya FLOAT32
 */
void E22_SetEncoding(E22_Handle_t *h, E22_Encoding_t encoding);

/**
 * @brief Heartbeat zamanlamasını ayarlar
 * @param h Handle pointer
 * @param period_ms Gönderim periyodu (ms)
 * @param timeout_ms Timeout süresi (ms)
 */
void E22_SetHeartbeatTiming(E22_Handle_t *h, uint32_t period_ms, uint32_t timeout_ms);

/**
 * @brief İstatistikleri alır
 * @param h Handle pointer
 * @param stats Çıktı istatistik yapısı
 */
void E22_GetStats(const E22_Handle_t *h, E22_Stats_t *stats);

/**
 * @brief İstatistikleri sıfırlar
 * @param h Handle pointer
 */
void E22_ResetStats(E22_Handle_t *h);

#endif /* LORA_E22_DRV_H */