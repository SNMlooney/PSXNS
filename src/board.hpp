// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "timer.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>

namespace psxns {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
struct Fault : std::runtime_error { using std::runtime_error::runtime_error; };

struct Serial {
    std::string output;
    unsigned polls = 0;
    unsigned busy = 0;
    bool stuck = false;

    u32 status() {
        ++polls;
        return (stuck || busy) ? 0 : 0x60;
    }
    void send(u8 b) {
        if (busy || stuck) throw Fault("TX while busy");
        output.push_back(static_cast<char>(b));
        busy = 7; // Synthetic latency, measured in virtual ticks.
    }
};

class Board {
    std::array<u8,4096> rom{}, ram{};
    std::array<u32,3072> tables{};
    u64 base;
    static bool fits(u64 addr, u64 base, unsigned width) {
        return addr >= base && addr - base <= 4096 - width;
    }
    static void validate(u64 addr, unsigned width) {
        if (width != 1 && width != 4) throw Fault("unsupported width");
        if (addr % width) throw Fault("unaligned access");
    }
public:
    static constexpr u64 entry = 0x80000000, scratch = entry + 4096, uart = 0x70006000;
    static constexpr u64 low_entry = 0x40000000;
    static constexpr u64 timer_base = 0x70001000;
    Serial serial;
    Timer timer;
    u64 ticks = 0;
    void advance(u32 delta) {
        ticks += delta;
        timer.advance(delta);
        serial.busy = delta >= serial.busy ? 0 : serial.busy - delta;
    }
    explicit Board(std::span<const u8> code, u64 start = entry) : base(start) {
        if (base != entry && base != low_entry) throw Fault("invalid memory layout");
        if (code.empty() || code.size() > rom.size()) throw Fault("invalid image size");
        std::copy(code.begin(), code.end(), rom.begin());
    }
    u64 start() const { return base; }
    u64 data() const { return base + 4096; }
    u64 table_base() const { return base + 0x4000; }
    u64 descriptor(u64 addr) const {
        // Walk only physical table RAM. A bad root must never read a device.
        if (addr % 8 || addr < table_base() || addr - table_base() >= tables.size()*sizeof(u32))
            throw Fault("invalid table address");
        const auto i = (addr - table_base())/4;
        return tables[i] | (u64(tables[i+1]) << 32);
    }
    u32 read(u64 addr, unsigned width, bool fetch = false) {
        validate(addr, width);
        if (fetch && (width != 4 || !fits(addr, base, width)))
            throw Fault("execute outside code page");
        if (width == 4 && addr == timer_base) return timer.remaining();
        if (width == 4 && addr == timer_base + 4) return timer.pending();
        if (width == 4 && addr == timer_base + 8) return u32(ticks);
        if (addr == uart + 20 && width == 4) return serial.status();
        if (width == 4 && addr >= table_base() && addr-table_base() < tables.size()*sizeof(u32))
            return tables[(addr-table_base())/4];
        const u8* p;
        if (fits(addr, base, width)) p = rom.data() + (addr - base);
        else if (fits(addr, data(), width)) p = ram.data() + (addr - data());
        else throw Fault("unmapped read");
        u32 value = 0;
        for (unsigned i = 0; i < width; ++i) value |= u32(p[i]) << (8*i);
        return value;
    }
    void write(u64 addr, unsigned width, u32 value) {
        validate(addr, width);
        if (width == 4 && addr == timer_base) return timer.arm(value);
        if (width == 4 && addr == timer_base + 4) {
            if (value & 1) timer.acknowledge();
            return;
        }
        if (addr == uart && width == 1) return serial.send(u8(value));
        if (width == 4 && addr >= table_base() && addr-table_base() < tables.size()*sizeof(u32)) {
            tables[(addr-table_base())/4] = value;
            return;
        }
        if (!fits(addr, data(), width)) throw Fault("invalid write");
        for (unsigned i = 0; i < width; ++i) ram[addr - data() + i] = u8(value >> (8*i));
    }
};
}
