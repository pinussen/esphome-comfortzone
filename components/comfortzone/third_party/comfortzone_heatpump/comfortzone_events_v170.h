#pragma once

#include <cstdint>
#include <cstring>

// Bank 03 is a circular journal, not an alarm bitmask. Records straddle
// replies. Only feed this assembler verified protocol-170 pump read replies.
class ComfortzoneEvents170 {
public:
    static constexpr unsigned COUNT = 30;
    static constexpr uint32_t MAX_SPAN_MS = 2000;
    static constexpr uint32_t MAX_AGE_MS = 180000;
    static constexpr uint32_t RECHECK_MS = 60000;

    struct Event {
        uint8_t day, month, year, hour, minute, second, kind, code;
        // The year is relative to 2000. All times are pump wall time.
        bool raised() const { return kind == 1; }
        const char *alarm_name() const {
            if (!raised()) return nullptr;
            if (code == 0x01) return "High gas pressure";
            if (code == 0x02) return "Inverter alarm";
            // Confirmed on 2.50. The 1.70 journal and noon countdown
            // agree, but a panel comparison on 1.70 is still pending.
            if (code == 0x12) return "Filter change (probable)";
            return nullptr;
        }
    };

    static bool valid_clock(const uint8_t *p) {
        if (p[0] > 23 || p[1] > 59 || p[2] > 59 || p[4] < 1 || p[4] > 12) return false;
        static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        const unsigned year = 2000 + p[5];
        unsigned limit = days[p[4]-1];
        if (p[4] == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)) ++limit;
        return p[3] >= 1 && p[3] <= limit;
    }

    // History stays readable across a bus outage. Current indications must
    // also check fresh(). An all-empty or malformed table cannot clear a fault.
    unsigned count() const { return count_; }
    const Event *newest(unsigned age = 0) const {
        return age < count_ ? &events_[(next_ + COUNT - 1 - age) % COUNT] : nullptr;
    }
    const Event *last_alarm() const {
        for (unsigned age = 0; age < count_; ++age) {
            const auto *event = newest(age);
            if (event->raised()) return event;
        }
        return nullptr;
    }
    bool fresh(uint32_t now) const {
        return current_ && now - confirmed_at_ <= MAX_AGE_MS;
    }

    bool read(uint16_t address, const uint8_t *data, unsigned size,
              const uint8_t *destination, uint32_t now) {
        // Observed burst: 178 + 178 + (66 or 178). Ignore bytes beyond
        // the journal. Never bridge two polling rounds or two controllers.
        if (address != FIRST && address != MIDDLE && address != LAST) return false;
        const unsigned offset = address - FIRST;
        const unsigned length = address == LAST ? 66 : 178;
        if (size != length && !(address == LAST && size == 178)) {
            expected_ = 0;
            recheck_mask_ = 0;
            return false;
        }
        // Compare before any destination or buffer change. This path can
        // only renew a currently valid, byte-identical published journal.
        recheck(address, data, length, destination, now);
        if (address == FIRST) {
            const bool same_reader = std::memcmp(destination, destination_, 4) == 0;
            candidate_ = candidate_ && same_reader && now - candidate_at_ <= MAX_AGE_MS;
            if (data[0] >= COUNT) {
                expected_ = 0;
                return false;
            }
            if (data[0] != next_) current_ = false;
            std::memcpy(destination_, destination, 4);
            started_ = now;
        } else if (address != expected_ || now - started_ > MAX_SPAN_MS ||
                   std::memcmp(destination, destination_, 4) != 0) {
            expected_ = 0;
            return false;
        }
        // Compare in place before overwriting each fragment. This needs one
        // staging buffer and keeps the published history intact during a read.
        // A lost fragment cannot confirm or refresh a candidate. If the
        // bytes we did receive are unchanged we can keep comparing against
        // the previous complete read, including across lossy polling cycles.
        candidate_ = candidate_ && std::memcmp(raw_ + offset, data, length) == 0;
        std::memcpy(raw_ + offset, data, length);
        expected_ = address == FIRST ? MIDDLE : address == MIDDLE ? LAST : 0;
        if (address != LAST) return true;

        unsigned used = 0;
        for (unsigned i = 0; i < COUNT; ++i) {
            const auto *row = raw_ + 1 + 14 * i;
            if (blank(row)) continue;
            if (used != i || !valid(row)) return false;
            ++used;
        }
        // A partly filled ring has a contiguous prefix and points at the
        // first unused slot. A full ring may wrap back to slot zero.
        if (!used || (used != COUNT && used != raw_[0])) return false;
        // A missing fragment breaks the two-read comparison, but must not
        // invalidate an unchanged, still-fresh indication. Even a complete
        // wrap can replace the newest record without changing the index.
        if (current_ && std::memcmp(raw_ + 1 + 14 * ((raw_[0] + COUNT - 1) % COUNT),
                                   newest(), sizeof(Event)) != 0)
            current_ = false;
        if (candidate_ && now - candidate_at_ <= MAX_AGE_MS) {
            for (unsigned i = 0; i < used; ++i)
                std::memcpy(&events_[i], raw_ + 1 + 14 * i, sizeof(Event));
            next_ = raw_[0];
            count_ = used;
            confirmed_at_ = now;
            current_ = true;
            reference_valid_ = true;
            recheck_mask_ = 0;
        }
        candidate_ = true;
        candidate_at_ = now;
        return true;
    }

private:
    static constexpr uint16_t FIRST = 0x0d15, MIDDLE = FIRST + 178, LAST = MIDDLE + 178;
    static_assert(sizeof(Event) == 8, "Unexpected event padding");
    // Missing replies often occur in different polling rounds. To keep an
    // unchanged log current we require all 422 bytes against an existing
    // confirmed image and re-read the header after both other slices.
    // This never assembles new records, repairs a candidate or revives an
    // expired log. The first changed byte requires normal reacquisition.
    void recheck(uint16_t address, const uint8_t *data, unsigned length,
                 const uint8_t *destination, uint32_t now) {
        if (!reference_valid_) return;
        if (!fresh(now) || std::memcmp(destination, destination_, 4) != 0 ||
            std::memcmp(raw_ + (address - FIRST), data, length) != 0) {
            reference_valid_ = false;
            recheck_mask_ = 0;
            return;
        }
        if (now - recheck_started_ > RECHECK_MS) recheck_mask_ = 0;
        if (address == FIRST) {
            if (recheck_mask_ == 7) {
                confirmed_at_ = now;
                recheck_mask_ = 0;
            }
            if (!recheck_mask_) {
                recheck_started_ = now;
                recheck_mask_ = 1;
            }
        } else if (recheck_mask_) {
            recheck_mask_ |= address == MIDDLE ? 2 : 4;
        }
    }
    static bool blank(const uint8_t *row) {
        if (row[0] != 0 && row[0] != 0xff) return false;
        for (unsigned i = 1; i < 14; ++i) if (row[i] != row[0]) return false;
        return true;
    }
    static bool valid(const uint8_t *row) {
        const uint8_t clock[] = {row[3], row[4], row[5], row[0], row[1], row[2]};
        return valid_clock(clock);
    }
    uint8_t raw_[1 + 14 * COUNT + 1]{}, destination_[4]{};
    Event events_[COUNT]{};
    uint32_t started_ = 0, candidate_at_ = 0, confirmed_at_ = 0;
    uint32_t recheck_started_ = 0;
    uint16_t expected_ = 0;
    uint8_t next_ = 0, count_ = 0;
    bool candidate_ = false, current_ = false;
    uint8_t recheck_mask_ = 0;
    bool reference_valid_ = false;
};
