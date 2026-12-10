// -----------------------------------------------------------------------------
// NodeDispatch - Implementacion de reportes (S4.3)
// -----------------------------------------------------------------------------

#include "nodedispatch/reports.hpp"

#include <algorithm>
#include <map.hpp>

namespace nodedispatch {

std::size_t Reports::countByStatus(PackageStatus status) const
{
    return app_.packagesByStatus(status).size();
}

Designar::DynArray<AgencyTotals> Reports::byAgency() const
{
    Designar::HashMap<std::string, AgencyTotals> totals;

    // Un solo pase por todos los paquetes (evita 6 iteraciones completas).
    const Designar::DynArray<Package> all = app_.allPackages();

    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const Package& package = all[i];

        AgencyTotals* entry = totals.search_or_insert(package.targetAgencyId, AgencyTotals());
        if (entry == nullptr)
        {
            continue;
        }

        entry->agencyId = package.targetAgencyId;
        ++entry->packages;

        if (package.status == PackageStatus::DELIVERED)
        {
            ++entry->delivered;
        }

        if (package.paymentStatus == PaymentStatus::PAID)
        {
            entry->revenueCents += totalCents(package);
        }
    }

    // Copia ordenada por id, para que el reporte sea estable.
    Designar::DynArray<AgencyTotals> out;
    for (auto it = totals.begin(); it != totals.end(); ++it)
    {
        out.append(Designar::value(*it));
    }

    std::sort(out.begin(), out.end(),
              [](const AgencyTotals& a, const AgencyTotals& b) {
                  return a.agencyId < b.agencyId;
              });

    return out;
}

std::int64_t Reports::revenueCents() const
{
    return app_.totalRevenueCents();
}

std::size_t Reports::homeDeliveries() const
{
    const Designar::DynArray<Package> delivered =
        app_.packagesByStatus(PackageStatus::DELIVERED);

    std::size_t total = 0;
    for (std::size_t i = 0; i < delivered.size(); ++i)
    {
        if (delivered[i].deliveryMethod == DeliveryMethod::HOME_DELIVERY)
        {
            ++total;
        }
    }

    return total;
}

} // namespace nodedispatch
