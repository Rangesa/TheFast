#include "vmm_memory_reader.hpp"

#include "vmm_scatter_batch.hpp"

#include <cstring>
#include <exception>
#include <limits>
#include <vector>

namespace memory
{
    namespace
    {
        constexpr std::uint64_t kSessionGlobalSlotsRva = 0x3110;
        constexpr std::uint64_t kKeyboardBitmapOffset = 0x3690;

        ReadStatus readExactLocked(
            VmmReaderState& state,
            std::uint32_t pid,
            std::uint64_t address,
            void* buffer,
            std::size_t size)
        {
            const auto finish = [&](ReadStatus status) {
                state.metrics.record(size, status);
                return status;
            };
            if (buffer == nullptr)
                return finish(ReadStatus::failure(ReadError::InvalidBuffer, 0,
                    "keyboard source buffer is null"));
            if (size == 0)
                return finish(ReadStatus::failure(ReadError::InvalidSize, 0,
                    "keyboard source read size is zero"));
            if (size > static_cast<std::size_t>((std::numeric_limits<DWORD>::max)()))
                return finish(ReadStatus::failure(ReadError::Overflow, 0,
                    "keyboard source read exceeds DWORD limit"));
            if (!isReadableCandidateAddress(address, size))
            {
                return finish(ReadStatus::failure(ReadError::InvalidAddress, 0,
                    "keyboard source read failed local validation"));
            }

            DWORD bytesRead = 0;
            const BOOL apiOk = VMMDLL_MemReadEx(
                state.session.nativeHandle(),
                pid,
                address,
                static_cast<PBYTE>(buffer),
                static_cast<DWORD>(size),
                &bytesRead,
                toVmmdllFlags(state.defaultPolicy));
            if (bytesRead != size)
            {
                return finish(ReadStatus::failure(
                    bytesRead == 0 ? ReadError::ZeroByteRead : ReadError::PartialRead,
                    bytesRead,
                    "keyboard source pointer-chain read was not complete"));
            }
            if (!apiOk)
            {
                return finish(ReadStatus::failure(ReadError::ApiFailure, bytesRead,
                    "keyboard source VMMDLL_MemReadEx failed"));
            }
            return finish(ReadStatus::success(bytesRead));
        }

