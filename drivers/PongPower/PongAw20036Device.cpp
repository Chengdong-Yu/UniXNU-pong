// SPDX-License-Identifier: BSD-2-Clause-Patent
// Board-level Nothing Phone (2) (pong, SM8475) AW20036 LED hardware backend.
// Owns QUP0 SE5 (0x994000, shared via pong_qup5_lock), GCC clock votes, TLMM
// pads (GPIO 44 HWEN, 60 INTN, 206 SCL, 207 SDA), GeniI2c transactions to 0x3a,
// wake sequencing (SLPCR=0 + 1 ms before SRAM), and always-paired Page 4
// DIM/FADE writes with control-register self-healing.
//
// Strictly board-only: exposes LedBacklightBoardOps without OS service coupling.
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include "GeniI2c.h"
#include "PongAw20036.h"
#include "PongAw20036Device.h"
#include "PongPlatformResources.h"

namespace {
constexpr uint64_t kGccBase  = 0x00100000ull;
constexpr uint64_t kTlmmBase = 0x0f100000ull;
constexpr uint64_t kQup5Base = 0x00994000ull;
constexpr uint32_t kGpioHwen = 44u;
constexpr uint32_t kGpioIntn = 60u;
constexpr uint32_t kGpioScl  = 206u;
constexpr uint32_t kGpioSda  = 207u;
constexpr uint32_t kHwenCfg  = (3u << 6) | (1u << 9);  // 8mA drive, output enable

struct MmioWindow {
    IOMemoryMap *map = nullptr;
    volatile uint8_t *base = nullptr;
    bool open(uint64_t pa, size_t bytes) {
        if (base) return true;
        IODeviceMemory *m = IODeviceMemory::withRange(pa, bytes);
        map = m ? m->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
        if (m) m->release();
        base = map ? reinterpret_cast<volatile uint8_t *>(map->getVirtualAddress()) : nullptr;
        return base != nullptr;
    }
    unsigned read(unsigned off) const {
        unsigned n = *reinterpret_cast<volatile uint32_t *>(base + off);
        __asm__ volatile("dmb oshld" ::: "memory");
        return n;
    }
    void write(unsigned off, unsigned n) const {
        *reinterpret_cast<volatile uint32_t *>(base + off) = n;
        __asm__ volatile("dsb oshst" ::: "memory");
    }
    void close() {
        if (map) map->release();
        map = nullptr;
        base = nullptr;
    }
};

struct Qup5Guard {
    bool locked;
    Qup5Guard() : locked(pong_qup5_lock()) {}
    ~Qup5Guard() { if (locked) pong_qup5_unlock(); }
};

struct Aw20036State {
    MmioWindow gcc = {};
    MmioWindow tlmm = {};
    MmioWindow engine = {};
    GeniI2c bus = {};
    bool hwSleeping = true;
    uint32_t updates = 0;

    void pad(unsigned n, unsigned config, int output) {
        const unsigned at = n * 0x1000u, old = tlmm.read(at);
        config = (old & ~0x3ffu) | (config & 0x3ffu);
        if (old & (1u << 11)) config |= 1u << 12;
        if (output >= 0) tlmm.write(at + 4u, output ? 2u : 0u);
        tlmm.write(at, config);
        if (output >= 0) tlmm.write(at + 4u, output ? 2u : 0u);
    }

    void snapshotError(LedBacklightStatus *out) const {
        if (!out) return;
        out->error_code = bus.error;
        out->error_status = bus.error_status;
        out->updates = updates;
    }

    bool transfer(unsigned reg, unsigned value, bool reading = false) {
        int result = reading ? geni_i2c_start_read(&bus, uint8_t(reg))
                             : geni_i2c_start_write(&bus, uint8_t(reg), uint8_t(value));
        if (result) return false;
        for (unsigned phase = 0; phase < 3u; ++phase) {
            for (unsigned n = 0; n < 500u; ++n) {
                result = geni_i2c_poll(&bus);
                if (result == GeniDone) return true;
                if (result == GeniFailed) return false;
                IODelay(20);
            }
            if (geni_i2c_timeout(&bus) != GeniPending) break;
        }
        return false;
    }

