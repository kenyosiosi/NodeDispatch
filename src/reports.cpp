// -----------------------------------------------------------------------------
// NodeDispatch - Implementacion de reportes (S4.3)
// -----------------------------------------------------------------------------

#include "nodedispatch/reports.hpp"

#include <map.hpp>

namespace nodedispatch {

namespace {

const PackageStatus kStatuses[] = {
    PackageStatus::REGISTERED,      PackageStatus::IN_TRANSIT,
    PackageStatus::AT_LOCAL_AGENCY, PackageStatus::OUT_FOR_DELIVERY,
    PackageStatus::DELIVERED,       PackageStatus::RETURNED};

} // namespace

std::size_t Reports::countByStatus(PackageStatus status) const
{
    return app_.packagesByStatus(status).size();
}

Designar::DynArray<AgencyTotals> Reports::byAgency() const
{
    Designar::HashMap<std::string, AgencyTotals> totals;

    for (const PackageStatus status : kStatuses)
    {
        const Designar::DynArray<Package> packages = app_.packagesByStatus(status);

        for (std::size_t i = 0; i < packages.size(); ++i)
        {
            const Package& package = packages[i];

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
    }

    // Copia ordenada por id, para que el reporte sea estable.
    Designar::DynArray<AgencyTotals> out;
    for (auto it = totals.begin(); it != totals.end(); ++it)
    {
        out.append(Designar::value(*it));
    }

    for (std::size_t i = 1; i < out.size(); ++i)
    {
        const AgencyTotals key = out[i];
        std::size_t j = i;
        while (j > 0 && key.agencyId < out[j - 1].agencyId)
        {
            out[j] = out[j - 1];
            --j;
        }
        out[j] = key;
    }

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
