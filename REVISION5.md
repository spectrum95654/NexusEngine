# Revisión 5 · Integración de escritorio

Primero actualizar NexusEngine y NexusUI. Después actualizar las aplicaciones. El número de revisión identifica estos paquetes fuente. Se conservan las versiones de producto. Si Actions usa NEXUS_ENGINE_REF o NEXUS_UI_REF, esas referencias deben señalar los cambios de esta revisión. NEXUS_SETUP_REF elige el instalador y por defecto usa main.

## Comprobaciones manuales en Windows

1. Abrir NexusControl en Sistema, cerrar con Escape y volver a abrir desde la bandeja o Fn+Esc. Debe recuperar Sistema. Salir del residente y arrancar de nuevo debe volver a Controles. La memoria de navegación se limita a la tarjeta.
2. Abrir Energía CPU, editar un perfil personal y pulsar la misma tarjeta. La edición debe permanecer. Los valores no disponibles se muestran con —. Comprobar CA y batería antes de aplicar. Los cambios externos se consultan con la página visible. Los perfiles personalizados conservan la edición.
3. Abrir Consultar frecuencias sin seleccionar otro valor. Revisar la lista, el modo dinámico solo en equipos compatibles y el cambio de monitor. Verificar la recuperación de la lista después de un cambio de resolución.
4. Arrastrar brillo y verificar el último nivel. Probar los iconos de silencio, micrófono, Wi-Fi, Bluetooth y barra de tareas. Confirmar que al conectar o quitar el cargador se actualicen los vatios si el controlador los publica.
5. Desactivar el OSD en Sistema, verificar que se respete y volver a activarlo. Suspender, reanudar y desbloquear. Revisar que no aparezcan avisos duplicados. La preferencia se guarda por aplicación.
6. Exportar el INI de NexusControl e importarlo de nuevo. Se admiten también sus archivos TXT de revisión 4. La importación no escribe el plan de energía. Los esquemas de PredatorNative y NexusControl son propios de cada producto.
7. En Actions verificar los artefactos originales y los nuevos paquetes NexusSetup. Extraer juntos los archivos de cada paquete y ejecutar NexusSetup.exe. El manifiesto incluye hashes, sin firma de autenticidad.

## Alcance

PredatorNative clásico conserva su instalador y sus tareas especiales. El paquete NexusSetup de PredatorNative es experimental para un entorno limpio. No configura las tareas de teclas o restauración RGB ni migra la instalación clásica. Evitar instalar ambos en paralelo. El paquete de NexusControl incluye la opción de inicio automático del manifiesto.

La demo mantiene datos simulados y su formato propio. La consulta inicial de brillo, la enumeración de frecuencias y algunas lecturas de GPU siguen siendo síncronas. No se ha añadido identificación universal de USB-C PD. Los sensores dependen del controlador. Sin compilación, ejecución ni mediciones locales.
