# Diseño de hardware

La lista exacta de compra, alternativas disponibles y cálculo de consumo se encuentra en [bom-argentina.md](bom-argentina.md).

## Arquitectura eléctrica

La torre recibe **24 VCC** desde una fuente certificada externa. No debe ingresar 220 VCA al gabinete expuesto a impactos.

```text
Fuente 220 VCA / 24 VCC externa
  └─ conector IP67 bloqueable
     ├─ fusible + TVS 33 V + protección de polaridad
     ├─ 24 V → tiras RGBW y avisador sonoro
     └─ buck 24→5 V / 3 A
        ├─ ESP32-S3-DevKitC-1U
        ├─ pantalla ST7796
        └─ FRAM I²C a 3,3 V
```

Usar masa común en estrella. Separar físicamente potencia de LED/avisador y lógica; añadir 470 µF junto a los drivers y 100 µF + 100 nF junto al controlador. Los cuatro canales RGBW y el avisador requieren drivers MOSFET de baja conmutación compatibles con lógica de 3,3 V, tensión mínima de 40 V, diodo de protección cuando la carga sea inductiva y fusible independiente para iluminación.

## Pinout de referencia

| Función | GPIO | Observación |
|---|---:|---|
| I²C SDA / FRAM | 1 | 3,3 V, pull-up 4,7 kΩ |
| I²C SCL / FRAM | 2 | 3,3 V, pull-up 4,7 kΩ |
| Botón amarillo | 4 | Contacto a GND, `INPUT_PULLUP` |
| Botón rosa | 5 | Contacto a GND, `INPUT_PULLUP` |
| LED rojo | 6 | Entrada de driver MOSFET |
| LED verde | 7 | Entrada de driver MOSFET |
| TFT reset | 8 | ST7796 |
| TFT D/C | 9 | ST7796 |
| TFT CS | 10 | ST7796 |
| TFT MOSI | 11 | SPI |
| TFT SCLK | 12 | SPI |
| TFT MISO | 13 | SPI |
| LED azul | 15 | Entrada de driver MOSFET |
| LED blanco | 16 | Entrada de driver MOSFET |
| Avisador | 17 | Entrada de driver MOSFET |

En cada pulsador agregar 1 kΩ serie, 10 kΩ a 3,3 V, 100 nF a GND y protección ESD cerca de la placa. Los contactos nunca deben recibir 24 V.

## Lista de materiales orientativa

| Subsistema | Profesional | Alternativa intermedia |
|---|---|---|
| Control | ESP32-S3-DevKitC-1 N8R8 con WROOM-1U | Igual; no se reduce el radio |
| Antena | 2,4 GHz, 2–5 dBi, cable corto, radomo plástico | Igual |
| Persistencia | FRAM I²C MB85RC256V, 0x50 | Preferences con checkpoint cada 15 s |
| Pantalla | ST7796 3,5″ 480×320 IPS | ST7796 modular económico |
| Pulsadores | Momentáneos industriales de 60 mm con guardas | Arcade reforzados con guarda reemplazable |
| Señalización | RGBW 24 V IP65 en perfil y difusor | RGB 24 V IP65 |
| Audio | Avisador industrial 24 V, 100–105 dB | Sirena piezoeléctrica 24 V |
| Caja | Policarbonato/ABS IP65 400×300×180 mm o mayor | ABS IP54/IP65 equivalente |
| Frente | Policarbonato compacto 4–6 mm reemplazable | Policarbonato 4 mm |
| Conectores | Circular IP67 bloqueable | Prensaestopa y bornera protegida |

La antena debe quedar por encima de las tiras y drivers, dentro de un radomo no metálico. No se debe encerrar el módulo 1U ni su coaxial detrás de chapa.

## Señalización

- Blanco fijo: neutral.
- Amarillo o rosa fijo: control actual.
- Color de equipo intermitente: captura en curso.
- Azul lento: pausa.
- Cadencia rápida de 2,5 segundos: torre asegurada.
- Pulsación simultánea: aviso corto de entrada inválida.

El volumen final debe ajustarse durante la prueba de campo y respetar protección auditiva y normativa local.
