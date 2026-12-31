// SPDX-License-Identifier: BSD-2-Clause-Patent
#ifndef PIANO_ANE_ABI_H
#define PIANO_ANE_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace pianoane {

enum class Path : uint32_t { Regular, Direct };

constexpr Path pathForUsage(uint32_t usage)
{
    // ANEDriver::newUserClient routes types 1 and 4 to H11ANEInDirectPathClient.
    return (usage == 1 || usage == 4) ? Path::Direct : Path::Regular;
}

enum CallFlags : uint32_t {
    kAsync = 1u << 0,
    kInputDescriptor = 1u << 1,
    kOutputDescriptor = 1u << 2,
    kDirect = 1u << 3,
    kMatched = 1u << 4,
    kForwarded = 1u << 5,   // handed to the helper (the trace's flags only)
};

struct Call {
    uint64_t structureIn;
    uint64_t structureOut;
    uint32_t scalarIn;
    uint32_t scalarOut;
    uint32_t flags;
    const void *input;
    void *output;
};

enum class Reply : uint8_t { Refuse, Open, Close, Status };

struct Method {
    uint16_t structureIn;
    uint16_t structureOut;
    uint8_t scalarIn;
    uint8_t maxScalarOut;
    Reply reply;
};

constexpr uint16_t kOpenBytes = 0x88;
constexpr uint16_t kStatusBytes = 0x80;
constexpr size_t kInputPrefix = 256;
constexpr uint32_t kUnsupported = 0xe00002c7u;
constexpr uint32_t kSuccess = 0;

constexpr Method kRegularMethods[] = {
    {kOpenBytes, kOpenBytes, 0, 0, Reply::Open}, // DeviceOpen
    {0, 0, 0, 0, Reply::Close},                 // DeviceClose
    {0x20, 0, 0, 0, Reply::Refuse},             // DoProgramCreate
    {0x20, 0, 0, 0, Reply::Refuse},             // PopulateProgramOutput
    {0x38, 0x38, 0, 0, Reply::Refuse},          // ProgramPrepare
    {0x38, 0, 0, 0, Reply::Refuse},             // ProgramUnprepare
    {0x10, 0, 0, 0, Reply::Refuse},             // ProgramDestroy
    {0, kStatusBytes, 0, 0, Reply::Status},    // GetStatus
    {0x20, 0, 0, 0, Reply::Refuse},             // GetProgramOutput
    {0x20, 0, 0, 0, Reply::Refuse},             // DoProgramCreateInstance
    {0x10, 0x18, 0, 0, Reply::Refuse},          // ProgramChainingPrepare
};

constexpr Method kDirectMethods[] = {
    {kOpenBytes, kOpenBytes, 0, 0, Reply::Open}, // DeviceOpen
    {0, 0, 0, 0, Reply::Close},                 // DeviceClose
    {0xc50, 0x40, 1, 0, Reply::Refuse},         // ProgramSendRequest
    {0x28, 0, 0, 0, Reply::Refuse},             // ProgramOutputSetEnqueue
    {0xc20, 0, 0, 0, Reply::Refuse},            // ProgramInputsReady
    {0xc28, 0xc28, 1, 1, Reply::Refuse},        // MemoryMapRequest
    {0xc28, 0, 0, 0, Reply::Refuse},            // MemoryUnMapRequest
    {0x38, 0x18, 0, 0, Reply::Refuse},          // SessionHintRequest
    {0x20, 0, 0, 0, Reply::Refuse},             // ProgramChainingSetActiveProcedure
    {0x208, 0, 0, 1, Reply::Refuse},            // MapMutableWeightsBuffer
    {0, 0, 1, 0, Reply::Refuse},                // UnmapMutableWeightsBuffer
};

inline const Method *matchMethod(Path path, uint32_t selector, const Call &call)
{
    const auto &methods = path == Path::Direct ? kDirectMethods : kRegularMethods;
    if (selector >= sizeof(methods) / sizeof(methods[0])) return nullptr;
    if ((call.flags & kAsync) && (path != Path::Direct || selector != 2)) return nullptr;
    const Method &method = methods[selector];
    return call.structureIn == method.structureIn && call.structureOut == method.structureOut &&
           call.scalarIn == method.scalarIn && call.scalarOut <= method.maxScalarOut ? &method : nullptr;
}

