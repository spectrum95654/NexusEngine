# NexusEngine

## Motor v0.5.0
Motor de hardware sin dependencias gráficas. Targets: `NexusEngine::{Core,Services,Modules,Models,AcerProtocol,Acer,HP}`. La entrega anterior compiló en GitHub Actions. La revisión 2 está pendiente de compilación y validación en hardware.

## Ecosistema Nexus

- Repositorio: [NexusEngine](https://github.com/spectrum95654/NexusEngine)
- Dependencias directas: ninguna
- Relacionados: [PredatorNative](https://github.com/spectrum95654/PredatorNative), [NexusControl](https://github.com/spectrum95654/NexusControl), [NexusUI](https://github.com/spectrum95654/NexusUI), [GDIEngine](https://github.com/spectrum95654/GDIEngine), [NexusSetup](https://github.com/spectrum95654/NexusSetup)
- Arquitectura: [docs/ARQUITECTURA.md](docs/ARQUITECTURA.md)

## Catálogo, detección y capacidades

`NexusEngine::Catalog` (portable) y `NexusEngine::Detector` (registro SMBIOS).

- Modelo nuevo: añada una fila en `src/devices/catalog.cpp`, antes de las filas de familia, y use `Unvalidated` hasta probarlo en el equipo.
- Fabricante nuevo: amplíe `Vendor` y `vendor_of`, y cree `providers/<fabricante>/` con su target.
- Protocolo o decodificador nuevo: manténgalo dentro del proveedor y normalice sus teclas en `include/nexus/input/hardware_key.hpp`.
- Decodificador de teclas: regístrelo por modelo en `src/devices/decoder_registry.cpp`; `find_key_decoder` nunca presta el de otro equipo.
- Capacidades: la aplicación llama a `require`; el proveedor informa con `report` solo lo que haya comprobado.

Estado: revisado estáticamente; pendiente de compilación y pruebas. Los proveedores existentes aún no informan capacidades.

[Revisión 2](REVISION2.md) describe los cambios de esta entrega.
