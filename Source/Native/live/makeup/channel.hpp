#pragma once

#include "protocol.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>

#include <cstdio>
#include <cwchar>
#include <iterator>
#include <optional>

namespace live {

inline uint64_t newSession() {
    uint64_t value{};
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&value), sizeof value,
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
        return 0;
    return value;
}

inline void store(int32_t& location, int32_t value) {
    InterlockedExchange(reinterpret_cast<volatile LONG*>(&location), value);
}
inline void store(uint64_t& location, uint64_t value) {
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&location), static_cast<LONG64>(value));
}

class Channel {
    Wire* wire_{};
    HANDLE mapping_{};
    uint64_t session_{};
    Command accepted_{};

    Command request() const {
        return {static_cast<Op>(wire_->operation), wire_->nonce, wire_->requestSession,
                wire_->requestTarget, wire_->expires, wire_->item, wire_->layers};
    }

public:
    ~Channel() { close(); }
    bool open() {
        if (session_) return true;
        wchar_t name[64]{};
        const DWORD pid = GetCurrentProcessId();
        const uint64_t session = newSession();
        if (!session) return false;
        if (wire_) {
            session_ = session;
            store(wire_->session, session_);
            return true;
        }
        std::swprintf(name, std::size(name), L"Local\\NuanNuanLiveMakeupV2_%lu", static_cast<unsigned long>(pid));
        mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Wire), name);
        if (!mapping_ || GetLastError() == ERROR_ALREADY_EXISTS) {
            close();
            return false;
        }
        wire_ = static_cast<Wire*>(MapViewOfFile(mapping_, FILE_MAP_WRITE, 0, 0, sizeof(Wire)));
        if (!wire_) {
            close();
            return false;
        }
        wire_->pid = pid;
        wire_->version = Version;
        session_ = session;
        store(wire_->session, session_);
        status(0, 0, false, GetTickCount64());
        store(reinterpret_cast<int32_t&>(wire_->magic), static_cast<int32_t>(Magic));
        return true;
    }

    // A workbench may still hold its view. Reuse the mapping with a new
    // generation on the next authorized callback, never trust its writable ID.
    void suspend() {
        session_ = 0;
        if (!wire_) return;
        status(0, 0, false, 0, Reason::Runtime);
        store(wire_->session, 0);
        if (auto pending = take()) answer(*pending, Result::NotReady);
    }

    void close() {
        suspend();
        if (wire_) {
            UnmapViewOfFile(wire_);
            wire_ = nullptr;
        }
        if (mapping_) {
            CloseHandle(mapping_);
            mapping_ = nullptr;
        }
    }

    uint64_t session() const { return session_; }

    // Only an active sender owns the workbench mutex. An abandoned request
    // must not resume just because another idle connection kept a handle open.
    bool client(bool sending) const {
        wchar_t name[64]{};
        std::swprintf(name, std::size(name), L"Local\\NuanNuanLiveMakeupV2Writer_%lu",
                      static_cast<unsigned long>(GetCurrentProcessId()));
        const auto handle = OpenMutexW(SYNCHRONIZE | (sending ? MUTEX_MODIFY_STATE : 0), FALSE, name);
        if (!handle) return false;
        bool active = true;
        if (sending) {
            const auto state = WaitForSingleObject(handle, 0);
            if (state == WAIT_OBJECT_0 || state == WAIT_ABANDONED) ReleaseMutex(handle);
            active = state == WAIT_TIMEOUT &&
                     InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(&wire_->state),0,0) ==
                         static_cast<LONG>(State::Accepted) &&
                     wire_->magic == Magic && wire_->version == Version && wire_->pid == GetCurrentProcessId() &&
                     wire_->session == session_ && request() == accepted_;
        }
        CloseHandle(handle);
        return active;
    }

    void status(int32_t ready, uint64_t target, bool canRestore, uint64_t now, Reason reason = Reason::Ready) {
        store(wire_->target, target);
        store(wire_->canRestore, canRestore ? 1 : 0);
        store(wire_->reserved, static_cast<int32_t>(reason));
        store(wire_->ready, ready);
        store(wire_->heartbeat, now);
    }

    std::optional<Command> take() {
        const auto submitted = static_cast<LONG>(State::Submitted);
        if (InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(&wire_->state),
                static_cast<LONG>(State::Accepted), submitted) != submitted)
            return {};
        accepted_ = request();
        return accepted_;
    }

    void answer(const Command& command, Result result) {
        wire_->result = static_cast<int32_t>(result);
        wire_->responseNonce = command.nonce;
        wire_->responseTarget = command.target;
        wire_->responseSession = command.session;
        wire_->responseItem = command.item;
        wire_->responseOperation = static_cast<uint32_t>(command.operation);
        wire_->responseLayers = command.layers;
        store(wire_->state, static_cast<int32_t>(State::Response));
    }
};

} // namespace live
