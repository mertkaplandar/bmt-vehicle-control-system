#include "LoRa_Com.h"
#include "UART_Driver.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

/* ============================================================================
 * CRC Helper
 * ============================================================================ */

static inline uint8_t e22_crc8(const uint8_t* data, uint16_t len)
{
    uint32_t sum = 0;
    for (uint16_t i = 0; i < len; i++) {
        sum += data[i];
    }
    return (uint8_t)(sum % 256);
}

/* ============================================================================
 * Fixed-Point Encoding Helpers
 * ============================================================================ */

static inline int16_t e22_encode_fixed_point(float f)
{
    return (int16_t)roundf(f * 100.0f);
}

static inline float e22_decode_fixed_point(int16_t v)
{
    return v / 100.0f;
}

/* ============================================================================
 * Float32 Encoding Helpers (IEEE754 little-endian)
 * ============================================================================ */

static inline void e22_encode_float32(float f, uint8_t* buf)
{
    memcpy(buf, &f, sizeof(float));
}

static inline float e22_decode_float32(const uint8_t* buf)
{
    float f;
    memcpy(&f, buf, sizeof(float));
    return f;
}

/* ============================================================================
 * Packet Build Helper
 * ============================================================================ */

static inline uint16_t e22_build_packet(uint8_t* buf, uint16_t max, uint8_t msg_type, uint16_t seq,
                                         const E22_Telemetry_t* tel, E22_Encoding_t enc)
{
    if (buf == NULL || tel == NULL || max < 4) {
        return 0;
    }

    uint16_t payload_len = 0;
    uint16_t total_len = 0;

    switch (msg_type) {
        case E22_MSG_TELEMETRY:
            if (enc == E22_ENCODING_FIXED_POINT) {
                payload_len = 17;  // +4 bytes timestamp
            } else if (enc == E22_ENCODING_FLOAT32) {
                payload_len = 25;  // +4 bytes timestamp
            } else {
                return 0;
            }
            break;

        case E22_MSG_PING:
            payload_len = 13;
            break;

        case E22_MSG_CRC_ECHO:
            payload_len = 5;
            break;

        default:
            return 0;
    }

    total_len = 1 + payload_len + 1 + 1;  // HEADER + PAYLOAD + CRC + FOOTER

    if (max < total_len) {
        return 0;
    }

    buf[0] = E22_HEADER;

    uint8_t* payload = &buf[1];
    payload[0] = msg_type;

    if (msg_type == E22_MSG_TELEMETRY) {
        uint16_t offset = 1;
        // Timestamp (uint32_t, little-endian) - msg_type'den hemen sonra
        payload[offset++] = (uint8_t)(tel->timestamp & 0xFF);
        payload[offset++] = (uint8_t)((tel->timestamp >> 8) & 0xFF);
        payload[offset++] = (uint8_t)((tel->timestamp >> 16) & 0xFF);
        payload[offset++] = (uint8_t)((tel->timestamp >> 24) & 0xFF);

        if (enc == E22_ENCODING_FIXED_POINT) {
            int16_t vs = e22_encode_fixed_point(tel->vehicle_speed);
            int16_t bt = e22_encode_fixed_point(tel->battery_temp);
            int16_t tt = e22_encode_fixed_point(tel->tank_temp);
            int16_t bv = e22_encode_fixed_point(tel->battery_voltage);

            payload[offset++] = (uint8_t)(vs & 0xFF);
            payload[offset++] = (uint8_t)(vs >> 8);
            payload[offset++] = (uint8_t)(bt & 0xFF);
            payload[offset++] = (uint8_t)(bt >> 8);
            payload[offset++] = (uint8_t)(tt & 0xFF);
            payload[offset++] = (uint8_t)(tt >> 8);
            payload[offset++] = (uint8_t)(bv & 0xFF);
            payload[offset++] = (uint8_t)(bv >> 8);
        } else {
            e22_encode_float32(tel->vehicle_speed, &payload[offset]); offset += 4;
            e22_encode_float32(tel->battery_temp, &payload[offset]); offset += 4;
            e22_encode_float32(tel->tank_temp, &payload[offset]); offset += 4;
            e22_encode_float32(tel->battery_voltage, &payload[offset]); offset += 4;
        }

        payload[offset++] = (uint8_t)(seq & 0xFF);
        payload[offset++] = (uint8_t)(seq >> 8);
        payload[offset++] = 0x00;  // reserved[0]
        payload[offset++] = 0x00;  // reserved[1]
    }
    else if (msg_type == E22_MSG_PING) {
        // device_id from STM32 UID_BASE
        uint32_t uid = *(uint32_t*)0x1FFF7A10;
        uint16_t offset = 1;
        payload[offset++] = (uint8_t)(uid & 0xFF);
        payload[offset++] = (uint8_t)((uid >> 8) & 0xFF);
        payload[offset++] = (uint8_t)((uid >> 16) & 0xFF);
        payload[offset++] = (uint8_t)((uid >> 24) & 0xFF);
        payload[offset++] = 0x00;  // fw_version low (placeholder)
        payload[offset++] = 0x00;  // fw_version high (placeholder)
        for (int i = 0; i < 6; i++) {
            payload[offset++] = 0x00;  // reserved
        }
    }
    else if (msg_type == E22_MSG_CRC_ECHO) {
        // This is built elsewhere with specific parameters
        // For now, just fill with zeros
        for (int i = 1; i < payload_len; i++) {
            payload[i] = 0x00;
        }
    }

    // Calculate CRC over payload
    uint8_t crc = e22_crc8(payload, payload_len);
    buf[1 + payload_len] = crc;

    // Footer
    buf[1 + payload_len + 1] = E22_FOOTER;

    return total_len;
}

