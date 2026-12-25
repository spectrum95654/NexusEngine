La revisión conserva la versión del proyecto.

La revisión incorpora `controls/ControlSession.hpp`, el inventario completo en `nexus/services/inventory.hpp`, `controls/AdvancedAudio.hpp` y `controls/DeviceInventory.hpp`. Sus proveedores exponen datos y operaciones a los adaptadores de las aplicaciones. Las declaraciones comunes de audio se encuentran en `nexus/services/audio_session.hpp` y `nexus/services/audio_display_model.hpp`.

`find_key_decoder` conserva la detección por identidad. Su sobrecarga con un identificador permite elegir explícitamente un perfil desde una aplicación. Esa selección identifica el protocolo solicitado y requiere un firmware que lo emita.

La entrega previa compiló en GitHub Actions según tus resultados. Esta revisión se revisó estáticamente. Su compilación y pruebas quedan a cargo del usuario.