// ---- shared events (docs/drivers/ane.md, REA-ane-shared-events-1223) ----
//
// ProgramSendRequest (direct selector 2) names its shared events by a pointer at kRequestEvents of its 0xc50-byte
// input to ANEServices' ANESharedEvents block (27.3: 0x1808 bytes, freed when the call returns): wait count, signal
// count, then kMaxEvents wait entries and kMaxEvents signal entries of kEventStride bytes each. An entry: the port
// name of an IOSurfaceSharedEvent in the user client's task (u32), its type (u32), its value (u64); a signal entry's
// symbol index and agent mask follow (unused here). The reference driver waits in the kernel until each wait event's
// value is reached (>=) and signals a signal entry with its value: type 0 when the request completes (before the
// client hears it), types 2 and 3 when it is sent and starts; no other type is signalled for such a request.
constexpr uint32_t kProgramSendRequestSelector = 2;    // direct path
constexpr uint32_t kRequestEvents = 0xc30;             // u64: the caller's address of the block, 0 = none
constexpr uint32_t kEventsBytes = 0x1808;
constexpr uint32_t kMaxEvents = 64;                    // per list (the reference refuses more: 0xe00002c2)
constexpr uint32_t kEventsWaitCount = 0;
constexpr uint32_t kEventsSignalCount = 4;
constexpr uint32_t kEventsWaits = 8;
constexpr uint32_t kEventsSignals = 0xc08;
constexpr uint32_t kEventStride = 0x30;
constexpr uint32_t kEventPort = 0;
constexpr uint32_t kEventType = 4;
constexpr uint32_t kEventValue = 8;
constexpr uint32_t kSignalAtEnd = 0;                   // signal types the kext signals, and when
constexpr uint32_t kSignalAtSend = 2;
constexpr uint32_t kSignalAtStart = 3;
static_assert(kEventsWaits + kMaxEvents * kEventStride == kEventsSignals, "the signal entries follow the waits");
static_assert(kEventsSignals + kMaxEvents * kEventStride == kEventsBytes, "the block's size");

struct CallResult {
    uint32_t status;
    uint32_t captured;
    bool matched;
};

// The reply without a helper (the proof kext's behaviour, unchanged): open / close / status answered, every other
// matched method kIOReturnUnsupported. prefix (kInputPrefix bytes) may be null: the reply is the same, nothing is
// captured (the trace row could not be allocated).
inline CallResult recordAndReply(Path path, uint32_t selector, const Call &call, uint8_t *prefix)
{
    const Method *method = matchMethod(path, selector, call);
    if (!method) return {kUnsupported, 0, false};

    // Only the inline, IOKit-marshalled buffer is readable. The caller
    // supplies descriptor lengths for shape matching and keeps payloads opaque.
    const uint32_t capture = method->structureIn < kInputPrefix ? method->structureIn : kInputPrefix;
    const uint32_t copied = call.input && !(call.flags & kInputDescriptor) ? capture : 0;
    if (copied && prefix) memcpy(prefix, call.input, copied);

    uint32_t status = kUnsupported; // Needs live fallback verification.
    switch (method->reply) {
        case Reply::Open:
            if (copied == kOpenBytes && call.output && !(call.flags & kOutputDescriptor)) {
                // ANEServices reads byte 0x1c to select the directory ABI.
                // Direct submit requires it clear. Leave optional base wiring disabled.
                memset(call.output, 0, kOpenBytes);
                static_cast<uint8_t *>(call.output)[0x1c] = path == Path::Regular;
                status = kSuccess;
            }
            break;
        case Reply::Close:
            status = kSuccess;
            break;
        case Reply::Status:
            if (call.output && !(call.flags & kOutputDescriptor)) {
                memset(call.output, 0, kStatusBytes);
                status = kSuccess;
            }
            break;
        case Reply::Refuse:
            break;
    }
    return {status, prefix ? copied : 0, true};
}

// ---- opening (2.2) ----

enum class Service : uint8_t { Driver, In };      // ANEDriver (the load-balancer role), H11ANEIn
enum class ClientClass : uint8_t { Regular, Direct, LoadBalancerDirect };

struct OpenDecision {
    uint32_t status;
    ClientClass clientClass;
};

constexpr uint32_t kInternalError = 0xe00002c9u;

// Measured on a real Mac (mac-open-types-1222.txt, an unentitled tool): ANEDriver (class H1xANELoadBalancer) opened
// types 1 and 4 and refused 0, 2, 3, 5, 6 with kIOReturnUnsupported; H11ANEIn refused every type with it. An entitled
// caller keeps the proof kext's mapping: the reference ANEDriver declines type 6 (kIOReturnInternalError), types 1 and
// 4 open the direct path, the rest the regular one. The client class carries the name the sandbox profiles allow for
// that path (appsandbox-common.sb: H11ANEInDirectPathClient, H1xANELoadBalancerDirectPathClient; aned.sb /
// aneuserd.sb: H11ANEInUserClient).
constexpr OpenDecision openDecision(Service service, uint32_t type, bool entitled)
{
    const bool direct = pathForUsage(type) == Path::Direct;
    if (service == Service::Driver && direct) return {kSuccess, ClientClass::LoadBalancerDirect};
    if (!entitled) return {kUnsupported, ClientClass::Regular};
    if (service == Service::Driver && type == 6) return {kInternalError, ClientClass::Regular};
    return {kSuccess, direct ? ClientClass::Direct : ClientClass::Regular};
}

} // namespace pianoane
#endif