/* ============================================================================
 * Packet Parse Helper
 * ============================================================================ */

static inline bool e22_parse_packet(const uint8_t* buf, uint16_t len, uint8_t* msg_type, uint16_t* seq,
                                     E22_Telemetry_t* tel, E22_Encoding_t enc)
{
    if (buf == NULL || msg_type == NULL || seq == NULL || tel == NULL || len < 4) {
        return false;
    }

    // Check header
    if (buf[0] != E22_HEADER) {
        return false;
    }

    // Payload length depends on msg_type and encoding
    uint8_t ptype = buf[1];
    uint16_t payload_len = 0;

    if (ptype == E22_MSG_TELEMETRY) {
        payload_len = (enc == E22_ENCODING_FIXED_POINT) ? 17 : 25;  // +4 timestamp
    } else if (ptype == E22_MSG_PING) {
        payload_len = 13;
    } else if (ptype == E22_MSG_CRC_ECHO) {
        payload_len = 5;
    } else {
        return false;
    }

    // Check total length
    uint16_t expected_len = 1 + payload_len + 1 + 1;  // HEADER + PAYLOAD + CRC + FOOTER
    if (len != expected_len) {
        return false;
    }

    // Check footer
    if (buf[1 + payload_len + 1] != E22_FOOTER) {
        return false;
    }

    // Verify CRC
    uint8_t received_crc = buf[1 + payload_len];
    uint8_t calc_crc = e22_crc8(&buf[1], payload_len);
    if (received_crc != calc_crc) {
        return false;
    }

    // Extract fields
    *msg_type = ptype;
    *seq = (uint16_t)buf[1 + payload_len - 2] | ((uint16_t)buf[1 + payload_len - 1] << 8);

    if (ptype == E22_MSG_TELEMETRY) {
        uint16_t offset = 1;  // msg_type at buf[1], timestamp starts at buf[2]

        // Timestamp (uint32_t, little-endian) - msg_type'den hemen sonra
        tel->timestamp = (uint32_t)buf[1 + offset] |
                         ((uint32_t)buf[1 + offset + 1] << 8) |
                         ((uint32_t)buf[1 + offset + 2] << 16) |
                         ((uint32_t)buf[1 + offset + 3] << 24);
        offset += 4;

        if (enc == E22_ENCODING_FIXED_POINT) {
            int16_t vs = (int16_t)(buf[1 + offset] | (buf[1 + offset + 1] << 8)); offset += 2;
            int16_t bt = (int16_t)(buf[1 + offset] | (buf[1 + offset + 1] << 8)); offset += 2;
            int16_t tt = (int16_t)(buf[1 + offset] | (buf[1 + offset + 1] << 8)); offset += 2;
            int16_t bv = (int16_t)(buf[1 + offset] | (buf[1 + offset + 1] << 8));

            tel->vehicle_speed = e22_decode_fixed_point(vs);
            tel->battery_temp = e22_decode_fixed_point(bt);
            tel->tank_temp = e22_decode_fixed_point(tt);
            tel->battery_voltage = e22_decode_fixed_point(bv);
        } else {
            tel->vehicle_speed = e22_decode_float32(&buf[1 + offset]); offset += 4;
            tel->battery_temp = e22_decode_float32(&buf[1 + offset]); offset += 4;
            tel->tank_temp = e22_decode_float32(&buf[1 + offset]); offset += 4;
            tel->battery_voltage = e22_decode_float32(&buf[1 + offset]);
        }
    }

    return true;
}

