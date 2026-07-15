# BOM para dos torres y una pasarela

Revisión: 2026-07-14. Las referencias de precio son orientativas; confirmar stock, impuestos y envío antes de comprar. No sustituir una pieza únicamente por parecido físico: aplicar la columna **criterio de sustitución**.

## Compra principal

| Subsistema | Fabricante y modelo principal | Cantidad | Uso | Alternativa intermedia | Criterio de sustitución |
|---|---|---:|---|---|---|
| Control | Espressif `ESP32-S3-DEVKITC-1U-N8` | 4 | Dos torres, pasarela y un repuesto | La variante `1U-N8R8`, ajustando memoria en PlatformIO | Debe ser **1U**, con conector U.FL/I-PEX para antena externa; no comprar WROOM-1 con antena PCB |
| Antena | Molex `2069940100`, flex adhesiva, U.FL, cable 100 mm | 4 | Una por controlador | Antena adhesiva 2,4 GHz U.FL de marca verificable | 50 Ω, 2,4 GHz, omnidireccional, U.FL/MHF compatible, cable ≤150 mm |
| Pantalla | Waveshare SKU `29318`, 3.5inch Capacitive Touch LCD, ST7796S | 3 | Dos torres y repuesto | Módulo ST7796S SPI genérico comprobado en banco | 320×480, SPI 4 hilos, lógica 3,3 V y controlador **ST7796S**; no aceptar ILI9488 sin cambiar firmware |
| FRAM | Adafruit PID `1897`, MB85RC256V, 32 KiB I²C | 3 | Dos torres y repuesto | Omitir y usar Preferences | Dirección 0x50, alimentación y lógica 3,3 V, biblioteca Adafruit compatible |
| Botón amarillo | Sanwa `OBSA-60UMQ-Y-1F` o `OBSA-60UK-Y-1F`, momentáneo 60 mm | 3 | Dos unidades y repuesto | `AB60L12-Y` genérico | Contacto momentáneo NO, diámetro 60 mm, microinterruptor reemplazable |
| Botón rosa | Sanwa `OBSA-60UMQ-W-1F` con lente blanca e iluminación LED rosa de 12 V | 3 | Dos unidades y repuesto | Botón 60 mm rosa o translúcido genérico | Contacto momentáneo NO; debe verse rosa encendido y llevar aro/etiqueta rosa aun apagado |
| Pantalla sonora | Auer Signal ESG `814500405`, 24 V AC/DC, 3 tonos, 105 dB, IP65 | 3 | Dos torres y repuesto | Sirena electrónica 10–30 VCC, 102–112 dB, como RS `144-5945` | Alimentación 24 VCC, ≥100 dB a 1 m, entrada conmutada, IP54 o superior y volumen regulable o silenciable |
| Iluminación | BTF-LIGHTING `BTF-24V-5050RGBW-96L-W65`, 24 V, RGBW, IP65, rollo 5 m | 1 | 2 m por torre y 1 m de repuesto | RGB 24 V IP65, ≥60 LED/m | Ánodo común 24 V, cuatro canales analógicos; ancho compatible con perfil y potencia total ≤24 W/m |
| Gabinete | Fibox `ARCA 403021`, código `8120007`, 400×300×210 mm | 2 | Gabinete principal | Vitel poliéster IP65 400×300×200 o Forli `0404` 300×400×120 | Material RF-transparente, IP65 mínimo, profundidad ≥180 mm preferida e impacto IK08 mínimo |
| Fuente externa | Mean Well `GST90A24-P1M`, 24 V / 3,75 A / 90 W | 3 | Dos en uso y repuesto | Fuente externa certificada 24 V / ≥3 A | 90–264 VCA, salida SELV aislada, protecciones y certificación; nunca introducir red al gabinete |
| Buck lógico | Pololu `D24V50F5`, 24→5 V / 5 A | 3 | Dos en uso y repuesto | XL4015 5 A con ajuste sellado y fusible de 1,5 A | Entrada admisible ≥30 V, salida 5,0 V, ≥2 A continuos y protección térmica/cortocircuito |
| Conector de potencia | WEIPU SP21, panel `SP2112/P2-1C` + cable compatible de 2 contactos | 3 pares | Dos juegos y repuesto | GX16-2 sólo para banco/interior seco | Bloqueable, ≥5 A a 24 VCC, polarizado, IP67/IP68 y contactos protegidos |

