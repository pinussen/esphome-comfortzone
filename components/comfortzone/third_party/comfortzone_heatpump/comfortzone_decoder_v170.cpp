#include "comfortzone_decoder.h"
#if HP_PROTOCOL == HP_PROTOCOL_1_7
#include "comfortzone_registers_v170.h"
#endif
#include "comfortzone_tools.h"
#include <cstring>

namespace {
// Every field must be wholly contained in THIS reply. No stale fragment cache.
struct Range {
    const byte *data;
    uint32_t start, size;
    bool decoded = false;
    const byte *at(uint32_t address, uint32_t count) {
        if (address < start || count > size || address - start > size - count) return nullptr;
        decoded = true;
        return data + address - start;
    }
};
}

bool czdec::decode_v170_ranges(comfortzone_heatpump *hp, CZ_PACKET_HEADER *frame) {
#if HP_PROTOCOL == HP_PROTOCOL_1_7
    using namespace cz_registers;
    if (frame->cmd != 'r' || frame->packet_size < sizeof(CZ_PACKET_HEADER)+1 ||
        std::memcmp(frame->reg_num, prefix_v170, sizeof(prefix_v170)) != 0) return false;
    Range r{reinterpret_cast<const byte *>(frame)+sizeof(CZ_PACKET_HEADER),
            static_cast<uint32_t>(frame->reg_num[7] | (frame->reg_num[8]<<8)),
            static_cast<uint32_t>(frame->packet_size-sizeof(CZ_PACKET_HEADER)-1)};
    if (r.start + r.size > 0x10000) return false;
    if (frame->reg_num[6] == 3)
        return hp->events_170_.read(r.start, r.data, r.size, frame->destination,
                                     static_cast<uint32_t>(millis()));
    auto &s = hp->comfortzone_status;
    bool got_flow = false, got_correction = false;
    for (const auto &field : fields_v170) {
        if (field.bank != frame->reg_num[6]) continue;
        if (const auto p = r.at(field.address, field.width)) {
            uint32_t raw = 0;
            for (unsigned i = 0; i < field.width; ++i)
                raw |= static_cast<uint32_t>(p[i]) << (8 * i);
            int64_t value = raw;
            if (field.is_signed && (raw & (uint32_t{1} << (8 * field.width - 1))))
                value -= int64_t{1} << (8 * field.width);
            // A recognized but invalid value still counts as a handled field.
            // Preserve sentinels/raw units for existing status subscribers.
            if (value >= field.minimum && value <= field.maximum) {
                field.publish(s, value);
                if (field.address == 0x1f3) got_flow = true;
                if (field.address == 0x1f9) got_correction = true;
            }
        }
    }
    if (frame->reg_num[6] == 0) {
        const auto now = static_cast<uint32_t>(millis());
        static constexpr uint16_t settings[] = {0x33a, 0x33c, 0x3e8};
        for (auto address : settings)
            if (const auto p = r.at(address, 2))
                hp->operating_170_.circuit_setting(address, get_uint16(p), now);
        if (const auto flags = r.at(0x0e, 2)) {
            s.hot_water_priority_setting = get_uint16(flags) & 3;
            hp->priority_read_time_ = static_cast<uint32_t>(millis());
        }
    }
    if (frame->reg_num[6] == 1) {
        const auto now = static_cast<uint32_t>(millis());
        // Panel-confirmed OFF/ON/OFF, 2026-11-14. Decode the actual flag word,
        // including short readbacks; do not infer requests from compressor state.
        const auto fireplace_flags = r.at(0x13, 2);
        if (fireplace_flags) {
            s.fireplace_mode_enabled = (get_uint16(fireplace_flags) & 0x0400) != 0;
            hp->fireplace_read_time_ = now;
        }
        if (const auto flags = r.at(0x17, 2)) {
            s.extra_hot_water_setting = (get_uint16(flags) & 1) != 0;
            hp->extra_water_read_time_ = now;
        }
        if (const auto status = r.at(0x17, 5))
            hp->operating_170_.status(status, now, r.at(0x13, 4), r.at(0x38, 10));
        if (const auto outputs = r.at(0x145, 2)) hp->operating_170_.outputs(get_uint16(outputs), now);
        // Both must have passed the schema bounds in this exact reply.
        if (got_flow && got_correction)
            s.flow_before_room_correction = s.calculated_flow_set - s.flow_room_correction;
        // One contiguous snapshot must cover frequency and every power field;
        // do not combine a partial reply with previously cached scalar values.
        if (const auto power = r.at(0x2e9, 0x323-0x2e9)) {
            const auto command = r.at(0x2c9, 2);
            const auto run = r.at(0x32f, 2);
            const auto melt = r.at(0x339, 4);
            hp->operating_170_.power(get_uint16(power), get_uint16(power+0x313-0x2e9),
                get_uint16(power+0x315-0x2e9), get_uint16(power+0x319-0x2e9),
                get_uint16(power+0x321-0x2e9), now,
                command ? get_uint16(command) : ComfortzoneOperating170::NO_COMMAND,
                run ? get_uint16(run) : ComfortzoneOperating170::NO_COMMAND,
                melt ? get_uint16(melt) : ComfortzoneOperating170::NO_COMMAND,
                melt ? get_uint16(melt+2) : ComfortzoneOperating170::NO_COMMAND);
        }
        // Both the short six-byte clock and larger temperature snapshots.
        if (auto p=r.at(4,6)) {
            if (ComfortzoneEvents170::valid_clock(p)) {
                ++hp->clock_read_sequence_; hp->clock_read_time_ = now;
                s.hour=p[0]; s.minute=p[1]; s.second=p[2]; s.day=p[3]; s.month=p[4]; s.year=2000+p[5];
                if (auto weekday=r.at(10,1)) { if (*weekday>=1 && *weekday<=7) s.day_of_week=*weekday; }
            }
        }
        // Raw masks retain all bits; do not invent names for undocumented alarms.
        if (r.at(0x1f,10)) {
            const auto active = static_cast<uint16_t>(s.pending_alarm_mask) &
                                ~static_cast<uint16_t>(s.acknowledged_alarm_mask);
            s.filter_alarm = (active & 2) != 0;
            s.general_alarm = (active & ~2) != 0;
        }
        if (r.at(0x315,2)) s.additional_power_enabled = s.heatpump_current_add_power > 0;

    }
    return r.decoded;
#else
    return false;
#endif
}
