#include "memory_diagnostics.hpp"

#include <iomanip>
#include <ostream>

namespace memory
{
    void printMemoryDiagnostics(
        IMemoryReader& reader,
        std::ostream& output,
        std::string_view moduleName,
        bool verbose)
    {
        const MemoryReaderStatus status = reader.status();
        const MemoryCapabilities capabilities = reader.capabilities();
        output << "[MEM] backend: " << status.backend << '\n';
        output << "[MEM] state: " << toString(status.state) << '\n';
        output << "[MEM] capabilities: live=" << (capabilities.live ? "yes" : "no")
               << " scatter=" << (capabilities.scatter ? "yes" : "no")
               << " module_metadata=" << (capabilities.moduleMetadata ? "yes" : "no")
               << " deterministic=" << (capabilities.deterministic ? "yes" : "no")
               << '\n';
        if (status.state == MemoryReaderState::Ready)
        {
            output << "[MEM] initialized\n";
            if (!status.target.processName.empty())
                output << "[MEM] process: " << status.target.processName << '\n';
            if (status.target.pid != 0)
                output << "[MEM] pid resolved: " << status.target.pid << '\n';
        }

        if (!moduleName.empty() && reader.isInitialized())
        {
            const ReadResult<std::uint64_t> module = reader.moduleBase(moduleName);
            if (module.ok())
            {
                output << "[MEM] module resolved: 0x" << std::hex
                       << module.value << std::dec << '\n';
            }
            else
            {
                output << "[UNRESOLVED] module " << moduleName << ": "
                       << toString(module.error);
                if (!module.detail.empty())
                    output << " (" << module.detail << ')';
                output << '\n';
            }
        }

        const ReadMetrics metrics = reader.metrics();
        output << "[MEM] reads=" << metrics.calls
               << " bytes=" << metrics.bytesRead
               << " failures=" << metrics.failures
               << " partial=" << metrics.partialReads
               << " invalid_address=" << metrics.invalidAddressRejects
               << " scatter=" << metrics.scatterBatches
               << " scatter_failures=" << metrics.scatterFailures << '\n';
        if (verbose && !status.detail.empty())
            output << "[MEM] detail: " << status.detail << '\n';
    }
}
