// -----------------------------------------------------------------------------
// NodeDispatch - Implementacion de ClientIndex (N1)
// -----------------------------------------------------------------------------

#include "nodedispatch/client_index.hpp"

namespace nodedispatch {

OperationResult ClientIndex::add(const Client& client)
{
    if (client.nationalId.empty())
    {
        return OperationResult::INVALID_INPUT;
    }

    // HashMap::insert devuelve nullptr si la clave ya existe: no reemplaza.
    if (index_.insert(client.nationalId, client) == nullptr)
    {
        return OperationResult::DUPLICATE;
    }

    return OperationResult::OK;
}

std::optional<Client> ClientIndex::find(const std::string& nationalId) const
{
    if (nationalId.empty())
    {
        return std::nullopt;
    }

    const Client* found = index_.search(nationalId);
    if (found == nullptr)
    {
        return std::nullopt;
    }

    return *found; // copia, no puntero interno
}

bool ClientIndex::contains(const std::string& nationalId) const
{
    return !nationalId.empty() && index_.search(nationalId) != nullptr;
}

OperationResult ClientIndex::update(const Client& client)
{
    if (client.nationalId.empty())
    {
        return OperationResult::INVALID_INPUT;
    }

    Client* found = index_.search(client.nationalId);
    if (found == nullptr)
    {
        return OperationResult::NOT_FOUND;
    }

    // Reemplazo completo del cliente (misma clave). No hay actualizacion
    // parcial en el contrato: el llamador hace find(), modifica y reenvia.
    *found = client; // misma clave: no hay rehashing ni hueco
    return OperationResult::OK;
}

bool ClientIndex::remove(const std::string& nationalId)
{
    return !nationalId.empty() && index_.remove(nationalId);
}

Designar::DynArray<Client> ClientIndex::all() const
{
    Designar::DynArray<Client> out;
    for (auto it = index_.begin(); it != index_.end(); ++it)
    {
        out.append(Designar::value(*it));
    }
    return out;
}

std::size_t ClientIndex::size() const
{
    return static_cast<std::size_t>(index_.size());
}

void ClientIndex::clear()
{
    index_.clear();
}

} // namespace nodedispatch
