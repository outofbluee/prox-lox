#pragma once

#include <stdint.h>

namespace proxlox {

enum class ProvisioningStoreRead {
    Ok,
    NotFound,
    Error,
};

enum class ProvisioningStoreWrite {
    Ok,
    NoSpace,
    Error,
};

class IProvisioningIdStore {
public:
    virtual ~IProvisioningIdStore() = default;
    virtual ProvisioningStoreRead readHighWater(uint32_t& outId) = 0;
    virtual ProvisioningStoreRead readLegacyId(uint32_t& outId) = 0;
    virtual ProvisioningStoreWrite writeHighWater(uint32_t id) = 0;
    virtual ProvisioningStoreRead confirmHighWater(uint32_t& outId) = 0;
};

enum class ProvisioningIdResult {
    Authorized,
    Disabled,
    AlreadyConsumed,
    NoSpace,
    StorageError,
};

enum class ProvisioningFlowResult {
    Disabled,
    MountedWithoutFormat,
    FormattedAndMounted,
    Blocked,
    FormatFailed,
    RemountFailed,
};

class ProvisioningIdAuthorization {
public:
    // All IDs accepted by the previous signed-int Kconfig setting are reserved
    // during migration when its legacy marker is present.
    static constexpr uint32_t kLegacyIdCeiling = 0x7fffffffU;

    static ProvisioningIdResult consume(uint32_t requestedId,
                                        IProvisioningIdStore& store);

    template <typename MountFunction, typename FormatFunction>
    static ProvisioningFlowResult run(uint32_t requestedId,
                                      IProvisioningIdStore& store,
                                      MountFunction mount,
                                      FormatFunction formatPartition)
    {
        if (requestedId == 0U) {
            return ProvisioningFlowResult::Disabled;
        }

        const ProvisioningIdResult authorization = consume(requestedId, store);
        if (authorization != ProvisioningIdResult::Authorized) {
            return mount() ? ProvisioningFlowResult::MountedWithoutFormat
                           : ProvisioningFlowResult::Blocked;
        }

        if (mount()) {
            return ProvisioningFlowResult::MountedWithoutFormat;
        }
        if (!formatPartition()) {
            return ProvisioningFlowResult::FormatFailed;
        }
        return mount() ? ProvisioningFlowResult::FormattedAndMounted
                       : ProvisioningFlowResult::RemountFailed;
    }
};

}  // namespace proxlox
