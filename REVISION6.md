# Revisión 6

Actualizar primero NexusEngine y NexusUI, luego NexusControl y PredatorNative. Si Actions fija referencias, deben apuntar a los cambios de esta revisión. Las versiones de producto se conservan.

## Verificación pendiente en Windows

1. En el EliteBook 8460p, pulsar y mantener Fn+F9 o Fn+F10. Verificar el primer paso, repetición tras 200 ms, parada al soltar e inversión de dirección. El intervalo solicitado es de 40 ms y los pasos son de 2 puntos o el siguiente nivel disponible. El controlador puede limitar la velocidad. Comprobar también el deslizador. Solo se solicita la barra nativa de Windows 11. Si el shell no la ofrece, no aparece un aviso alternativo.
2. Comprobar siete botones en Controles en ambas apps y la demo. En Acer probar el OSD físico de Fn+F10. NexusControl no controla el touchpad.
3. Conectar y desconectar el cargador. Esperar un solo aviso con fuente y porcentaje por transición válida. En Acer comprobar CA y USB-C PD cuando el equipo los distingue. En HP comprobar alimentación externa y batería, también con Fn+F8. Suspender, reanudar y desbloquear sin avisos de inicio.
4. Verificar que Preferencias no muestre el interruptor de alimentación. Importar un INI de la revisión 5 con BatteryOSD=0. El aviso debe seguir activo y la siguiente exportación debe omitir ese campo.

Se conserva el empaquetado de la revisión 5. El instalador único de NexusControl sigue pendiente.
