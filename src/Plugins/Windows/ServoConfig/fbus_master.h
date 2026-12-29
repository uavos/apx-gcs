#pragma once

// FBUS bus master service logic: device discovery and Xact servo setup.
// Driven by the periodic update of the bus, time is in microseconds.
//
// Every update the master has one downlink slot (see fbus_frame.h).
// The slot is used for a service request when a service is active,
// otherwise it is free for the telemetry poll.
//
// Servo settings are accessed by registers ("fields"):
//  read:  downlink PRIM_READ with the field in data[0], then the servo is
//         polled with PRIM_DATA until it answers PRIM_RESPONSE with the
//         field in data[0] and the value in data[1..2];
//  write: downlink PRIM_WRITE with the field in data[0] and the value in
//         data[1..2], not acknowledged;
//  save:  write SAVE_PRIME=7, then write WRITE_FLASH=0.
// Holding strength is written in pair with HOLD_PAIR=10.
// Requests must carry the application ID reported by the servo telemetry.

#include "fbus_frame.h"

namespace fbus {

// Xact servo registers
enum field_e : uint8_t {
    FIELD_PHY_ID = 0x00,      // physical ID [0..26]
    FIELD_APP_ID = 0x01,      // application ID offset [0..15]
    FIELD_DATA_RATE = 0x02,   // telemetry interval [ms]
    FIELD_RANGE = 0x04,       // 0=120deg, 1=90deg, 2=180deg
    FIELD_DIRECTION = 0x05,   // 0=clockwise, 1=anticlockwise
    FIELD_PULSE = 0x06,       // 0=1500us, 1=760us
    FIELD_CHANNEL = 0x07,     // control channel, 0=CH1
    FIELD_CENTER = 0x08,      // neutral position, signed byte [-125..125]
    FIELD_HOLD = 0x11,        // holding strength [4..15]
    FIELD_HOLD_PAIR = 0x12,   // must be written with 10 after HOLD is changed
    FIELD_SMOOTH = 0x13,      // operation smoothing [0..50]
    FIELD_SAVE_PRIME = 0x15,  // must be written with 7 before WRITE_FLASH
    FIELD_DEADBAND = 0x21,    // deadband [0..90]
    FIELD_WRITE_FLASH = 0x30, // save settings to flash
    FIELD_FW = 0xFE,          // firmware version, read only
};

// settings table, values are as seen by the user
struct setting_s
{
    uint8_t field;
    const char *name;
    int32_t min;
    int32_t max;
    bool writable;
};

static constexpr setting_s settings[] = {
    {FIELD_PHY_ID, "ID", 0, phy_id_max, true},
    {FIELD_APP_ID, "APPID", 0, 15, true},
    {FIELD_DATA_RATE, "RATE", 10, 60000, true},
    {FIELD_RANGE, "RANGE", 0, 2, true},
    {FIELD_DIRECTION, "DIR", 0, 1, true},
    {FIELD_PULSE, "PULSE", 0, 1, true},
    {FIELD_CHANNEL, "CH", 1, channels, true},
    {FIELD_CENTER, "CENTER", -125, 125, true},
    {FIELD_HOLD, "HOLD", 4, 15, true},
    {FIELD_SMOOTH, "SMOOTH", 0, 50, true},
    {FIELD_DEADBAND, "DEADBAND", 0, 90, true},
    {FIELD_FW, "FW", 0, 255, false},
};
static constexpr size_t settings_cnt{sizeof(settings) / sizeof(settings[0])};

// user value to register value
constexpr uint16_t setting_raw(uint8_t field, int32_t v)
{
    switch (field) {
    case FIELD_CHANNEL:
        return (uint16_t) (v - 1);
    case FIELD_CENTER:
        return (uint8_t) (int8_t) v;
    }
    return (uint16_t) v;
}

// register value to user value
constexpr int32_t setting_value(uint8_t field, uint16_t raw)
{
    switch (field) {
    case FIELD_CHANNEL:
        return (int32_t) raw + 1;
    case FIELD_CENTER:
        return (int8_t) (uint8_t) raw;
    case FIELD_FW:
        return raw & 0xFF;
    }
    return raw;
}

class Master
{
public:
    enum result_e : uint8_t {
        DONE,      // service completed
        NOT_FOUND, // no replies from the servo
        NO_DATA,   // servo replies, but sends no telemetry (application ID is unknown)
        NO_REPLY,  // register value is not confirmed by the servo
        MISMATCH,  // register value differs after write
    };