El DevKitC-1U-N8 integra 8 MB de flash y conector de antena externa según Espressif; es la variante que coincide con los binarios ya compilados. [Guía oficial](https://docs.espressif.com/projects/esp-idf/en/v5.0.9/esp32s3/hw-reference/esp32s3/user-guide-devkitc-1-v1.0.html). La placa figura también con el número de fabricante exacto en [DigiKey](https://www.digikey.com/en/products/detail/espressif-systems/ESP32-S3-DEVKITC-1U-N8/16162645); en Argentina aparecen muchas S3 con antena integrada, que no son sustituto directo.

La pantalla Waveshare SKU 29318 especifica IPS, 320×480, SPI y ST7796S. [Ficha del fabricante](https://www.waveshare.com/product/3.5inch-capacitive-touch-lcd.htm). Hay publicaciones argentinas compatibles, pero se debe confirmar el chip antes de comprar; como referencia, [Mercado Libre Argentina](https://articulo.mercadolibre.com.ar/MLA-1503611773-lcd-35-tactil-capacitiva-spi-i2c-320x480-raspberry-esp32-_JM) lista una unidad ST7796S.

El gabinete Fibox elegido es policarbonato IP66/IK10 y mide 400×300×210 mm. [Ficha oficial](https://www.fibox.com/en-gb/products/arca-iec/arca-403021). Como alternativa local existe un gabinete de poliéster IP65 400×300×200 de [Vitel Energía](https://vitelenergia.com/es/productpagepdf/product/printaction/product_id/3255/), sujeto a verificar impacto y espacio interior.

La fuente principal entrega 24 V/3,75 A y 90 W. [Ficha oficial Mean Well](https://www.meanwell.com/Upload/PDF/GST90A/GST90A-SPEC.PDF) y [Mouser Argentina](https://ar.mouser.com/ProductDetail/MEAN-WELL/GST90A24-P1M?qs=V113mesSgrh2Q0V5eYIB5A%3D%3D). El buck Pololu admite hasta 38 V, entrega típicamente 5 A e incorpora protección inversa, térmica y contra cortocircuito. [Ficha Pololu](https://www.pololu.com/product/2851).

El avisador Auer ESG seleccionado es 24 V AC/DC, 105 dB a 1 m, IP65 y ofrece tres tonos. [Datos del modelo 814500405](https://sg.rs-online.com/web/p/electronic-sounders/1350745). Antes de usarlo con jugadores se debe medir el nivel real y fijar un máximo seguro.

## Electrónica de potencia por torre

El primer prototipo no requiere PCB, pero sí una placa perforada de fibra de vidrio o placa de bornes montada sobre separadores. Evitar módulos IRF520.

| Componente | Modelo/valor | Por torre | Compra total con repuesto |
|---|---|---:|---:|
| MOSFET N lógico | Infineon/IR `IRLZ44N`, TO-220, 55 V | 5 | 14 |
| Driver doble | Microchip `TC4427ACPA`, DIP-8, alimentado a 5 V | 3 | 8 |
| Resistencia de gate | 33 Ω, 0,25 W, 1 % | 5 | 20 |
| Pull-down de gate | 100 kΩ, 0,25 W | 5 | 20 |
| Protección de entrada | Littelfuse `SMBJ26A` TVS | 1 | 4 |
| Fusible general | Mini automotor 4 A + portafusible cerrado | 1 | 4 juegos |
| Fusible lógico | 1,5 A + portafusible | 1 | 4 juegos |
| Diodo de carga | `1N5819` sobre avisador si el fabricante indica carga inductiva | 1 | 4 |
| Filtro de potencia | 470 µF/35 V + 100 µF/10 V + cerámicos 100 nF | 1 juego | 3 juegos |
| Bornes | Phoenix Contact MKDS o equivalentes 5,08 mm | 1 juego | 3 juegos |
| Placa | FR4 perforada ≥100×80 mm, 2 oz preferida | 1 | 3 |

Los TC4427 reciben los GPIO de 3,3 V y entregan gate a 5 V. Los canales R/G/B/W manejan la tira por masa y el quinto canal conmuta el avisador. Montar MOSFET, TVS y bornes lejos de la antena y del bus SPI.

## Mecánica y cableado

| Elemento | Especificación | Cantidad total |
|---|---|---:|
| Placa interna | Aluminio o FR4 de montaje, aproximadamente 300×220 mm | 2 |
| Riel DIN | 35 mm, tramo 200–250 mm | 2 |
| Perfil LED | Aluminio 12–17 mm con difusor opal de policarbonato | 4 m + 1 m repuesto |
| Escudo frontal | Policarbonato compacto UV, 6 mm, separado 10–15 mm del display | 2 + 1 recambio |
| Guardas de botones | Policarbonato 4–6 mm o aro/túnel impreso reforzado | 4 + 2 recambios |
| Radomo | Tubo/tapa de policarbonato no metálico, pared 2–3 mm | 3 + 1 recambio |
| Cable potencia | 2×0,75 mm² / 18 AWG flexible | 15 m |
| Cable LED común | 0,75 mm² / 18 AWG | 6 m |
| Cable canales/señal | 0,34 mm² / 22 AWG y 0,14 mm² / 26 AWG | 20 m de cada tipo |
| Terminales | Punteras, Faston aislados, termocontraíble y etiquetas | 1 surtido |
| Prensaestopas | M16/M20 IP68, con tapones para posiciones libres | 8 + repuestos |
| Tornillería | M3/M4 inoxidable, tuercas autofrenantes y separadores | 1 surtido |

## Distribución física

```text
PARTE SUPERIOR / FUERA DE LA CAJA
  [radomo: antena Molex]       separación mínima 80 mm de LED y potencia
  [perfil RGBW] [perfil RGBW]

FRENTE INCLINADO
  [escudo PC 6 mm]
  [pantalla]     [botón amarillo] [botón rosa]

INTERIOR, ZONA LÓGICA                 INTERIOR, ZONA POTENCIA
  ESP32-S3-1U                         entrada 24 V + fusible + TVS
  FRAM                                drivers TC4427 + MOSFET
  buck 5 V                            bornes LED/avisador
  SPI/I²C separados                   cableado 18/22 AWG

PARTE INFERIOR
  conector WEIPU 24 V     prensaestopas de servicio     drenaje protegido
```

No cruzar el coaxial de antena con la placa de potencia. Sujetar el U.FL con alivio mecánico sin colocar adhesivo sobre el conector. La pantalla y botones se montan detrás de piezas sacrificables; un impacto no debe transferirse directamente al PCB.

## Presupuesto de potencia por torre

| Carga | Supuesto máximo | Potencia | Corriente desde 24 V |
|---|---:|---:|---:|
| RGBW | 2 m × 24 W/m | 48 W | 2,00 A |
| Avisador | 24 V × 0,20 A | 4,8 W | 0,20 A |
| ESP32 + pantalla + FRAM | 5 V × 1,0 A, 90 % eficiencia | 5,6 W de entrada | 0,23 A |
| Botón iluminado y pérdidas | reserva | 2,4 W | 0,10 A |
| **Máximo calculado** | | **60,8 W** | **2,53 A** |
| **Con 25 % de margen** | | **76 W** | **3,17 A** |

La GST90A24 de 90 W/3,75 A deja margen suficiente. Limitar por firmware el RGBW a 80 % durante funcionamiento normal reduce calor y consumo; el cálculo conserva el caso de 100 %. No usar más de 2 m de la tira especificada por torre sin recalcular fuente, fusible, conector y sección de cable.

## Repuestos críticos y orden de compra

1. Comprar primero placas, antenas, pantallas, FRAM, fuente y 50 cm de tira para montar **un banco eléctrico**.
2. Confirmar SPI, radio, FRAM, temperatura y audio antes de comprar ambos gabinetes y mecanizarlos.
3. Comprar un controlador, pantalla, FRAM, fuente, conector y botón adicional como repuesto.
4. Recién después del ensayo de impactos cortar ventanas y fabricar los frentes definitivos.

Como referencia de disponibilidad argentina, Mercado Libre mostraba placas ESP32-S3 y pantallas ST7796S en julio de 2026, pero la mayoría de las placas publicadas no eran la variante `1U` de antena externa. [Listado ESP32-S3](https://listado.mercadolibre.com.ar/esp32-s3-devkitc-1), [listado de pantallas](https://listado.mercadolibre.com.ar/pantalla-tft-lcd-3.5-pulgadas). Para componentes exactos conviene consolidar un pedido internacional en Mouser/DigiKey y adquirir localmente gabinete, cableado, perfiles y protecciones.

## Bandas de costo

- Versión profesional, dos torres + pasarela + repuestos: **USD 1.100–1.600** equivalentes, antes de fabricación, flete e impuestos.
- Versión intermedia: **USD 450–750** equivalentes, conservando controlador, pantalla, fuente externa y arquitectura de radio.

La mayor diferencia proviene de gabinetes IK10, avisadores industriales, botones Sanwa, conectores IP68 y repuestos. No convertir a pesos como presupuesto fijo: actualizar cotizaciones el día de la compra.
