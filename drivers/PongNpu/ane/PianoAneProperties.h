// SPDX-License-Identifier: BSD-2-Clause-Patent
//
// The properties PianoAne presents, as data (docs/drivers/ane.md section 4):
//   - kDeviceProperties: the DeviceProperties dictionary of both services (ANEDriver, H11ANEIn), each key under its
//     ANEDeviceProperty name and its unprefixed alias. Two rows follow SetReady (board type, architecture string).
//   - kPublishRows: the registry properties that follow the helper (2.4): which node, key, type, bytes and policy.
//     A row is published at helper ready and removed at helper exit ONLY IF the kext added it; a property already
//     present on the node is never overwritten or removed (its row reads preexisting=yes).
// Adding or changing a property is a change of these tables only.
#ifndef PIANO_ANE_PROPERTIES_H
#define PIANO_ANE_PROPERTIES_H

#include <stddef.h>
#include <stdint.h>

namespace pianoane {

constexpr uint32_t kBoardType = 0xd0;            // h16 (lane plan section 7.2 item 4)
constexpr const char kArchitecture[] = "h16";

enum class PropType : uint8_t { Number, String, Boolean, Data };
enum class Follows : uint8_t { Fixed, BoardType, Architecture };

struct DeviceProperty {
    const char *full;
    const char *alias;
    PropType type;
    uint64_t number;          // Number (64-bit) and Boolean (0 / 1)
    const char *string;       // String
    Follows follows;          // BoardType / Architecture: SetReady's values while ready, the fixed value otherwise
};

#define PIANO_ANE_KEY(key) "ANEDeviceProperty" #key, #key
// The proof kext's values (REPORT-admission-live-1222 section 4) with the lane owner's decisions of 2026-12-22
// (ADDENDUM-ane-transport-publish-1222.md rows 3 and 4): 16 cores (what an h16-class engine reports through Core ML),
// bonded mode as the number 0 (the type the reference publishes).
constexpr DeviceProperty kDeviceProperties[] = {
    {PIANO_ANE_KEY(NumANEs), PropType::Number, 1, nullptr, Follows::Fixed},
    {PIANO_ANE_KEY(NumANECores), PropType::Number, 16, nullptr, Follows::Fixed},
    {PIANO_ANE_KEY(ANEHWBoardType), PropType::Number, kBoardType, nullptr, Follows::BoardType},
    {PIANO_ANE_KEY(ANEHWBoardSubType), PropType::Number, 0, nullptr, Follows::Fixed},
    {PIANO_ANE_KEY(ANECPUSubType), PropType::Number, 0, nullptr, Follows::Fixed},
    {PIANO_ANE_KEY(TypeANEArchitectureTypeStr), PropType::String, 0, kArchitecture, Follows::Architecture},
    {PIANO_ANE_KEY(IsInternalBuild), PropType::Boolean, 0, nullptr, Follows::Fixed},
    {PIANO_ANE_KEY(BondedModeSupported), PropType::Number, 0, nullptr, Follows::Fixed},
    {PIANO_ANE_KEY(ANEVersion), PropType::Number, 16, nullptr, Follows::Fixed},
    {PIANO_ANE_KEY(ANEMinorVersion), PropType::Number, 0, nullptr, Follows::Fixed},
};
#undef PIANO_ANE_KEY

constexpr unsigned kDevicePropertyRows = sizeof(kDeviceProperties) / sizeof(kDeviceProperties[0]);
constexpr unsigned kPropertyCount = 2 * kDevicePropertyRows;

// The value a DeviceProperties row takes: SetReady's board type / architecture while ready, else the fixed value.
struct PropertyValue {
    PropType type;
    uint64_t number;
    const char *string;
};

constexpr PropertyValue propertyValue(const DeviceProperty &row, bool ready, uint32_t boardType, const char *arch)
{
    if (ready && row.follows == Follows::BoardType) return {row.type, boardType, nullptr};
    if (ready && row.follows == Follows::Architecture) return {row.type, 0, arch};
    return {row.type, row.number, row.string};
}

// Every DeviceProperties row, both key spellings: number(keys, value), string(keys, value), boolean(keys, value).
struct PropertyKeys {
    const char *full;
    const char *alias;
};

template <typename Number, typename String, typename Boolean>
bool populateDeviceProperties(Number number, String string, Boolean boolean, bool ready = false,
                              uint32_t boardType = kBoardType, const char *arch = kArchitecture)
{
    for (const DeviceProperty &row : kDeviceProperties) {
        const PropertyValue value = propertyValue(row, ready, boardType, arch);
        const PropertyKeys keys{row.full, row.alias};
        bool ok = false;
        switch (value.type) {
            case PropType::Number: ok = number(keys, value.number); break;
            case PropType::String: ok = string(keys, value.string); break;
            case PropType::Boolean: ok = boolean(keys, value.number != 0); break;
            case PropType::Data: ok = false; break;
        }
        if (!ok) return false;
    }
    return true;
}

// ---- registry rows that follow the helper (2.4, ADDENDUM-ane-transport-publish-1222.md) ----

enum class Node : uint8_t {
    Root,       // the IODeviceTree root ("/", the IOPlatformExpertDevice): MobileGestalt's HardwarePlatform source
    AneEntry,   // /arm-io/ane0 in IODeviceTree: a runtime entry the kext creates (or one the device tree already has)
};
enum class Policy : uint8_t { WithHelper, Always, Never };
enum class Value : uint8_t { Fixed, AneType };

struct PublishRow {
    Node node;
    const char *key;
    PropType type;            // Data: the bytes as given (DT convention)
    Value value;              // Fixed: bytes, zero-padded to size; AneType: SetReady's type, 4 bytes little-endian
    const char *bytes;
    uint32_t size;
    Policy policy;
};

// Publish order = table order; removal = reverse order. platform-name comes first: the speech framework asks for the
// platform string only after it saw the neural engine and does not check the answer for NULL, so no client may ever
// see ane-type without platform-name. t6050 agrees with the chip id the tablet already publishes (/chosen chip-id
// 0x6050), 32 bytes NUL-padded as a real chip-id-0x6050 machine publishes it.
constexpr uint32_t kPlatformNameBytes = 32;
constexpr PublishRow kPublishRows[] = {
    {Node::Root, "platform-name", PropType::Data, Value::Fixed, "t6050", kPlatformNameBytes, Policy::WithHelper},
    {Node::AneEntry, "name", PropType::Data, Value::Fixed, "ane0", 5, Policy::WithHelper},
    {Node::AneEntry, "device_type", PropType::Data, Value::Fixed, "ane", 4, Policy::WithHelper},
    {Node::AneEntry, "ane-type", PropType::Data, Value::AneType, nullptr, 4, Policy::WithHelper},
};
constexpr unsigned kPublishRowCount = sizeof(kPublishRows) / sizeof(kPublishRows[0]);
constexpr uint32_t kPublishMaxBytes = 32;
static_assert(kPublishRowCount <= 32, "PublishState keeps one bit per row");

constexpr bool rowsValid()
{
    for (const PublishRow &row : kPublishRows) {
        if (row.size == 0 || row.size > kPublishMaxBytes || (row.value == Value::AneType && row.size != 4)) return false;
    }
    return true;
}
static_assert(rowsValid(), "every publish row fits kPublishMaxBytes; ane-type rows are 4 bytes");

constexpr const char *nodeName(Node node) { return node == Node::Root ? "root" : "arm-io/ane0"; }
constexpr const char *policyName(Policy policy)
{
    return policy == Policy::WithHelper ? "with_helper" : policy == Policy::Always ? "always" : "never";
}

// A row's bytes into out (row.size bytes): Fixed text zero-padded; AneType little-endian, any value as given.
inline void rowBytes(const PublishRow &row, uint32_t aneType, uint8_t *out)
{
    for (uint32_t i = 0; i < row.size; ++i) out[i] = 0;
    if (row.value == Value::AneType) {
        for (unsigned i = 0; i < 4; ++i) out[i] = static_cast<uint8_t>(aneType >> (8 * i));
        return;
    }
    for (uint32_t i = 0; i < row.size && row.bytes && row.bytes[i]; ++i) out[i] = static_cast<uint8_t>(row.bytes[i]);
}

constexpr bool rowWanted(Policy policy, bool ready)
{
    return policy == Policy::Always || (policy == Policy::WithHelper && ready);
}

// Which rows the kext published and which it found already present (one bit per row).
struct PublishState {
    uint32_t published;
    uint32_t preexisting;
    bool entryOwned;          // the kext created /arm-io/ane0 (released when its rows go)
    bool entryAttached;
};

enum class RowEvent : uint8_t { Published, Kept, Removed, Failed };

// Brings the registry to the rows (policy, ready) wants. Removal first, in reverse table order (an entry the kext
// created is detached as a whole at its last row, so all its rows vanish together); then publishing in table order (a
// created entry gets its rows while detached and is attached after its last row, so they appear together). A row
// whose key is present but which the kext did not publish is never written or removed (preexisting). A failure stops
// the publish pass, so no later row appears without the earlier ones. Idempotent.
//
// Registry: present(node, key), hasEntry(), createEntry(), attachEntry(), detachEntry(), set(node, key, bytes, size),
// remove(node, key), event(row index, RowEvent).
template <class Registry>
bool applyPublish(PublishState &state, bool ready, uint32_t aneType, Registry &reg)
{
    unsigned lastEntryRow = kPublishRowCount;
    bool entryWanted = false;
    for (unsigned i = 0; i < kPublishRowCount; ++i) {
        if (kPublishRows[i].node != Node::AneEntry) continue;
        lastEntryRow = i;
        entryWanted |= rowWanted(kPublishRows[i].policy, ready);
    }
    for (unsigned i = kPublishRowCount; i-- > 0;) {
        const PublishRow &row = kPublishRows[i];
        const uint32_t bit = 1u << i;
        if (row.node == Node::AneEntry && state.entryOwned && !entryWanted) {
            // The first entry row met in reverse order: the whole created entry goes (detached and released).
            reg.detachEntry();
            for (unsigned j = kPublishRowCount; j-- > 0;) {
                if (kPublishRows[j].node != Node::AneEntry || !(state.published & (1u << j))) continue;
                state.published &= ~(1u << j);
                reg.event(j, RowEvent::Removed);
            }
            state.entryOwned = state.entryAttached = false;
            continue;
        }
        if (!(state.published & bit) || rowWanted(row.policy, ready)) continue;
        reg.remove(row.node, row.key);
        state.published &= ~bit;
        reg.event(i, RowEvent::Removed);
    }
    for (unsigned i = 0; i < kPublishRowCount; ++i) {
        const PublishRow &row = kPublishRows[i];
        const uint32_t bit = 1u << i;
        if (!rowWanted(row.policy, ready)) continue;
        if (!(state.published & bit)) {
            if (row.node == Node::AneEntry && !state.entryOwned && !reg.hasEntry()) {
                if (!reg.createEntry()) {
                    reg.event(i, RowEvent::Failed);
                    return false;
                }
                state.entryOwned = true;
            }
            if (reg.present(row.node, row.key)) {
                if (!(state.preexisting & bit)) reg.event(i, RowEvent::Kept);
                state.preexisting |= bit;
            } else {
                uint8_t bytes[kPublishMaxBytes];
                rowBytes(row, aneType, bytes);
                if (!reg.set(row.node, row.key, bytes, row.size)) {
                    reg.event(i, RowEvent::Failed);
                    return false;
                }
                state.published |= bit;
                state.preexisting &= ~bit;
                reg.event(i, RowEvent::Published);
            }
        }
        if (i == lastEntryRow && state.entryOwned && !state.entryAttached) {
            if (!reg.attachEntry()) {
                reg.event(i, RowEvent::Failed);
                return false;
            }
            state.entryAttached = true;
        }
    }
    return true;
}

} // namespace pianoane
#endif
