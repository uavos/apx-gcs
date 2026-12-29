#pragma once

// Shared with the firmware: apx-fw/src/modules/protocols/fbus/fbus_frame.h
// Keep the code of both copies in sync.
//
// FrSky FBUS (F.Port 2.0) frames, bus master side.
//
// Physical layer: single wire, half-duplex, inverted UART (idle low), 8N1,
// 460800 baud (FBUS) or 115200 baud (F.Port 2.0).
//
// The master periodically sends a control frame (RC channels) immediately
// followed by a downlink frame, which addresses one device by its physical ID.
// The addressed device may answer with one uplink frame.
// There is no byte stuffing, frames are separated by idle gaps.
//
// control:  LEN(0x18) TYPE(0xFF) CH[22] FLAGS RSSI CRC      (27 bytes)
// downlink: LEN(0x08) PHYID PRIM APPID[2] DATA[4] CRC       (10 bytes)
// uplink:   LEN(0x08) PHYID PRIM APPID[2] DATA[4] CRC       (10 bytes)
//
// LEN is not covered by CRC, multi-byte fields are little-endian.

#include <cstddef>
#include <cstdint>

namespace fbus {

static constexpr size_t channels{16};

static constexpr size_t control_size{27};
static constexpr size_t downlink_size{10};
static constexpr size_t uplink_size{downlink_size};

static constexpr uint8_t len_control16{0x18};
static constexpr uint8_t len_downlink{0x08};
static constexpr uint8_t type_channels{0xFF};

// channel raw value (11 bits), servo travel -100%..+100%
static constexpr uint16_t ch_min{192};
static constexpr uint16_t ch_mid{992};
static constexpr uint16_t ch_max{1792};

static constexpr uint8_t phy_id_max{0x1A}; // 0x1B is reserved for flight controller

enum prim_e : uint8_t {
    PRIM_NULL = 0x00,
    PRIM_DATA = 0x10,
    PRIM_READ = 0x30,
    PRIM_WRITE = 0x31,
    PRIM_RESPONSE = 0x32,
};

// Xact servo telemetry application IDs
static constexpr uint16_t appid_servo_first{0x6800};
static constexpr uint16_t appid_servo_last{0x680F};

struct uplink_s
{
    uint8_t phy_id; // physical ID without check bits
    uint8_t prim;
    uint16_t appid;
    uint32_t data;
};

// 8 bit sum with carry, complemented
constexpr uint8_t checksum(const uint8_t *buf, size_t size)
{
    uint16_t sum = 0;
    for (size_t i = 0; i < size; i++) {
        sum += buf[i];
        sum += sum >> 8;
        sum &= 0xFF;
    }
    return 0xFF - sum;
}

// physical ID [0..0x1B] with three check bits in the upper part of the byte
constexpr uint8_t phy_id_encode(uint8_t id)
{
    id &= 0x1F;
    const uint8_t b0 = id & 1;
    const uint8_t b1 = (id >> 1) & 1;
    const uint8_t b2 = (id >> 2) & 1;
    const uint8_t b3 = (id >> 3) & 1;
    const uint8_t b4 = (id >> 4) & 1;
    return id
           | ((b0 ^ b1 ^ b2) << 5)
           | ((b2 ^ b3 ^ b4) << 6)
           | ((b0 ^ b2 ^ b4) << 7);
}

constexpr bool phy_id_valid(uint8_t v)
{
    return phy_id_encode(v) == v;
}

// controls value [-1..+1] to channel raw value
constexpr uint16_t ch_value(float v)
{
    if (!(v > -1.f))
        return ch_min;
    if (!(v < 1.f))
        return ch_max;
    return (uint16_t) ((float) ch_mid + v * (float) (ch_max - ch_mid) + 0.5f);
}

// RC channels frame, returns size
constexpr size_t encode_control(uint8_t *buf, const uint16_t *ch, uint8_t flags = 0, uint8_t rssi = 100)
{
    buf[0] = len_control16;
    buf[1] = type_channels;

    // 16 channels, 11 bits each, LSB first
    uint8_t *ptr = &buf[2];
    for (size_t i = 0; i < 22; i++)
        ptr[i] = 0;
    size_t bit = 0;
    for (size_t i = 0; i < channels; i++) {
        const uint16_t v = ch[i] & 0x07FF;
        for (size_t j = 0; j < 11; j++, bit++) {
            if (v & (1u << j))
                ptr[bit / 8] |= (uint8_t) (1u << (bit % 8));
        }
    }

    buf[24] = flags;
    buf[25] = rssi;
    buf[26] = checksum(&buf[1], 25);
    return control_size;
}

// downlink frame, returns size
constexpr size_t encode_downlink(uint8_t *buf, uint8_t phy_id, uint8_t prim, uint16_t appid = 0, uint32_t data = 0)
{
    buf[0] = len_downlink;
    buf[1] = phy_id_encode(phy_id);
    buf[2] = prim;
    buf[3] = (uint8_t) appid;
    buf[4] = (uint8_t) (appid >> 8);
    buf[5] = (uint8_t) data;
    buf[6] = (uint8_t) (data >> 8);
    buf[7] = (uint8_t) (data >> 16);
    buf[8] = (uint8_t) (data >> 24);
    buf[9] = checksum(&buf[1], 8);
    return downlink_size;
}

// poll the device for telemetry data
constexpr size_t encode_poll(uint8_t *buf, uint8_t phy_id)
{
    return encode_downlink(buf, phy_id, PRIM_DATA);
}

// no device is addressed
constexpr size_t encode_null(uint8_t *buf)
{
    return encode_downlink(buf, 0, PRIM_NULL);
}

// decode uplink frame of uplink_size bytes, returns false if not a valid frame
constexpr bool decode_uplink(const uint8_t *buf, uplink_s *f)
{
    if (buf[0] != len_downlink)
        return false;
    if (checksum(&buf[1], 8) != buf[9])
        return false;
    if (!phy_id_valid(buf[1]))
        return false;

    f->phy_id = buf[1] & 0x1F;
    f->prim = buf[2];
    f->appid = (uint16_t) (buf[3] | (buf[4] << 8));
    f->data = (uint32_t) buf[5]
              | ((uint32_t) buf[6] << 8)
              | ((uint32_t) buf[7] << 16)
              | ((uint32_t) buf[8] << 24);
    return true;
}

} // namespace fbus
