#include "LoRa_E22_Driver.h"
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
                payload_len = 13;
            } else if (enc == E22_ENCODING_FLOAT32) {
                payload_len = 21;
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
        payload_len = (enc == E22_ENCODING_FIXED_POINT) ? 13 : 21;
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
        uint16_t offset = 2;  // Skip msg_type (already at buf[1])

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
