# Arquitectura del ecosistema Nexus

| Proyecto | Responsabilidad | Estado actual |
|---|---|---|
| [GDIEngine](https://github.com/spectrum95654/GDIEngine) | Motor gráfico | v0.9.24, sin cambios de código |
| [NexusEngine](https://github.com/spectrum95654/NexusEngine) | Motor de hardware | Proveedores, catálogo, detección y capacidades |
| [NexusUI](https://github.com/spectrum95654/NexusUI) | Biblioteca visual | OSD de batería, diálogos y Demo básica |
| [PredatorNative](https://github.com/spectrum95654/PredatorNative) | Aplicación Acer | Hardware de NexusEngine opcional; interfaz sin migrar |
| [NexusControl](https://github.com/spectrum95654/NexusControl) | Aplicación HP | Host residente y tres páginas básicas |
| [NexusSetup](https://github.com/spectrum95654/NexusSetup) | Instalador | Núcleo v0.1.0 |

```mermaid
graph TD
  NexusUI --> GDIEngine
  PredatorNative --> GDIEngine
  NexusControl --> NexusUI
  NexusControl --> NexusEngine
  NexusSetup --> NexusUI
```

PredatorNative deberá consumir NexusUI y NexusEngine cuando se migre. Las bibliotecas no dependen de las aplicaciones.