/* ============================================================================
 * CRC_ECHO Packet Build Helper (specific for heartbeat response)
 * ============================================================================ */

static inline uint16_t e22_build_crc_echo_packet(uint8_t* buf, uint16_t max, uint16_t orig_seq, uint8_t orig_crc)
{
    if (buf == NULL || max < 8) {  // HEADER(1) + PAYLOAD(5) + CRC(1) + FOOTER(1) = 8
        return 0;
    }

    buf[0] = E22_HEADER;

    uint8_t* payload = &buf[1];
    payload[0] = E22_MSG_CRC_ECHO;
    payload[1] = (uint8_t)(orig_seq & 0xFF);
    payload[2] = (uint8_t)(orig_seq >> 8);
    payload[3] = orig_crc;
    payload[4] = 0x00;  // reserved

    uint8_t crc = e22_crc8(payload, 5);
    buf[1 + 5] = crc;
    buf[1 + 5 + 1] = E22_FOOTER;

    return 8;
}

/* ============================================================================
 * Internal RX State Machine (static)
 * ============================================================================ */

static void e22_rx_process(E22_Handle_t* h)
{
    while (UartRaw_Available(h->uart) > 0) {
        uint8_t byte;
        uint16_t read = UartRaw_Read(h->uart, &byte, 1);
        if (read == 0) {
            break;
        }

        switch (h->rx_state) {
            case RX_WAIT_HEADER:
                if (byte == E22_HEADER) {
                    h->rx_state = RX_PAYLOAD;
                    h->rx_index = 0;
                }
                break;

            case RX_PAYLOAD:
                if (h->rx_index < sizeof(h->rx_buffer)) {
                    h->rx_buffer[h->rx_index++] = byte;
                }

                // After first byte (msg_type), determine expected payload length
                if (h->rx_index == 1) {
                    uint8_t msg_type = h->rx_buffer[0];
                    if (msg_type == E22_MSG_TELEMETRY) {
                        h->rx_expected_len = (h->encoding == E22_ENCODING_FIXED_POINT) ? 17 : 25;  // +4 timestamp
                    } else if (msg_type == E22_MSG_PING) {
                        h->rx_expected_len = 13;
                    } else if (msg_type == E22_MSG_CRC_ECHO) {
                        h->rx_expected_len = 5;
                    } else {
                        h->rx_state = RX_WAIT_HEADER;
                        h->stats.rx_frame_err++;
                    }
                }

                // Check if payload complete
                if (h->rx_index >= h->rx_expected_len) {
                    h->rx_state = RX_CRC;
                }
                break;

            case RX_CRC:
                h->rx_crc = byte;
                h->rx_state = RX_FOOTER;
                break;

            case RX_FOOTER:
                if (byte == E22_FOOTER) {
                    // Full packet received - parse it
                    uint8_t msg_type;
                    uint16_t seq;
                    E22_Telemetry_t tel;

                    // Build full packet buffer for parse function
                    uint8_t full_pkt[64];
                    full_pkt[0] = E22_HEADER;
                    memcpy(&full_pkt[1], h->rx_buffer, h->rx_expected_len);
                    full_pkt[1 + h->rx_expected_len] = h->rx_crc;
                    full_pkt[1 + h->rx_expected_len + 1] = E22_FOOTER;
                    uint16_t full_len = 1 + h->rx_expected_len + 1 + 1;

                    if (e22_parse_packet(full_pkt, full_len, &msg_type, &seq, &tel, h->encoding)) {
                        h->stats.rx_ok++;
                        h->last_rx_sequence = seq;

                        // Handle different message types
                        switch (msg_type) {
                            case E22_MSG_TELEMETRY:
                                // Telemetry received - update heartbeat, auto-reply with CRC_ECHO
                                h->last_heartbeat_ms = HAL_GetTick();
                                if (!h->heartbeat_active) {
                                    h->heartbeat_active = true;
                                    if (h->callbacks.on_heartbeat_restored) {
                                        h->callbacks.on_heartbeat_restored(h->callbacks.user_ctx);
                                    }
                                    h->stats.hb_restored++;
                                }

                                // Auto-reply with CRC_ECHO containing orig_sequence and orig_crc
                                {
                                    uint8_t tx_buf[64];
                                    uint16_t tx_len = e22_build_crc_echo_packet(tx_buf, sizeof(tx_buf), seq, h->rx_crc);
                                    if (tx_len > 0) {
                                        UartRaw_Send(h->uart, tx_buf, tx_len);
                                    }
                                }
                                break;

                            case E22_MSG_PING:
                                // Handshake PING received - reply with CRC_ECHO, mark link established
                                h->link_established = true;
                                h->heartbeat_active = true;
                                h->last_heartbeat_ms = HAL_GetTick();
                                h->stats.hb_restored++;

                                // Auto-reply with CRC_ECHO (using seq and crc from PING)
                                {
                                    uint8_t tx_buf[64];
                                    uint16_t tx_len = e22_build_crc_echo_packet(tx_buf, sizeof(tx_buf), seq, h->rx_crc);
                                    if (tx_len > 0) {
                                        UartRaw_Send(h->uart, tx_buf, tx_len);
                                    }
                                }
                                break;

                            case E22_MSG_CRC_ECHO:
                                // Heartbeat response received - our sent packet was acknowledged
                                h->last_heartbeat_ms = HAL_GetTick();
                                if (!h->heartbeat_active) {
                                    h->heartbeat_active = true;
                                    if (h->callbacks.on_heartbeat_restored) {
                                        h->callbacks.on_heartbeat_restored(h->callbacks.user_ctx);
                                    }
                                    h->stats.hb_restored++;
                                }
                                break;
                        }
                    } else {
                        h->stats.rx_crc_err++;
                    }
                } else {
                    h->stats.rx_frame_err++;
                }
                h->rx_state = RX_WAIT_HEADER;
                break;
        }

        // Buffer overflow protection
        if (h->rx_index >= sizeof(h->rx_buffer)) {
            h->rx_state = RX_WAIT_HEADER;
            h->rx_index = 0;
            h->stats.rx_frame_err++;
        }
    }
}