    bool prepareQup5Locked() {
        if (!gcc.open(kGccBase, 0xa0000u) ||
            !tlmm.open(kTlmmBase, 0xd0000u) ||
            !engine.open(kQup5Base, 0x4000u)) {
            return false;
        }
        gcc.write(0x62008u, gcc.read(0x62008u) | (1u << 6) | (1u << 7) | (1u << 15));
        static const unsigned kClocks[] = {0x27004u, 0x27008u, 0x27610u};
        for (unsigned at : kClocks) {
            for (unsigned n = 0; n < 100u && (gcc.read(at) & 0x80000000u) && !(gcc.read(at) & 2u); ++n) {
                IOSleep(1);
            }
            if ((gcc.read(at) & 0x80000000u) && !(gcc.read(at) & 2u)) return false;
        }
        if (engine.read(0x40u) & 3u) return false;  // never steal an active transaction
        if (((engine.read(GENI_FW_REVISION) >> 8) & 255u) != GENI_PROTO_I2C) return false;
        unsigned level = 8u;
        for (unsigned i = 0; i < 8u; ++i) {
            unsigned cfg = gcc.read(0x27618u + 0x1cu + 4u * i);
            if (((cfg >> 8) & 7u) == 0u && ((cfg >> 12) & 3u) == 0u && (cfg & 31u) <= 1u) {
                level = i;
                break;
            }
        }
        if (level == 8u) return false;
        pad(kGpioScl, 3u | (1u << 2), -1);
        pad(kGpioSda, 3u | (1u << 2), -1);
        pad(kGpioIntn, 3u | (3u << 6), -1);
        engine.write(0x28u, engine.read(0x28u) | 0x7fu);
        engine.write(0xe30u, engine.read(0xe30u) | 15u);
        engine.write(0x24u, 0x7fu);
        engine.write(0x20u, 1u);
        engine.write(0xe18u, 0u);
        engine.write(0x7cu, level);
        engine.write(GENI_CLK_CFG, 0x21u);
        engine.write(GENI_SCL_COUNTERS, (5u << 20) | (11u << 10) | 22u);
        GeniIo io = {
            [](void *ctx, uint32_t off) { return static_cast<MmioWindow *>(ctx)->read(off); },
            [](void *ctx, uint32_t off, uint32_t n) { static_cast<MmioWindow *>(ctx)->write(off, n); },
            &engine
        };
        unsigned config = 0;
        return !geni_i2c_prepare(&bus, &io, PONG_AW20036_ADDR, &config);
    }

    bool writePairedSram(uint8_t masterFade) {
        bool ok = transfer(kAw20036RegPage, kAw20036PageSram);
        for (unsigned n = 0; ok && n < PONG_AW20036_CHANNELS; ++n) {
            const uint8_t dim = pong_aw20036_dim(n);
            const uint8_t f = pong_aw20036_channel_fade(n, masterFade);
            ok = transfer(n * 2u, dim) && transfer(n * 2u + 1u, f);
        }
        if (ok) ok = transfer(kAw20036RegPage, kAw20036PageCtrl);
        return ok;
    }

    bool readCtrlStatus(LedBacklightStatus *out) {
        unsigned sr = ~0u, gr = ~0u, rr = ~0u;
        bool ok = transfer(kAw20036RegSleep, 0u, true);
        if (ok) sr = bus.data;
        if (ok && transfer(kAw20036RegGlobal, 0u, true)) gr = bus.data;
        if (ok && transfer(kAw20036RegRows, 0u, true)) rr = bus.data;
        if (out) {
            out->sleep_reg = sr;
            out->global_reg = gr;
            out->aux_reg = rr;
        }
        return ok;
    }

    bool init(uint32_t attempt, LedBacklightStatus *out) {
        if (out) *out = {};
        Qup5Guard guard;
        if (!guard.locked || !prepareQup5Locked()) {
            snapshotError(out);
            return false;
        }
        // Pulse AW20036 HWEN (TLMM GPIO 44) once on cold bring-up.
        pad(kGpioHwen, kHwenCfg, 0);
        IOSleep(1);
        pad(kGpioHwen, kHwenCfg, 1);
        IOSleep(3);
        unsigned chip = 0;
        bool ok = transfer(kAw20036RegPage, kAw20036PageCtrl) &&
                  transfer(kAw20036RegChipId, 0u, true);
        chip = ok ? bus.data : 0u;
        if (out) out->chip_id = chip;
        ok = ok && chip == PONG_AW20036_CHIP_ID;
        if (ok) {
            ok = transfer(kAw20036RegReset, 1u);
            IOSleep(3);
            for (const auto &r : kPongAw20036InitRegs) {
                if (!ok) break;
                ok = transfer(r[0], r[1]);
            }
        }
        if (ok) (void)readCtrlStatus(out);
        if (out) {
            out->enable_pin_cfg = tlmm.read(kGpioHwen * 0x1000u);
            out->enable_pin_io = tlmm.read(kGpioHwen * 0x1000u + 4u);
        }
        if (!ok) {
            if (chip == PONG_AW20036_CHIP_ID) {
                (void)transfer(kAw20036RegPage, kAw20036PageCtrl);
                (void)transfer(kAw20036RegSleep, kAw20036SleepBit);
            }
            snapshotError(out);
            IOLog("PongAw20036: init SKIP chip=%#x err=%u irq=%#x (attempt %u)\n",
                  chip, bus.error, bus.error_status, attempt);
            return false;
        }
        hwSleeping = out ? ((out->sleep_reg & kAw20036SleepBit) != 0u) : true;
        snapshotError(out);
        return true;
    }

