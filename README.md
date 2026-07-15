# Domination

Sistema distribuido para dos torres de dominación de airsoft, ampliable a seis. Incluye firmware de torre, firmware de pasarela ESP-NOW y central web local.

## Componentes del repositorio

- `src/tower`: firmware de las torres A–F, pantalla ST7796, botones, señalización, persistencia y radio.
- `src/gateway`: pasarela USB ↔ ESP-NOW.
- `src/common`: reglas y protocolo binario compartido.
- `central`: FastAPI, interfaz web, SQLite, exportaciones y simulador.
- `central/tests`: pruebas deterministas de reglas y coordinación.
- `docs`: hardware, protocolo, puesta en marcha y validación de campo.

## Arranque de la central

La forma recomendada en Windows es:

```powershell
.\start-central.ps1
```

El script crea el entorno virtual si hace falta, instala dependencias, elige un puerto libre entre 8770 y 8790, conserva los datos en `central/data` y abre el navegador. Para no abrirlo automáticamente: `./start-central.ps1 -NoBrowser`.

Alternativamente, el arranque manual es:

En PowerShell, desde la raíz:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r central\requirements.txt
.\.venv\Scripts\python.exe -m uvicorn central.app:app --host 127.0.0.1 --port 8000
```

Abrir `http://127.0.0.1:8000`. El modo **simulador** permite comprobar la coordinación y la interfaz sin conectar la pasarela.

## Compilación de firmware

Instalar PlatformIO y ejecutar:

```powershell
pio run -e tower_a
pio run -e tower_b
pio run -e gateway
```

Para cargar cada variante:

```powershell
pio run -e tower_a -t upload
pio run -e tower_b -t upload
pio run -e gateway -t upload
```

Antes de una partida real se deben reemplazar las claves de desarrollo de `src/common/network_config.h`, flashear nuevamente todos los nodos y completar el emparejamiento descrito en [docs/operation.md](docs/operation.md).

## Reglas implementadas

- Captura con un único botón sostenido durante 5 segundos; soltarlo o pulsar ambos cancela el progreso.
- Tiempos amarillo y rosa acumulativos e independientes por torre.
- Torre asegurada y bloqueada cuando un equipo llega a 10 minutos.
- Partida máxima de 20 minutos, sin contar pausas.
- Al vencer el tiempo, una torre no asegurada se adjudica a su líder local.
- El resultado se decide primero por torres y después por control total sumado; igualdad exacta significa empate.
- Inicio, pausa, reanudación, finalización y correcciones usan preparación/compromiso con confirmación de todas las torres afectadas.

Los valores son configurables desde la central, con límites de seguridad.

La compra de componentes está detallada en [docs/bom-argentina.md](docs/bom-argentina.md), con modelos profesionales, alternativas intermedias, repuestos, cableado y cálculo de potencia.