/* ============================================================================
 * Public API Functions
 * ============================================================================ */

bool E22_Init(E22_Handle_t* h, UartRaw_Handle_t* uart,
              GPIO_TypeDef* m0_port, uint16_t m0_pin,
              GPIO_TypeDef* m1_port, uint16_t m1_pin,
              const E22_Callbacks_t* callbacks)
{
    if (h == NULL || uart == NULL || callbacks == NULL) {
        return false;
    }

    // Zero-initialize handle
    memset(h, 0, sizeof(*h));

    // Copy parameters
    h->uart = uart;
    h->m0_port = m0_port;
    h->m0_pin = m0_pin;
    h->m1_port = m1_port;
    h->m1_pin = m1_pin;
    h->callbacks = *callbacks;

    // Set defaults
    h->encoding = E22_ENCODING_FIXED_POINT;
    h->heartbeat_period_ms = 1000;
    h->heartbeat_timeout_ms = 3000;

    // Set initial state
    h->link_established = false;
    h->heartbeat_active = false;
    h->rx_state = RX_WAIT_HEADER;
    h->tx_sequence = 0;

    // Set M0=0, M1=0 (Normal mode)
    HAL_GPIO_WritePin(m0_port, m0_pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(m1_port, m1_pin, GPIO_PIN_RESET);

    // UART, çağıran tarafından UartRaw_Init() ile önceden başlatılmış olmalı
    if (uart->huart == NULL)
    {
        return false;
    }

    return true;
}

void E22_Process(E22_Handle_t* h)
{
    if (h == NULL) {
        return;
    }

    // Process UART (handles DMA/IDLE and TX queue)
    UartRaw_Process(h->uart);

    // RX state machine
    e22_rx_process(h);

    uint32_t now = HAL_GetTick();

    // Heartbeat timeout check
    if (h->link_established && h->heartbeat_active) {
        if (now - h->last_heartbeat_ms > h->heartbeat_timeout_ms) {
            h->heartbeat_active = false;
            h->stats.hb_lost++;
            if (h->callbacks.on_heartbeat_lost) {
                h->callbacks.on_heartbeat_lost(h->callbacks.user_ctx);
            }
            // Auto-reconnect: start handshake
            E22_StartHandshake(h);
        }
    }

    // Periodic heartbeat SEND
    if (h->link_established && h->heartbeat_active) {
        if (now - h->last_sent_heartbeat_ms > h->heartbeat_period_ms) {
            E22_SendHeartbeat(h);
            h->last_sent_heartbeat_ms = now;
        }
    }
}

/* ============================================================================
 * Additional Public API Functions (stubs for referenced functions)
 * ============================================================================ */

bool E22_StartHandshake(E22_Handle_t* h)
{
    if (h == NULL || h->uart == NULL) {
        return false;
    }

    // Reset link state for new handshake
    h->link_established = false;
    h->heartbeat_active = false;

    uint8_t tx_buf[64];
    E22_Telemetry_t dummy_tel = {0};
    uint16_t tx_len = e22_build_packet(tx_buf, sizeof(tx_buf), E22_MSG_PING, h->tx_sequence++, &dummy_tel, h->encoding);
    if (tx_len == 0) {
        h->stats.tx_fail++;
        return false;
    }

    bool ok = UartRaw_Send(h->uart, tx_buf, tx_len);
    if (ok) {
        h->stats.tx_ok++;
    } else {
        h->stats.tx_fail++;
    }
    return ok;
}

bool E22_SendHeartbeat(E22_Handle_t* h)
{
    if (h == NULL || h->uart == NULL) {
        return false;
    }

    // CRC_ECHO heartbeat response - uses last received sequence and CRC
    uint8_t tx_buf[64];
    uint16_t tx_len = e22_build_crc_echo_packet(tx_buf, sizeof(tx_buf), h->last_rx_sequence, h->rx_crc);
    if (tx_len == 0) {
        h->stats.tx_fail++;
        return false;
    }

    bool ok = UartRaw_Send(h->uart, tx_buf, tx_len);
    if (ok) {
        h->stats.tx_ok++;
    } else {
        h->stats.tx_fail++;
    }
    return ok;
}

bool E22_SendTelemetry(E22_Handle_t* h, const E22_Telemetry_t* telemetry)
{
    if (h == NULL || h->uart == NULL || telemetry == NULL) {
        return false;
    }

    uint8_t tx_buf[64];
    uint16_t tx_len = e22_build_packet(tx_buf, sizeof(tx_buf), E22_MSG_TELEMETRY, h->tx_sequence++, telemetry, h->encoding);
    if (tx_len == 0) {
        h->stats.tx_fail++;
        return false;
    }

    bool ok = UartRaw_Send(h->uart, tx_buf, tx_len);
    if (ok) {
        h->stats.tx_ok++;
    } else {
        h->stats.tx_fail++;
    }
    return ok;
}

/* ============================================================================
 * Helper API Functions
 * ============================================================================ */

bool E22_IsLinked(const E22_Handle_t* h)
{
    if (h == NULL) {
        return false;
    }
    return h->link_established;
}

bool E22_IsHeartbeatActive(const E22_Handle_t* h)
{
    if (h == NULL) {
        return false;
    }
    return h->heartbeat_active;
}

void E22_SetEncoding(E22_Handle_t* h, E22_Encoding_t encoding)
{
    if (h == NULL) {
        return;
    }
    h->encoding = encoding;
}

void E22_SetHeartbeatTiming(E22_Handle_t* h, uint32_t period_ms, uint32_t timeout_ms)
{
    if (h == NULL) {
        return;
    }
    h->heartbeat_period_ms = period_ms;
    h->heartbeat_timeout_ms = timeout_ms;
}

void E22_GetStats(const E22_Handle_t* h, E22_Stats_t* stats)
{
    if (h == NULL || stats == NULL) {
        return;
    }
    memcpy(stats, &h->stats, sizeof(E22_Stats_t));
}

void E22_ResetStats(E22_Handle_t* h)
{
    if (h == NULL) {
        return;
    }
    memset(&h->stats, 0, sizeof(h->stats));
}

/* ============================================================================
 * E22 Configuration Functions
 * ============================================================================ */

void e22_set_mode(E22_Handle_t* h, uint8_t mode)
{
    if (h == NULL) {
        return;
    }

    if (mode == 0) {
        /* Normal mode: M1=0, M0=0 */
        HAL_GPIO_WritePin(h->m1_port, h->m1_pin, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(h->m0_port, h->m0_pin, GPIO_PIN_RESET);
    } else {
        /* Sleep/Config mode: M1=1, M0=1 */
        HAL_GPIO_WritePin(h->m1_port, h->m1_pin, GPIO_PIN_SET);
        HAL_GPIO_WritePin(h->m0_port, h->m0_pin, GPIO_PIN_SET);
    }

    HAL_Delay(10);
}

bool e22_write_registers(E22_Handle_t* h, const E22_Config_t* cfg, E22_ConfigMode_t mode)
{
    if (h == NULL || h->uart == NULL || cfg == NULL) {
        return false;
    }

    uint8_t cmd = (mode == E22_CONFIG_PERSISTENT) ? 0xC2 : 0xC0;
    uint8_t buf[10];

    buf[0] = cmd;
    buf[1] = cfg->addh;
    buf[2] = cfg->addl;
    buf[3] = cfg->netid;
    buf[4] = cfg->reg0;
    buf[5] = cfg->reg1;
    buf[6] = cfg->reg2;
    buf[7] = cfg->reg3;
    buf[8] = (uint8_t)(cfg->crypt >> 8);
    buf[9] = (uint8_t)(cfg->crypt & 0xFF);

    UartRaw_FlushRx(h->uart);

    if (!UartRaw_Send(h->uart, buf, 10)) {
        return false;
    }

    uint32_t start = HAL_GetTick();
    uint8_t response[10];
    uint16_t received = 0;

    while ((HAL_GetTick() - start) < 100) {
        UartRaw_Process(h->uart);

        uint16_t avail = UartRaw_Available(h->uart);
        if (avail >= 10) {
            received = UartRaw_Read(h->uart, response, 10);
            break;
        }

        HAL_Delay(1);
    }

    if (received != 10) {
        return false;
    }

    return (response[0] == cmd);
}

bool e22_read_registers(E22_Handle_t* h, E22_Config_t* cfg)
{
    if (h == NULL || h->uart == NULL || cfg == NULL) {
        return false;
    }

    e22_set_mode(h, 1);
    HAL_Delay(10);

    UartRaw_FlushRx(h->uart);

    uint8_t buf[10];
    buf[0] = 0xC1;
    buf[1] = cfg->addh;
    buf[2] = cfg->addl;
    buf[3] = cfg->netid;
    buf[4] = 0x00;
    buf[5] = 0x00;
    buf[6] = 0x00;
    buf[7] = 0x00;
    buf[8] = 0x00;
    buf[9] = 0x00;

    if (!UartRaw_Send(h->uart, buf, 10)) {
        e22_set_mode(h, 0);
        HAL_Delay(10);
        return false;
    }

    uint32_t start = HAL_GetTick();
    uint8_t response[10];
    uint16_t received = 0;

    while ((HAL_GetTick() - start) < 100) {
        UartRaw_Process(h->uart);

        uint16_t avail = UartRaw_Available(h->uart);
        if (avail >= 10) {
            received = UartRaw_Read(h->uart, response, 10);
            break;
        }

        HAL_Delay(1);
    }

    bool ok = false;
    if (received == 10 && response[0] == 0xC1) {
        cfg->addh = response[1];
        cfg->addl = response[2];
        cfg->netid = response[3];
        cfg->reg0 = response[4];
        cfg->reg1 = response[5];
        cfg->reg2 = response[6];
        cfg->reg3 = response[7];
        cfg->crypt = ((uint16_t)response[8] << 8) | response[9];
        ok = true;
    }

    e22_set_mode(h, 0);
    HAL_Delay(10);

    return ok;
}

bool E22_Configure(E22_Handle_t* h, const E22_Config_t* cfg, E22_ConfigMode_t mode)
{
    if (h == NULL || cfg == NULL) {
        return false;
    }

    e22_set_mode(h, 1);
    HAL_Delay(10);

    bool ok = e22_write_registers(h, cfg, mode);

    e22_set_mode(h, 0);
    HAL_Delay(10);

    return ok;
}