        ReadStatus resolveKeyboardSourceLocked(
            VmmReaderState& state,
            std::uint64_t& address)
        {
            SIZE_T pidCount = 0;
            if (!VMMDLL_PidList(state.session.nativeHandle(), nullptr, &pidCount) ||
                pidCount == 0)
            {
                return ReadStatus::failure(ReadError::ApiFailure, 0,
                    "VMMDLL_PidList count query failed");
            }

            std::vector<DWORD> pids(pidCount);
            if (!VMMDLL_PidList(state.session.nativeHandle(), pids.data(), &pidCount))
            {
                return ReadStatus::failure(ReadError::ApiFailure, 0,
                    "VMMDLL_PidList failed");
            }

            DWORD csrssPid = 0;
            std::uint64_t win32kSgdBase = 0;
            char win32kSgdName[] = "win32ksgd.sys";
            char win32kBaseName[] = "win32kbase.sys";
            for (SIZE_T index = 0; index < pidCount; ++index)
            {
                VMMDLL_PROCESS_INFORMATION information{};
                information.magic = VMMDLL_PROCESS_INFORMATION_MAGIC;
                information.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;
                SIZE_T informationSize = sizeof(information);
                if (!VMMDLL_ProcessGetInformation(
                    state.session.nativeHandle(),
                    pids[index],
                    &information,
                    &informationSize))
                {
                    continue;
                }
                if (std::strcmp(information.szName, "csrss.exe") != 0)
                    continue;

                csrssPid = pids[index];
                PVMMDLL_MAP_MODULEENTRY moduleEntry = nullptr;
                if (VMMDLL_Map_GetModuleFromNameU(
                    state.session.nativeHandle(),
                    csrssPid,
                    win32kSgdName,
                    &moduleEntry,
                    toVmmdllFlags(state.defaultPolicy)))
                {
                    if (moduleEntry != nullptr)
                        win32kSgdBase = moduleEntry->vaBase;
                    VMMDLL_MemFree(moduleEntry);
                    if (win32kSgdBase != 0)
                        break;
                }
            }

            // Windows 11 path retained from the previous implementation.  It
            // is a keyboard-source resolver, not a game layout or SDK offset.
            if (win32kSgdBase != 0)
            {
                std::uint64_t globalSlots = 0;
                std::uint64_t keyTable = 0;
                std::uint64_t inKeyTable = 0;
                std::uint64_t globalSlotsAddress = 0;
                if (!tryAddAddress(win32kSgdBase, kSessionGlobalSlotsRva,
                    globalSlotsAddress, sizeof(globalSlots)))
                {
                    return ReadStatus::failure(ReadError::InvalidAddress, 0,
                        "keyboard session-slot address failed sanity check");
                }
                ReadStatus status = readExactLocked(
                    state, csrssPid,
                    globalSlotsAddress,
                    &globalSlots, sizeof(globalSlots));
                if (!status.ok())
                    return status;
                status = readExactLocked(state, csrssPid, globalSlots,
                    &keyTable, sizeof(keyTable));
                if (!status.ok())
                    return status;
                status = readExactLocked(state, csrssPid, keyTable,
                    &inKeyTable, sizeof(inKeyTable));
                if (!status.ok())
                    return status;
                std::uint64_t keyboardAddress = 0;
                if (!tryAddAddress(inKeyTable, kKeyboardBitmapOffset,
                    keyboardAddress, sizeof(KeyboardState)))
                {
                    return ReadStatus::failure(ReadError::InvalidAddress, 0,
                        "keyboard bitmap address failed sanity check");
                }
                address = keyboardAddress;
                return ReadStatus::success(0);
            }

            // Windows 10 path: locate the exported bitmap through the EAT.
            if (csrssPid == 0)
            {
                return ReadStatus::failure(ReadError::InvalidPid, 0,
                    "csrss.exe was not found in the VMM PID list");
            }
            PVMMDLL_MAP_EAT eat = nullptr;
            if (!VMMDLL_Map_GetEATU(
                state.session.nativeHandle(),
                csrssPid,
                win32kBaseName,
                &eat))
            {
                return ReadStatus::failure(ReadError::ApiFailure, 0,
                    "VMMDLL_Map_GetEATU failed for win32kbase.sys");
            }

            std::uint64_t found = 0;
            if (eat != nullptr)
            {
                for (DWORD index = 0; index < eat->cMap; ++index)
                {
                    if (eat->pMap[index].uszFunction != nullptr &&
                        std::strcmp(eat->pMap[index].uszFunction,
                            "gafAsyncKeyState") == 0)
                    {
                        found = eat->pMap[index].vaFunction;
                        break;
                    }
                }
                VMMDLL_MemFree(eat);
            }
            if (!isReadableCandidateAddress(found,
                sizeof(KeyboardState)))
            {
                return ReadStatus::failure(ReadError::InvalidAddress, 0,
                    "gafAsyncKeyState address was not resolved");
            }
            address = found;
            return ReadStatus::success(0);
        }
    }

    ReadResult<ProcessTarget> VmmProcessResolver::resolve(
        const VmmSession& session,
        std::string_view processName)
    {
        ReadResult<ProcessTarget> result;
        if (!session.isOpen())
        {
            result.error = ReadError::NotInitialized;
            result.detail = "cannot resolve a process before VMM initialization";
            return result;
        }
        if (processName.empty())
        {
            result.error = ReadError::InvalidSize;
            result.detail = "process name is empty";
            return result;
        }

        try
        {
            std::vector<char> name(processName.begin(), processName.end());
            name.push_back('\0');
            DWORD pid = 0;
            if (!VMMDLL_PidGetFromName(
                session.nativeHandle(),
                name.data(),
                &pid) || pid == 0)
            {
                result.error = ReadError::InvalidPid;
                result.detail = "VMMDLL_PidGetFromName failed for " + std::string(processName);
                return result;
            }

            result.value = {std::string(processName), pid};
            result.bytesRead = 0;
            return result;
        }
        catch (const std::exception& exception)
        {
            result.error = ReadError::AllocationFailure;
            result.detail = exception.what();
            return result;
        }
    }

