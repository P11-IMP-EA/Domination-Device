# Protocolo y autoridad

## Topología

Cada torre mantiene enlace ESP-NOW unicast cifrado con las demás torres activas y con la pasarela. No depende de un router. El canal está fijado inicialmente en 6 y debe elegirse nuevamente después del relevamiento RF.

- Una torre es autoridad sobre sus botones, propietario, tiempos y adjudicación local.
- La central es autoridad sobre sesión, configuración, pausas, cierre y resultado global.
- Una torre continúa operando si pierde la central y conserva su estado; una pérdida de alimentación pausa únicamente esa torre y al reiniciar queda en pausa para exigir reconciliación.

## Trama de radio

`RadioPacket` es una estructura binaria versionada con:

- magic y versión;
- tipo (`state`, `command`, `ack`, `time_sync`);
- origen, destino y TTL;
- sesión, secuencia y timestamp;
- payload tipado;
- CRC32 de aplicación, adicional al FCS de radio.

Los estados se envían cada 500 ms. La interfaz USB representa los mismos campos como JSON delimitado por salto de línea:

```json
{"type":"state","protocol_version":1,"session_id":12,"seq":98,"tower_id":0,"timestamp":39120,"payload":{"owner":1,"yellow_ms":81750,"pink_ms":23000}}
```

## Comandos en dos fases

1. La central asigna una secuencia persistente y envía `phase=0` (prepare) a todas las torres afectadas.
2. Cada torre valida y reserva la orden, pero no la ejecuta; responde ACK.
3. Si falta una confirmación, la central reintenta y finalmente envía `phase=2` (abort).
4. Cuando todas confirmaron, envía `phase=1` (commit). Las torres ejecutan la orden reservada en el instante programado.
5. Secuencias ya ejecutadas se descartan, aunque se vuelve a contestar el ACK para tolerar respuestas perdidas.

El firmware actual admite una orden preparada por vez. Las acciones administrativas se serializan en la central.

## Seguridad

ESP-NOW usa PMK y LMK de 16 bytes. Las claves incluidas son únicamente de desarrollo y deben reemplazarse antes del despliegue. El emparejamiento se guarda en NVS; el gabinete debe impedir acceso al USB durante la partida.
