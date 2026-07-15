# Protocolo de validación

## Banco

- Ejecutar todas las pruebas Python y compilar los tres entornos PlatformIO.
- Mantener una partida simulada de 20 minutos y comprobar deriva menor a 1 segundo.
- Cortar alimentación de cada torre en estados neutral, controlado y asegurado; verificar CRC y restauración en pausa.
- Introducir duplicados, pérdida y reordenamiento de órdenes; confirmar una sola ejecución por secuencia.
- Desconectar la pasarela durante una captura y confirmar que A y B continúan intercambiando estados.

## Radio en la fábrica

1. Colocar torres, pasarela elevada y fuentes en sus ubicaciones reales.
2. Recorrer ambos pisos con jugadores y equipamiento presentes.
3. Ejecutar 30 minutos con estados cada 500 ms y registrar intervalos sin recepción.
4. Aceptar la ubicación si ninguna torre permanece desactualizada más de 5 segundos y las órdenes coordinadas completan en menos de 3 segundos.
5. Si falla, mover primero la pasarela o antena. Si persiste, instalar un repetidor elevado cerca de la escalera y repetir todo el ensayo.

## Impactos

Probar muestras, nunca electrónica energizada durante la primera prueba:

- ventana de pantalla;
- guarda de pulsadores;
- difusor LED;
- radomo;
- uniones y conectores.

Usar la energía máxima permitida por el campo, disparos normales y oblicuos, y distancia mínima reglamentaria. Rechazar cualquier pieza que se astille, exponga conductores, trabe un botón o desplace la antena. La protección frontal debe ser reemplazable sin abrir el compartimiento lógico.

## Criterios funcionales

- Captura: 5,0 s ±0,1 s.
- Actualización remota habitual: menos de 1 s.
- Convergencia tras recuperar radio: menos de 5 s.
- Desvío de relojes: menos de 1 s en 20 minutos.
- Ningún tiempo confirmado se pierde tras reinicio.
- Una orden sin ACK de todas las torres no cambia el estado de la central.
