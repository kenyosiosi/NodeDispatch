# Diagrama de clases y estructuras (S4.5a)

Vista de clases, enumeraciones y estructuras de DeSiGNAR usadas por el núcleo.
La fuente canónica es [`classes.mmd`](classes.mmd); este archivo existe porque
GitHub renderiza Mermaid en Markdown y no en archivos `.mmd` sueltos.

```mermaid
classDiagram
    direction LR

    %% ---------------------------------------------------------------------
    %% Tipos de valor y entidades del dominio (SDD 4)
    %% ---------------------------------------------------------------------
    class Address {
        <<struct>>
        +string state
        +string city
        +string exactAddress
        +string postalCode
    }

    class Client {
        <<struct>>
        +string nationalId
        +string firstName
        +string lastName
        +string phone
        +Address address
    }

    class Agency {
        <<struct>>
        +string id
        +string name
        +Address location
        +string parentId
    }

    class Package {
        <<struct>>
        +string trackingCode
        +string senderId
        +string receiverId
        +string targetAgencyId
        +double weightKg
        +int64 baseCents
        +int64 deliverySurchargeCents
        +PaymentType paymentType
        +PaymentStatus paymentStatus
        +DeliveryMethod deliveryMethod
        +ServiceLevel serviceLevel
        +PackageStatus status
        +ReturnReason returnReason
        +int64 createdAt
        +int64 updatedAt
        +totalCents() int64
    }

    class DispatchEntry {
        <<struct>>
        +string trackingCode
        +string agencyId
        +ServiceLevel level
        +int64 createdAt
    }

    class PackageEvent {
        <<struct>>
        +string trackingCode
        +PackageStatus status
        +int64 at
        +string note
    }

    class AgencyTotals {
        <<struct>>
        +string agencyId
        +size_t packages
        +size_t delivered
        +int64 revenueCents
    }

    %% ---------------------------------------------------------------------
    %% Enumeraciones (SDD 4.1). ServiceLevel vale 1/2/3 y es invariante.
    %% ---------------------------------------------------------------------
    class PaymentType {
        <<enumeration>>
        PREPAID
        CASH_ON_DELIVERY
    }

    class PaymentStatus {
        <<enumeration>>
        PENDING
        PAID
        FAILED
    }

    class DeliveryMethod {
        <<enumeration>>
        AGENCY_PICKUP
        HOME_DELIVERY
    }

    class ServiceLevel {
        <<enumeration>>
        EXPRESS_24H
        PRIORITY
        STANDARD
    }

    class PackageStatus {
        <<enumeration>>
        REGISTERED
        IN_TRANSIT
        AT_LOCAL_AGENCY
        OUT_FOR_DELIVERY
        DELIVERED
        RETURNED
    }

    class ReturnReason {
        <<enumeration>>
        NONE
        PAYMENT_FAILED
        RECIPIENT_ABSENT
        CANCELLED
    }

    class OperationResult {
        <<enumeration>>
        OK
        NOT_FOUND
        DUPLICATE
        INVALID_STATE
        INVALID_INPUT
    }

    %% ---------------------------------------------------------------------
    %% Componentes internos de la fachada (SDD 6)
    %% ---------------------------------------------------------------------
    class NodeDispatch {
        -GeographicHierarchy agencies_
        -ClientIndex clients_
        -TrackingEngine packages_
        -InventoryIndex inventory_
        -PriorityDispatchQueue queues_
        -AuditLog audit_
        -TrackingCodeGenerator codes_
        +addAgency(agency, parentId) bool
        +findAgency(id) optional
        +listDescendants(id) DynArray
        +registerClient(client) bool
        +registerPackage(pkg) bool
        +trackPackage(code) optional
        +updatePaymentStatus(code, status) bool
        +updatePackageStatus(code, status) bool
        +cancelPackage(code) bool
        +dispatchNextPackage(agencyId) optional
        +packagesAtAgency(agencyId) DynArray
        +packagesByStatus(status) DynArray
        +totalRevenueCents() int64
        +save(path) bool
        +load(path) bool
    }

    class GeographicHierarchy {
        -MTreeNode root_
        -HashMap index_
        +addAgency(agency, parentId) OperationResult
        +clear() void
        +findAgency(id) optional
        +contains(id) bool
        +root() optional
        +parentOf(id) optional
        +depthOf(id) optional
        +descendants(id) DynArray
        +levelOrder(id) DynArray
        +size() size_t
    }

    class ClientIndex {
        -HashMap index_
        +add(client) OperationResult
        +find(nationalId) optional
        +contains(nationalId) bool
        +remove(nationalId) bool
        +size() size_t
        +all() DynArray
        +clear() void
    }

    class TrackingEngine {
        -HashMap index_
        +add(pkg) OperationResult
        +find(code) optional
        +contains(code) bool
        +updateStatus(code, status) OperationResult
        +updatePaymentStatus(code, status) OperationResult
        +remove(code) bool
        +size() size_t
        +clear() void
        +all() DynArray
        +byStatus(status) DynArray
    }

    class InventoryIndex {
        -HashMap index_
        +add(agencyId, code) OperationResult
        +remove(agencyId, code) bool
        +contains(agencyId, code) bool
        +listSorted(agencyId) DynArray
        +size(agencyId) size_t
        +agencyCount() size_t
        +is_empty(agencyId) bool
        +verify() bool
        +clear() void
    }

    class PriorityDispatchQueue {
        -HashMap index_
        +enqueue(entry) OperationResult
        +dispatch(agencyId, engine) optional
        +size(agencyId) size_t
        +agencyCount() size_t
        +is_empty(agencyId) bool
        +clear() void
    }

    class AuditLog {
        -DLList events_
        +append(event) OperationResult
        +history(code) DynArray
        +count(code) size_t
        +size() size_t
        +all() DynArray
        +clear() void
    }

    class TrackingCodeGenerator {
        -int64 day_
        -uint64 sequence_
        +next(unixSeconds, out) OperationResult
        +sequence() uint64
    }

    class Reports {
        -NodeDispatch& app_
        +countByStatus(status) size_t
        +byAgency() DynArray
        +revenueCents() int64
        +homeDeliveries() size_t
    }

    %% ---------------------------------------------------------------------
    %% Estructuras de DeSiGNAR usadas (SDD 6). El nombre de la clase es el
    %% tipo; la instanciacion concreta va en las notas.
    %% ---------------------------------------------------------------------
    class MTreeNode {
        <<external>>
    }

    class HashMap {
        <<external>>
    }

    class RbTree {
        <<external>>
    }

    class DynHeap {
        <<external>>
    }

    class DLList {
        <<external>>
    }

    class DynArray {
        <<external>>
    }

    class DispatchCmp {
        <<functor>>
    }

    %% ---------------------------------------------------------------------
    %% Composicion de la fachada
    %% ---------------------------------------------------------------------
    NodeDispatch "1" *-- "1" GeographicHierarchy
    NodeDispatch "1" *-- "1" ClientIndex
    NodeDispatch "1" *-- "1" TrackingEngine
    NodeDispatch "1" *-- "1" InventoryIndex
    NodeDispatch "1" *-- "1" PriorityDispatchQueue
    NodeDispatch "1" *-- "1" AuditLog
    NodeDispatch "1" *-- "1" TrackingCodeGenerator

    %% ---------------------------------------------------------------------
    %% Relaciones del dominio
    %% ---------------------------------------------------------------------
    Client "1" *-- "1" Address
    Agency "1" *-- "1" Address
    Package "0..*" --> "1" Client : senderId
    Package "0..*" --> "1" Client : receiverId
    Package "0..*" --> "1" Agency : targetAgencyId

    Package --> PaymentType
    Package --> PaymentStatus
    Package --> DeliveryMethod
    Package --> ServiceLevel
    Package --> PackageStatus
    Package --> ReturnReason

    DispatchEntry ..> Package : trackingCode
    PackageEvent ..> Package : trackingCode
    TrackingCodeGenerator ..> Package : genera trackingCode

    %% ---------------------------------------------------------------------
    %% Relaciones entre componentes y estructuras
    %% ---------------------------------------------------------------------
    GeographicHierarchy "1" *-- "1" MTreeNode : raiz
    MTreeNode --> Agency : contiene
    GeographicHierarchy "1" *-- "1" HashMap : id a nodo

    ClientIndex "1" *-- "1" HashMap

    TrackingEngine "1" *-- "1" HashMap

    InventoryIndex "1" *-- "1" HashMap : agencia a arbol
    InventoryIndex "1" o-- "0..*" RbTree : una por agencia

    PriorityDispatchQueue "1" *-- "1" HashMap : agencia a cola
    PriorityDispatchQueue "1" o-- "0..*" DynHeap : una por agencia
    PriorityDispatchQueue ..> DispatchCmp : ordena
    PriorityDispatchQueue ..> TrackingEngine : descarta obsoletos

    AuditLog "1" *-- "1" DLList

    Reports "0..*" o-- "1" NodeDispatch : solo lectura (referencia)
    Reports ..> AgencyTotals : produce

    TrackingEngine ..> DynArray : copias de retorno
    InventoryIndex ..> DynArray : copias de retorno
    ClientIndex ..> DynArray : copias de retorno
    AuditLog ..> DynArray : copias de retorno

    %% ---------------------------------------------------------------------
    %% Notas
    %% ---------------------------------------------------------------------
    note for NodeDispatch "Unica puerta publica: 15 metodos (SDD 7).<br/>Nunca devuelve punteros ni referencias internas."
    note for GeographicHierarchy "Designar::MTreeNode&lt;Agency&gt; mas<br/>Designar::HashMap&lt;string, MTreeNode&lt;Agency&gt;*&gt;."
    note for TrackingEngine "Designar::HashMap&lt;string, Package&gt;.<br/>Fuente unica de verdad del paquete."
    note for ClientIndex "Designar::HashMap&lt;string, Client&gt;."
    note for InventoryIndex "Designar::RbTree&lt;string&gt; por agencia,<br/>indexado por Designar::HashMap."
    note for PriorityDispatchQueue "Designar::DynHeap&lt;DispatchEntry, DispatchCmp&gt; por agencia,<br/>indexado por Designar::HashMap."
    note for AuditLog "Designar::DLList&lt;PackageEvent&gt; global."
    note for RbTree "Arbol rojo-negro. Guarda solo codigos de rastreo."
    note for DynHeap "Min-heap: ServiceLevel 1/2/3 y desempate FIFO por createdAt."
    note for ServiceLevel "Valores numericos 1/2/3: invariantes de DispatchCmp."
    note for DynArray "Copia de retorno de las consultas de la fachada."
```