    bool setLevel(uint8_t fade, LedBacklightStatus *out) {
        if (out) *out = {};
        Qup5Guard guard;
        if (!guard.locked || !prepareQup5Locked()) {
            snapshotError(out);
            return false;
        }
        // Keep HWEN (GPIO 44) driven HIGH (8mA, OE=1, output=2).
        unsigned g44cfg = tlmm.read(kGpioHwen * 0x1000u);
        unsigned g44io = tlmm.read(kGpioHwen * 0x1000u + 4u);
        if ((g44cfg & 0x3ffu) != kHwenCfg || !(g44io & 2u)) {
            pad(kGpioHwen, kHwenCfg, 1);
            IOSleep(3);
            g44cfg = tlmm.read(kGpioHwen * 0x1000u);
            g44io = tlmm.read(kGpioHwen * 0x1000u + 4u);
        }
        if (out) {
            out->enable_pin_cfg = g44cfg;
            out->enable_pin_io = g44io;
        }
        bool ok = transfer(kAw20036RegPage, kAw20036PageCtrl);
        if (fade == 0u) {
            if (ok && !hwSleeping) ok = writePairedSram(0u);
            if (ok) ok = transfer(kAw20036RegSleep, kAw20036SleepBit);
            if (ok) (void)readCtrlStatus(out);
            if (ok) {
                hwSleeping = true;
                updates++;
            }
            snapshotError(out);
            return ok;
        }
        // Read live control state and self-heal if AW20036 reset or glitched.
        LedBacklightStatus pre = {};
        ok = ok && readCtrlStatus(&pre);
        bool reconfigured = false;
        if (ok && !pong_aw20036_ctrl_valid(pre.global_reg, pre.aux_reg)) {
            for (const auto &r : kPongAw20036InitRegs) {
                if (!ok) break;
                ok = transfer(r[0], r[1]);
            }
            reconfigured = true;
        }
        // Wake SLPCR.SLEEP first and wait >= 200 us (1 ms) before SRAM writes.
        if (ok && (reconfigured || hwSleeping || (pre.sleep_reg & kAw20036SleepBit))) {
            ok = transfer(kAw20036RegSleep, 0u);
            IOSleep(1);
            if (ok) ok = transfer(kAw20036RegSleep, 0u, true) && !(bus.data & kAw20036SleepBit);
            if (ok) hwSleeping = false;
        }
        if (ok) ok = writePairedSram(fade);
        if (ok) (void)readCtrlStatus(out);
        if (ok) {
            hwSleeping = out ? ((out->sleep_reg & kAw20036SleepBit) != 0u) : false;
            updates++;
        }
        snapshotError(out);
        return ok;
    }

    void close() {
        engine.close();
        tlmm.close();
        gcc.close();
    }
};

Aw20036State gAw20036;

const LedBacklightInfo kPongAw20036Info = {
    "AW20036",
    "QUP0 SE5 0x994000 addr 0x3a",
    PONG_AW20036_ACTIVE_LEDS,
    PONG_AW20036_DEFAULT_MAX_FADE
};

bool opsInit(uint32_t attempt, LedBacklightStatus *out) { return gAw20036.init(attempt, out); }
bool opsSetLevel(uint8_t level, LedBacklightStatus *out) { return gAw20036.setLevel(level, out); }
void opsClose(void) { gAw20036.close(); }

const LedBacklightBoardOps kPongAw20036Ops = {
    &kPongAw20036Info,
    opsInit,
    opsSetLevel,
    opsClose
};
}  // namespace

extern "C" const LedBacklightBoardOps *pong_aw20036_board_ops(void) {
    return &kPongAw20036Ops;
}
