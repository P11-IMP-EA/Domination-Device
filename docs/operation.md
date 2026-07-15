# Puesta en marcha y operación

## Identificar y emparejar equipos

1. Flashear `tower_a`, `tower_b` y `gateway`.
2. Abrir cada puerto a 115200 baudios. Al iniciar, cada equipo imprime su MAC.
3. En la consola de la torre A:

   ```text
   PAIR 1 AA:BB:CC:DD:EE:02
   PAIR 6 AA:BB:CC:DD:EE:FE
   INFO
   ```

4. En la torre B:

   ```text
   PAIR 0 AA:BB:CC:DD:EE:01
   PAIR 6 AA:BB:CC:DD:EE:FE
   INFO
   ```

   El identificador `6` representa internamente la pasarela; las torres reales son `0` a `5` (A–F).

5. Conectar la central a la pasarela y registrar las MAC de las torres:

   ```powershell
   Invoke-RestMethod -Method Post -ContentType application/json `
     -Uri http://127.0.0.1:8000/api/gateway/pair `
     -Body '{"tower_id":0,"mac":"AA:BB:CC:DD:EE:01"}'
   ```

   Repetir para la torre B.

## Antes de cada partida

1. Verificar fuente, fusibles, ventana, botones, difusores y radomo.
2. Encender las torres y confirmar que quedaron en espera o pausa recuperada.
3. Abrir la central, conectar la pasarela y esperar que A y B aparezcan en línea.
4. Configurar nombres, 5 s de captura, 10 min por torre y 20 min de partida.
5. Probar una pulsación corta de cada color; no debe completar captura.
6. Iniciar. La central no permitirá comenzar si falta una confirmación real.

## Incidencias

- **SIN ENLACE:** revisar alimentación, radomo, coaxial, canal y obstáculos metálicos; la torre local continúa.
- **Reinicio por corte:** la torre recupera tiempos pero queda pausada. Reconciliar en la central antes de reanudar.
- **Corrección:** indicar propietario y/o tiempos, escribir un motivo y confirmar. El evento queda en SQLite y en la exportación.
- **Pasarela desconectada:** la partida sigue; reconectar el mismo puerto. No iniciar una segunda sesión.