    ReadStatus VmmMemoryReader::initialize(
        VmmSession&& session,
        ProcessTarget target,
        ReadPolicy defaultPolicy)
    {
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            if (state_)
            {
                return ReadStatus::failure(ReadError::ApiFailure, 0,
                    "VMM memory reader is already initialized");
            }
        }
        if (!session.isOpen())
        {
            return ReadStatus::failure(ReadError::NotInitialized, 0,
                "VMM session is not open");
        }
        if (!target.resolved())
        {
            return ReadStatus::failure(ReadError::InvalidPid, 0,
                "resolved process PID is zero");
        }

        try
        {
            auto state = std::make_shared<VmmReaderState>();
            state->session = std::move(session);
            state->target = std::move(target);
            state->defaultPolicy = defaultPolicy;
            state->state = MemoryReaderState::Ready;
            state->detail = "VMM initialized and PID resolved";
            {
                std::lock_guard<std::mutex> lock(stateMutex_);
                if (state_)
                {
                    return ReadStatus::failure(ReadError::ApiFailure, 0,
                        "VMM memory reader was initialized concurrently");
                }
                state_ = std::move(state);
            }
            return ReadStatus::success(0);
        }
        catch (const std::exception& exception)
        {
            return ReadStatus::failure(ReadError::AllocationFailure, 0, exception.what());
        }
    }

    void VmmMemoryReader::shutdown() noexcept
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        state_.reset();
    }

    ReadStatus VmmMemoryReader::readBytes(
        std::uint64_t address,
        void* buffer,
        std::size_t size,
        ReadPolicy policy)
    {
        const auto state = sharedState();
        if (!state)
        {
            return ReadStatus::failure(ReadError::NotInitialized, 0,
                "VMM memory reader is not initialized");
        }

        const auto finish = [&](ReadStatus status) {
            state->metrics.record(size, status);
            return status;
        };

        if (buffer == nullptr)
            return finish(ReadStatus::failure(ReadError::InvalidBuffer, 0,
                "read buffer is null"));
        if (size == 0)
            return finish(ReadStatus::failure(ReadError::InvalidSize, 0,
                "read size must be greater than zero"));
        if (!isReadableCandidateAddress(address, size))
            return finish(ReadStatus::failure(ReadError::InvalidAddress, 0,
                "address failed centralized sanity check"));
        if (size > static_cast<std::size_t>((std::numeric_limits<DWORD>::max)()))
            return finish(ReadStatus::failure(ReadError::Overflow, 0,
                "read size exceeds VMMDLL DWORD limit"));
        if (state->target.pid == 0)
            return finish(ReadStatus::failure(ReadError::InvalidPid, 0,
                "reader PID is zero"));

        const ReadPolicy effectivePolicy =
            policy.cache == ReadCachePolicy::Default ? state->defaultPolicy : policy;

        std::memset(buffer, 0, size);
        DWORD bytesRead = 0;
        BOOL apiOk = FALSE;
        {
            std::lock_guard<std::mutex> lock(state->apiMutex);
            apiOk = VMMDLL_MemReadEx(
                state->session.nativeHandle(),
                state->target.pid,
                address,
                static_cast<PBYTE>(buffer),
                static_cast<DWORD>(size),
                &bytesRead,
                toVmmdllFlags(effectivePolicy));
        }

        if (bytesRead > size)
        {
            return finish(ReadStatus::failure(ReadError::ApiFailure, bytesRead,
                "VMMDLL_MemReadEx returned an invalid byte count"));
        }
        if (bytesRead != size)
        {
            if (bytesRead == 0)
            {
                return finish(ReadStatus::failure(ReadError::ZeroByteRead, 0,
                    apiOk ? "VMMDLL_MemReadEx reported success with zero bytes"
                          : "VMMDLL_MemReadEx returned zero bytes"));
            }
            return finish(ReadStatus::failure(ReadError::PartialRead, bytesRead,
                apiOk ? "VMMDLL_MemReadEx returned a partial read"
                      : "VMMDLL_MemReadEx failed after a partial read"));
        }
        if (!apiOk)
        {
            return finish(ReadStatus::failure(ReadError::ApiFailure, bytesRead,
                "VMMDLL_MemReadEx returned FALSE"));
        }
        return finish(ReadStatus::success(bytesRead));
    }

    std::unique_ptr<IScatterBatch> VmmMemoryReader::createScatterBatch(
        ReadPolicy policy)
    {
        try
        {
            return std::make_unique<VmmScatterBatch>(sharedState(), policy);
        }
        catch (const std::exception&)
        {
            return nullptr;
        }
    }

    ReadResult<std::uint64_t> VmmMemoryReader::moduleBase(
        std::string_view moduleName)
    {
        ReadResult<std::uint64_t> result;
        const auto state = sharedState();
        if (!state)
        {
            result.error = ReadError::NotInitialized;
            result.detail = "VMM memory reader is not initialized";
            return result;
        }
        if (moduleName.empty())
        {
            result.error = ReadError::InvalidSize;
            result.detail = "module name is empty";
            return result;
        }

        try
        {
            std::vector<char> name(moduleName.begin(), moduleName.end());
            name.push_back('\0');
            ULONG64 base = 0;
            {
                std::lock_guard<std::mutex> lock(state->apiMutex);
                base = VMMDLL_ProcessGetModuleBaseU(
                    state->session.nativeHandle(),
                    state->target.pid,
                    name.data());
            }
            if (base == 0)
            {
                result.error = ReadError::ApiFailure;
                result.detail = "VMMDLL_ProcessGetModuleBaseU returned zero";
                return result;
            }
            if (!isReadableCandidateAddress(base))
            {
                result.error = ReadError::InvalidAddress;
                result.detail = "module base failed centralized address sanity check";
                return result;
            }
            result.value = base;
            return result;
        }
        catch (const std::exception& exception)
        {
            result.error = ReadError::AllocationFailure;
            result.detail = exception.what();
            return result;
        }
    }

    bool VmmMemoryReader::isInitialized() const noexcept
    {
        return static_cast<bool>(sharedState());
    }

    MemoryReaderStatus VmmMemoryReader::status() const
    {
        const auto state = sharedState();
        if (!state)
            return {MemoryReaderState::Disconnected, "VMM", {}, "not initialized"};

        std::lock_guard<std::mutex> lock(state->apiMutex);
        return {state->state, "VMM", state->target, state->detail};
    }

    ReadMetrics VmmMemoryReader::metrics() const noexcept
    {
        const auto state = sharedState();
        return state ? state->metrics.snapshot() : ReadMetrics{};
    }

    MemoryCapabilities VmmMemoryReader::capabilities() const noexcept
    {
        return {true, true, true, false, true};
    }

    ReadResult<KeyboardState> VmmMemoryReader::readKeyboardState()
    {
        ReadResult<KeyboardState> result;
        const auto state = sharedState();
        if (!state)
        {
            result.error = ReadError::NotInitialized;
            result.detail = "VMM memory reader is not initialized";
            return result;
        }

        try
        {
            std::uint64_t sourceAddress = 0;
            {
                std::lock_guard<std::mutex> lock(state->apiMutex);
                if (!state->keyboardSourceResolved)
                {
                    const ReadStatus resolveStatus = resolveKeyboardSourceLocked(
                        *state, sourceAddress);
                    if (!resolveStatus.ok())
                    {
                        result.error = resolveStatus.error;
                        result.bytesRead = resolveStatus.bytesRead;
                        result.detail = resolveStatus.detail;
                        return result;
                    }
                    state->keyboardSourceAddress = sourceAddress;
                    state->keyboardSourceResolved = true;
                }
                sourceAddress = state->keyboardSourceAddress;
            }

            KeyboardState value{};
            const ReadStatus readStatus = readBytes(
                sourceAddress,
                value.data(),
                value.size(),
                ReadPolicy{});
            if (!readStatus.ok())
            {
                std::lock_guard<std::mutex> lock(state->apiMutex);
                state->keyboardSourceResolved = false;
                result.error = readStatus.error;
                result.bytesRead = readStatus.bytesRead;
                result.detail = readStatus.detail;
                return result;
            }

            result.value = value;
            result.bytesRead = readStatus.bytesRead;
            return result;
        }
        catch (const std::exception& exception)
        {
            result.error = ReadError::AllocationFailure;
            result.detail = exception.what();
            return result;
        }
    }

    std::shared_ptr<VmmReaderState> VmmMemoryReader::sharedState() const noexcept
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        return state_;
    }
}
