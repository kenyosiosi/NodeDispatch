#pragma once

// -----------------------------------------------------------------------------
// NodeDispatch - Nombres de enum para presentacion y reportes
//
// Una sola tabla para CLI, GUI, fachada y snapshot: nameOf() para valor ->
// nombre y parseX() para nombre -> valor. Asi agregar un valor de enum obliga a
// tocar un solo archivo.
// -----------------------------------------------------------------------------

#include <string>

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

constexpr const char* nameOf(PaymentType type) noexcept
{
    switch (type)
    {
    case PaymentType::PREPAID:
        return "PREPAID";
    case PaymentType::CASH_ON_DELIVERY:
        return "CASH_ON_DELIVERY";
    }
    return "DESCONOCIDO";
}

constexpr const char* nameOf(ReturnReason reason) noexcept
{
    switch (reason)
    {
    case ReturnReason::NONE:
        return "NONE";
    case ReturnReason::PAYMENT_FAILED:
        return "PAYMENT_FAILED";
    case ReturnReason::RECIPIENT_ABSENT:
        return "RECIPIENT_ABSENT";
    case ReturnReason::CANCELLED:
        return "CANCELLED";
    }
    return "DESCONOCIDO";
}

// -----------------------------------------------------------------------------
// Parseo nombre -> valor. Es el inverso exacto de nameOf() y vive aqui para que
// el snapshot y la CLI no mantengan dos tablas que se desincronicen. Acepta
// tambien los alias cortos que usa la CLI (COD, HOME, AGENCY, EXPRESS).
// -----------------------------------------------------------------------------

inline bool parsePaymentType(const std::string& text, PaymentType& out)
{
    if (text == "PREPAID")
    {
        out = PaymentType::PREPAID;
        return true;
    }
    if (text == "CASH_ON_DELIVERY" || text == "COD")
    {
        out = PaymentType::CASH_ON_DELIVERY;
        return true;
    }
    return false;
}

inline bool parsePaymentStatus(const std::string& text, PaymentStatus& out)
{
    if (text == "PENDING")
    {
        out = PaymentStatus::PENDING;
        return true;
    }
    if (text == "PAID")
    {
        out = PaymentStatus::PAID;
        return true;
    }
    if (text == "FAILED")
    {
        out = PaymentStatus::FAILED;
        return true;
    }
    return false;
}

inline bool parseDeliveryMethod(const std::string& text, DeliveryMethod& out)
{
    if (text == "HOME_DELIVERY" || text == "HOME")
    {
        out = DeliveryMethod::HOME_DELIVERY;
        return true;
    }
    if (text == "AGENCY_PICKUP" || text == "AGENCY")
    {
        out = DeliveryMethod::AGENCY_PICKUP;
        return true;
    }
    return false;
}

inline bool parseServiceLevel(const std::string& text, ServiceLevel& out)
{
    if (text == "EXPRESS_24H" || text == "EXPRESS")
    {
        out = ServiceLevel::EXPRESS_24H;
        return true;
    }
    if (text == "PRIORITY")
    {
        out = ServiceLevel::PRIORITY;
        return true;
    }
    if (text == "STANDARD")
    {
        out = ServiceLevel::STANDARD;
        return true;
    }
    return false;
}

inline bool parsePackageStatus(const std::string& text, PackageStatus& out)
{
    if (text == "REGISTERED")
    {
        out = PackageStatus::REGISTERED;
        return true;
    }
    if (text == "IN_TRANSIT")
    {
        out = PackageStatus::IN_TRANSIT;
        return true;
    }
    if (text == "AT_LOCAL_AGENCY")
    {
        out = PackageStatus::AT_LOCAL_AGENCY;
        return true;
    }
    if (text == "OUT_FOR_DELIVERY")
    {
        out = PackageStatus::OUT_FOR_DELIVERY;
        return true;
    }
    if (text == "DELIVERED")
    {
        out = PackageStatus::DELIVERED;
        return true;
    }
    if (text == "RETURNED")
    {
        out = PackageStatus::RETURNED;
        return true;
    }
    return false;
}

inline bool parseReturnReason(const std::string& text, ReturnReason& out)
{
    if (text == "NONE")
    {
        out = ReturnReason::NONE;
        return true;
    }
    if (text == "PAYMENT_FAILED")
    {
        out = ReturnReason::PAYMENT_FAILED;
        return true;
    }
    if (text == "RECIPIENT_ABSENT")
    {
        out = ReturnReason::RECIPIENT_ABSENT;
        return true;
    }
    if (text == "CANCELLED")
    {
        out = ReturnReason::CANCELLED;
        return true;
    }
    return false;
}

} // namespace nodedispatch
