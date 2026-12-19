#include "ProvisioningIdAuthorization.h"

namespace proxlox {

ProvisioningIdResult ProvisioningIdAuthorization::consume(
    uint32_t requestedId,
    IProvisioningIdStore& store) {
    if (requestedId == 0U) {
        return ProvisioningIdResult::Disabled;
    }

    uint32_t highWater = 0;
    const ProvisioningStoreRead highWaterRead = store.readHighWater(highWater);
    if (highWaterRead == ProvisioningStoreRead::Error ||
        (highWaterRead == ProvisioningStoreRead::Ok && highWater == 0U)) {
        return ProvisioningIdResult::StorageError;
    }
    if (highWaterRead == ProvisioningStoreRead::NotFound) {
        highWater = 0U;
    }

    uint32_t legacyId = 0;
    const ProvisioningStoreRead legacyRead = store.readLegacyId(legacyId);
    if (legacyRead == ProvisioningStoreRead::Error ||
        (legacyRead == ProvisioningStoreRead::Ok && legacyId == 0U)) {
        return ProvisioningIdResult::StorageError;
    }
    if (legacyRead == ProvisioningStoreRead::Ok &&
        highWater < kLegacyIdCeiling) {
        highWater = kLegacyIdCeiling;
    }

    if (requestedId <= highWater) {
        return ProvisioningIdResult::AlreadyConsumed;
    }

    switch (store.writeHighWater(requestedId)) {
    case ProvisioningStoreWrite::NoSpace:
        return ProvisioningIdResult::NoSpace;
    case ProvisioningStoreWrite::Error:
        return ProvisioningIdResult::StorageError;
    case ProvisioningStoreWrite::Ok:
        break;
    }

    uint32_t confirmedId = 0;
    if (store.confirmHighWater(confirmedId) != ProvisioningStoreRead::Ok ||
        confirmedId != requestedId) {
        return ProvisioningIdResult::StorageError;
    }

    return ProvisioningIdResult::Authorized;
}

}  // namespace proxlox
