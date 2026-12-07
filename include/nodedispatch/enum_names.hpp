#pragma once

// -----------------------------------------------------------------------------
// NodeDispatch - Nombres de enum para presentacion y reportes
//
// Una sola tabla para CLI, GUI y fachada. Los codecs del snapshot mantienen sus
// tablas porque ademas necesitan la conversion inversa (nombre -> valor).
// -----------------------------------------------------------------------------

#include "nodedispatch/types.hpp"

namespace nodedispatch {

constexpr const char* nameOf(PackageStatus status) noexcept
{
    switch (status)
    {
    case PackageStatus::REGISTERED:
        return "REGISTERED";
    case PackageStatus::IN_TRANSIT:
        return "IN_TRANSIT";
    case PackageStatus::AT_LOCAL_AGENCY:
        return "AT_LOCAL_AGENCY";
    case PackageStatus::OUT_FOR_DELIVERY:
        return "OUT_FOR_DELIVERY";
    case PackageStatus::DELIVERED:
        return "DELIVERED";
    case PackageStatus::RETURNED:
        return "RETURNED";
    }
    return "DESCONOCIDO";
}

constexpr const char* nameOf(PaymentStatus status) noexcept
{
    switch (status)
    {
    case PaymentStatus::PENDING:
        return "PENDING";
    case PaymentStatus::PAID:
        return "PAID";
    case PaymentStatus::FAILED:
        return "FAILED";
    }
    return "DESCONOCIDO";
}

constexpr const char* nameOf(DeliveryMethod method) noexcept
{
    switch (method)
    {
    case DeliveryMethod::AGENCY_PICKUP:
        return "AGENCY_PICKUP";
    case DeliveryMethod::HOME_DELIVERY:
        return "HOME_DELIVERY";
    }
    return "DESCONOCIDO";
}

constexpr const char* nameOf(ServiceLevel level) noexcept
{
    switch (level)
    {
    case ServiceLevel::EXPRESS_24H:
        return "EXPRESS_24H";
    case ServiceLevel::PRIORITY:
        return "PRIORITY";
    case ServiceLevel::STANDARD:
        return "STANDARD";
    }
    return "DESCONOCIDO";
}

} // namespace nodedispatch