    // start scan of all physical IDs
    void scan(uint32_t now)
    {
        for (auto &v : _appid)
            v = 0;
        _present = 0;
        _found = 0;
        _scan_id = 0;
        _t0 = now;
        _state = SCAN;
    }

    // start reading of all settings of the servo
    void read(uint32_t now, uint8_t id)
    {
        _id = id & 0x1F;
        _idx = 0;
        _write = false;
        find(now);
    }

    // start writing of the setting (settings table index) to the servo
    // the value is saved to flash and read back
    // returns false if the value is not acceptable
    bool write(uint32_t now, uint8_t id, size_t idx, int32_t value)
    {
        if (idx >= settings_cnt)
            return false;
        const setting_s &s = settings[idx];
        if (!s.writable || value < s.min || value > s.max)
            return false;

        _id = id & 0x1F;
        _idx = idx;
        _write = true;
        _wvalue = setting_raw(s.field, value);
        find(now);
        return true;
    }

    inline bool busy() const { return _state != IDLE; }

    // application ID of the device seen on the bus or zero
    inline uint16_t appid(uint8_t id) const { return id <= phy_id_max ? _appid[id] : 0; }

    // uplink frame received
    void uplink(uint32_t now, const uplink_s &f)
    {
        if (f.phy_id > phy_id_max)
            return;

        switch (f.prim) {
        case PRIM_NULL:
            // device is polled, but has no data to send
            if (f.appid || f.data)
                break;
            present(f.phy_id, 0);
            break;

        case PRIM_DATA:
            // device telemetry
            // zero application ID is an echo of the poll frame
            if (!f.appid)
                break;
            present(f.phy_id, f.appid);
            _appid[f.phy_id] = f.appid;
            break;

        case PRIM_RESPONSE:
            // register value
            if (_state != READ_WAIT)
                break;
            if (f.phy_id != _id || (f.data & 0xFF) != settings[_idx].field)
                break;
            read_done(now, true, (uint16_t) (f.data >> 8));
            break;
        }
    }

    // fill the downlink frame of the update
    // returns frame size or zero if the downlink slot is free
    size_t downlink(uint32_t now, uint8_t *buf)
    {
        switch (_state) {
        case IDLE:
            break;

        case SCAN:
            if (elapsed(now) >= scan_time) {
                _state = IDLE;
                fbus_scan_done(_found);
                break;
            }
            if (_scan_id > phy_id_max)
                _scan_id = 0;
            return encode_poll(buf, _scan_id++);

        case FIND:
            // wait for telemetry of the servo to get its application ID
            if (_appid[_id]) {
                if (_write) {
                    _state = WRITE_VALUE;
                } else {
                    _state = READ_REQUEST;
                    _retry = 0;
                }
                return downlink(now, buf);
            }
            if (elapsed(now) >= find_time) {
                _state = IDLE;
                fbus_done(_id, (_present >> _id) & 1 ? NO_DATA : NOT_FOUND);
                break;
            }
            return encode_poll(buf, _id);

        case READ_REQUEST:
            _state = READ_WAIT;
            _t0 = now;
            return encode_downlink(buf, _id, PRIM_READ, _appid[_id], settings[_idx].field);

        case READ_WAIT:
            if (elapsed(now) >= read_time) {
                if (_retry < read_retries) {
                    _retry++;
                    _state = READ_REQUEST;
                    return downlink(now, buf);
                }
                read_done(now, false, 0);
                return downlink(now, buf);
            }
            return encode_downlink(buf, _id, PRIM_DATA, _appid[_id]);

        case WRITE_VALUE: {
            const uint8_t field = settings[_idx].field;
            const size_t size = encode_downlink(buf, _id, PRIM_WRITE, _appid[_id], field | ((uint32_t) _wvalue << 8));
            // the servo is addressed by its new IDs after they are changed
            if (field == FIELD_PHY_ID) {
                const uint16_t a = _appid[_id];
                _appid[_id] = 0;
                _id = (uint8_t) _wvalue;
                _appid[_id] = a;
            } else if (field == FIELD_APP_ID) {
                _appid[_id] = appid_servo_first + _wvalue;
            }
            _state = field == FIELD_HOLD ? WRITE_PAIR : WRITE_PRIME;
            return size;
        }

        case WRITE_PAIR:
            _state = WRITE_PRIME;
            return encode_downlink(buf, _id, PRIM_WRITE, _appid[_id], FIELD_HOLD_PAIR | (10u << 8));

        case WRITE_PRIME:
            _state = WRITE_FLASH;
            return encode_downlink(buf, _id, PRIM_WRITE, _appid[_id], FIELD_SAVE_PRIME | (7u << 8));

        case WRITE_FLASH:
            _state = WRITE_SETTLE;
            _t0 = now;
            return encode_downlink(buf, _id, PRIM_WRITE, _appid[_id], FIELD_WRITE_FLASH);

        case WRITE_SETTLE:
            // let the servo save settings, then read the value back
            if (elapsed(now) >= settle_time) {
                _state = READ_REQUEST;
                _retry = 0;
                return downlink(now, buf);
            }
            break;
        }
        return 0;
    }

protected:
    // device is found by scan
    // application ID is zero until the device sends telemetry,
    // then the device is reported again
    virtual void fbus_found(uint8_t id, uint16_t appid) = 0;
    virtual void fbus_scan_done(uint8_t cnt) = 0;

