// -----------------------------------------------------------------------------
// NodeDispatch - Implementacion de AuditLog (S2.10)
// -----------------------------------------------------------------------------

#include "nodedispatch/audit_log.hpp"

namespace nodedispatch {

OperationResult AuditLog::append(const PackageEvent& event)
{
    if (event.trackingCode.empty())
    {
        return OperationResult::INVALID_INPUT;
    }

    // append devuelve una referencia estable al dato del nodo (memoria del heap).
    PackageEvent& stored = events_.append(event); // al final: O(1)

    // Índice secundario: puntero al dato del nodo, válido mientras viva el nodo.
    auto* arr = index_.search_or_insert(
        event.trackingCode, Designar::DynArray<const PackageEvent*>());
    if (arr != nullptr)
    {
        arr->append(&stored);
    }

    return OperationResult::OK;
}

Designar::DynArray<PackageEvent> AuditLog::history(
    const std::string& trackingCode) const
{
    Designar::DynArray<PackageEvent> out;

    if (trackingCode.empty())
    {
        return out;
    }

    const auto* arr = index_.search(trackingCode);
    if (arr == nullptr)
    {
        return out;
    }

    for (std::size_t i = 0; i < arr->size(); ++i)
    {
        out.append(*(*arr)[i]);
    }

    return out;
}

std::size_t AuditLog::count(const std::string& trackingCode) const
{
    const auto* arr = index_.search(trackingCode);
    if (arr == nullptr)
    {
        return 0;
    }
    return static_cast<std::size_t>(arr->size());
}

Designar::DynArray<PackageEvent> AuditLog::all() const
{
    Designar::DynArray<PackageEvent> out;
    for (auto it = events_.begin(); it != events_.end(); ++it)
    {
        out.append(*it);
    }
    return out;
}

std::size_t AuditLog::size() const
{
    return static_cast<std::size_t>(events_.size());
}

void AuditLog::clear()
{
    events_.clear();
    index_.clear();
}

} // namespace nodedispatch