    // setting is read from the servo, idx is settings table index
    virtual void fbus_setting(uint8_t id, size_t idx, int32_t value) = 0;

    // read or write service is finished
    virtual void fbus_done(uint8_t id, result_e result) = 0;

private:
    // timing [us]
    static constexpr uint32_t scan_time{5000000};
    static constexpr uint32_t find_time{2000000};
    static constexpr uint32_t read_time{300000};
    static constexpr uint32_t settle_time{300000};
    static constexpr uint8_t read_retries{2};

    enum state_e : uint8_t {
        IDLE,
        SCAN,
        FIND,
        READ_REQUEST,
        READ_WAIT,
        WRITE_VALUE,
        WRITE_PAIR,
        WRITE_PRIME,
        WRITE_FLASH,
        WRITE_SETTLE,
    };
    state_e _state{IDLE};

    uint16_t _appid[phy_id_max + 1]{}; // application IDs of devices seen on the bus
    uint32_t _present{};               // devices replied to polls, bit per physical ID

    uint32_t _t0{};
    uint8_t _scan_id{};
    uint8_t _found{};

    uint8_t _id{};      // servo physical ID
    size_t _idx{};      // settings table index
    bool _write{};      // write service
    uint16_t _wvalue{}; // register value to write
    uint8_t _retry{};

    // time since the state was entered [us], timer wraps are handled
    // timestamps of calls may be slightly out of order
    inline uint32_t elapsed(uint32_t now) const
    {
        const int32_t dt = (int32_t) (now - _t0);
        return dt > 0 ? (uint32_t) dt : 0;
    }

    // reply is received from the device
    void present(uint8_t id, uint16_t appid)
    {
        const uint32_t mask = 1u << id;
        const bool seen = _present & mask;
        _present |= mask;

        if (_state != SCAN)
            return;
        if (!seen) {
            _found++;
            fbus_found(id, appid);
        } else if (appid && !_appid[id]) {
            fbus_found(id, appid);
        }
    }

    void find(uint32_t now)
    {
        _present &= ~(1u << _id);
        _t0 = now;
        _state = FIND;
    }

    void read_done(uint32_t now, bool ok, uint16_t raw)
    {
        (void) now;
        const uint8_t field = settings[_idx].field;

        if (_write) {
            // value is read back after write
            _state = IDLE;
            if (!ok) {
                fbus_done(_id, NO_REPLY);
            } else if (setting_value(field, raw) != setting_value(field, _wvalue)) {
                fbus_setting(_id, _idx, setting_value(field, raw));
                fbus_done(_id, MISMATCH);
            } else {
                fbus_setting(_id, _idx, setting_value(field, raw));
                fbus_done(_id, DONE);
            }
            return;
        }

        // read all settings
        if (ok) {
            fbus_setting(_id, _idx, setting_value(field, raw));
        } else if (_idx == 0) {
            // servo does not answer to requests
            _state = IDLE;
            fbus_done(_id, NO_REPLY);
            return;
        }
        _idx++;
        if (_idx >= settings_cnt) {
            _state = IDLE;
            fbus_done(_id, DONE);
            return;
        }
        _state = READ_REQUEST;
        _retry = 0;
    }
};

} // namespace fbus
