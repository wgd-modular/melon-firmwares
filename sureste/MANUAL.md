# Sureste para Melon

Sureste reúne sonidos del sur global y del este: Asia-Pacífico, África, Irán y Sudamérica.

Este firmware convierte el Melon en un instrumento con sonidos de Sureste organizados en familias. Cada familia es un instrumento amplio: P1 recorre su timbre de un extremo al otro. Hay seis familias: lamelófonos, gamelán, handpan, barras, cuerdas de caja y arpas y cítaras. Cada golpe toca una nota, y las notas anteriores siguen sonando mientras se apagan. Pueden sonar hasta cuatro notas a la vez. La versión en inglés está en [README.md](README.md).

## Controles

| Control | Qué hace |
|---|---|
| **IN1** | Toca una nota. |
| **IN2** | Toca la misma nota en otro punto de la familia: P1 desplazado entre 15 y 40 % del recorrido, hacia un lado u otro (rebota en los extremos, distinto en cada golpe). Algo más fuerte que IN1. |
| **P3 + CV** | La nota. El CV toca melodías (1V/oct) y P3 transpone. Las notas que ya suenan también siguen el CV (ver Glide con el CV). |
| **P1** | La posición dentro de la familia: cada extremo es un instrumento y entre ellos el timbre cambia de forma continua (ver Sonidos). Se lee en el momento de cada golpe. |
| **P2** | El largo de las notas. A la izquierda muy cortas, a la derecha largas. Cambia también las notas que ya están sonando. |
| **Botón corto** (menos de 2 segundos) | Pasa al sonido siguiente. El cambio ocurre 300 ms después de soltar, para dejar espacio al doble click. |
| **Botón largo** (2 segundos o más) | Vuelve al sonido anterior. Desde los 2 segundos el LED se pone blanco suave. |
| **Botón apretado y P3** | Elige la escala del sonido actual (ver Escalas). |
| **Doble click, con la segunda pulsación apretada, y P3** | Elige la tónica de todo el módulo (ver Escalas). |
| **OUT** | Salida de audio. |

La nota y la posición de P1 se toman en el momento de cada golpe.

## Sonidos

| # | Familia | Recorrido de P1, de izquierda a derecha | Escala de fábrica |
|---|---|---|---|
| 1 | Lamelófonos | Sanza, likembé, mbira | Equiheptatónica |
| 2 | Gamelán | Gamelán, campanas de Bali, cuencos | Slendro |
| 3 | Handpan | Handpan, handpan con gu | Kurd (menor) |
| 4 | Barras | Madera, marimba de Oaxaca, balafón, metal | Pentatónica mayor |
| 5 | Cuerdas de caja | Ronroco, charango, guitarrón | Pentatónica menor |
| 6 | Arpas y cítaras | Kora, koto, santur | Mayor |

Cada recorrido es continuo: las proporciones de los armónicos, la caja, el brillo del golpe y los demás rasgos de cada instrumento se mueven juntos entre un punto y el siguiente. La escala es una sola por familia y no cambia al mover P1 (se cambia con el botón apretado y P3). Después del sonido 6 viene el 1, y antes del 1 está el 6.

### Lamelófonos

| P1 | Cómo suena |
|---|---|
| Izquierda | Sanza de bambú: lengüetas de bambú en una caja de madera, apagada y con el "tuc" del dedo. Con IN2 despierta el zumbido de la membrana. |
| Centro | Likembé: lengüetas de metal, más brillante, con un zumbido de máquina. |
| Derecha | Mbira: lengüetas de metal con saturación y las latitas que suenan al golpear (en dos de cada tres notas; con IN2, siempre y más largas). |

### Gamelán

| P1 | Cómo suena |
|---|---|
| Izquierda | Gamelán: una nota con su pareja desafinada unos 4 Hz (el batido llamado ombak) y pocos armónicos, que se apagan rápido. |
| Centro | Campanas de Bali: más brillantes, con armónicos agudos y un batido de 6,5 Hz. Es el punto de mayor brillo del recorrido. |
| Derecha | Cuencos: cada modo suena como un par de frecuencias casi iguales y por eso la nota se mueve con un batido lento. Más oscuros y con la cola más larga en las notas graves. |

### Handpan

| P1 | Cómo suena |
|---|---|
| Izquierda | Handpan: acero afinado con su armónico y el golpe del dedo. |
| Derecha | Handpan con gu: se suma el cuerpo grave del gu (unos 60 Hz), con más batido y cola más larga. |

### Barras

| P1 | Cómo suena |
|---|---|
| Izquierda | Barra de madera: seca y corta, con golpe de mazo. |
| Centro izquierda | Marimba de Oaxaca: con caja resonante. |
| Centro derecha | Balafón: más brillante y de cola larga. |
| Derecha | Barra de metal: larga y brillante. |

### Cuerdas de caja

| P1 | Cómo suena |
|---|---|
| Izquierda | Ronroco: cuerdas dobles con octava, más grave y de cuerpo redondo. |
| Centro | Charango: más brillante, cuerdas agudas. |
| Derecha | Guitarrón: cuatro cuerdas al unísono, octavas y una tercera armónica; más brillante y con la fundamental recortada. |

### Arpas y cítaras

| P1 | Cómo suena |
|---|---|
| Izquierda | Kora: dos cuerdas por nota, cuerpo de calabaza. |
| Centro | Koto: más ataque y brillo, de cola más corta. |
| Derecha | Santur: cuatro cuerdas, muy brillante, con un halo de cuerdas simpáticas. |

## IN1 e IN2 al mismo tiempo

Si IN1 e IN2 llegan juntos suenan dos notas de la misma altura, una de cada entrada, como un rasgueo: la de IN2 entra entre 12 y 25 ms después (distinto en cada golpe) y con el timbre desplazado. Cada nota baja 3 dB en ese caso, para que la suma no sature.

Un ejemplo con un divisor de clock: la salida rápida a IN1 y la lenta a IN2. Así algunas notas se doblan con otra mirada del mismo instrumento.

## Glide con el CV

En las seis familias, una nota sigue el CV después del golpe. Un slew, un módulo de glide o un LFO en el CV dobla las notas que están sonando, hasta una octava por encima o por debajo de la altura del golpe. El cuerpo de cada instrumento y el sonido del golpe mantienen su propia altura, como en el instrumento real. En las cuerdas, una nota de la octava más grave puede no alcanzar la octava completa hacia abajo.

El golpe se ajusta a la escala, como siempre. Mientras la nota suena, su altura sigue el CV y es atraída hacia las notas de la escala: queda casi plana cerca de cada nota, se mueve más rápido entre dos y no da saltos. Con la escala libre (Libre) la nota sigue el CV exactamente. Con cualquier fuente de CV, como un secuenciador, un LFO o voltajes al azar, el resultado es un glide entre notas de la escala sin necesitar un cuantizador externo.

Mientras se elige una escala o una tónica con el botón apretado, y después hasta que P3 vuelve a su posición inicial, la nota queda donde estaba P3 al empezar la elección.

## Escalas

Cada familia tiene su escala, la misma que usa su instrumento en Sureste. Las notas que llegan por CV se ajustan a esa escala. Algunas escalas, como slendro, equiheptatónica y shur, tienen notas que no existen en el piano.

### Elegir la escala

Con el botón apretado, se gira P3 y la posición del pote elige entre 11 opciones. Las notas que suenan en ese momento ya usan la opción elegida, y el LED muestra el color de la opción elegida mientras el botón sigue apretado. Los colores están mezclados para que dos opciones vecinas no se parezcan: escala propia blanco, mayor rojo, menor cian, pentatónica mayor amarillo verdoso, pentatónica menor azul, Hirajoshi verde, Shur rosa, Slendro azul claro, equiheptatónica naranja, cromática violeta, libre verde lima. Al soltar el botón queda guardada para ese sonido. Cada sonido conserva su propia elección.

| Posición de P3 (de izquierda a derecha) | Opción |
|---|---|
| 1 | La escala propia del sonido (la de fábrica) |
| 2 | Mayor |
| 3 | Menor natural |
| 4 | Pentatónica mayor |
| 5 | Pentatónica menor |
| 6 | Hirajoshi |
| 7 | Shur |
| 8 | Slendro |
| 9 | Equiheptatónica |
| 10 | Cromática: las notas se ajustan a los semitonos (todas las notas del piano) |
| 11 | Libre: las notas siguen el CV sin ajuste, con cualquier altura intermedia. Sirve para deslizar la altura o para afinaciones propias |

La selección empieza cuando P3 se mueve un poco con el botón apretado. Una pulsación que no mueve P3 sigue siendo un cambio de sonido. Si hay un cable de CV conectado, el voltaje se suma a P3 y también mueve la selección: para elegir conviene dejar el CV quieto o desconectarlo.

Mientras eliges, la nota queda donde estaba P3 al empezar la elección. Al soltar el botón la nota sigue ahí, y P3 no la mueve hasta que lleves el pote de vuelta a esa posición (o la cruces). Desde ese momento P3 vuelve a fijar la nota. Esta recogida evita un salto de altura después de elegir.

### Elegir la tónica

La tónica es la nota de partida de las escalas (Do, Do#, Re… hasta Si). Vale para todo el módulo. Se hace un doble click (dos pulsaciones con menos de 300 ms entre ellas), se deja apretada la segunda y se gira P3, que elige entre las 12 tónicas. El LED muestra un color más pálido para cada tónica, también mezclados para que dos vecinas no se parezcan: Do rojo, Do♯ azul claro, Re amarillo, Re♯ violeta, Mi verde, Fa rosa, Fa♯ cian, Sol naranja, Sol♯ azul, La verde lima, La♯ magenta, Si verde agua. Si P3 no se mueve, la tónica queda como estaba. Solo afecta a los modos de escala: en cromática y libre no tiene efecto.

## Cómo suena cada golpe

### Notas a la vez

| Situación | Qué pasa |
|---|---|
| Hasta 4 notas | Cada nota sigue sonando hasta el final de su cola. |
| Llega una quinta nota | La nota más antigua se apaga con un fundido de unos 3,5 ms. |
| Golpes muy rápidos | Si el módulo no alcanza a preparar la nota, ese golpe no suena. Con ritmos normales casi no ocurre. |

### Variación orgánica

En todos los sonidos, cada golpe cambia un poco, así dos golpes iguales no suenan idénticos. En las cuerdas, que vuelven con sus familias, varían además el punto de pulsación y la uña o yema.

| Qué varía | Cuánto |
|---|---|
| Timbre del golpe | ±8 % |
| Nivel | 0 a −2 dB |
| Balance de armónicos o parciales | ±20 % |
| Momento de entrada | 0 a 3 ms de retraso |

El retraso del rasgueo se suma a este momento de entrada.

## LED

Para quien tiene el LED RGB del Melon conectado. Sin él, el módulo funciona igual.

| El LED muestra | Cuándo |
|---|---|
| Color de la familia | Siempre, tenue en reposo: lamelófonos amarillo, gamelán magenta, handpan celeste, barras café, cuerdas de caja ámbar, arpas y cítaras rojo. |
| Destello del color | En cada golpe. Después el brillo sigue el nivel de la salida y se apaga con la cola de las notas. |
| Blanco, 1 parpadeo | Se cambió de familia (siguiente o anterior). |
| Blanco suave | Botón apretado 2 s o más: al soltar, familia anterior. |
| Color de la opción | Botón apretado con P3 en movimiento: cada escala tiene su color. |
| Color pálido | Doble click con la segunda pulsación apretada: cada tónica tiene su color. |

## Memoria

El módulo recuerda la familia, la escala de cada familia y la tónica al apagarlo.

## Cargar el firmware

1. Saca el Melon del rack o desconecta su alimentación. No conectes USB y rack al mismo tiempo.
2. Mantén apretado el botón **B** de la placa y conecta el cable USB al computador.
3. Aparece un disco nuevo. Copia ahí el archivo `sureste.uf2`.
4. La placa se reinicia sola con el firmware nuevo.

## Créditos

Sonidos del banco de Sureste, de Joaquín Contreras Soto. Módulo Melon de wgd modular, basado en el MOD2 de HAGIWO. La salida de audio parte del firmware String Mouth, de s0ca.

## Licencia

MIT, ver [LICENSE](LICENSE). Los créditos y licencias de terceros están en [NOTICE.md](NOTICE.md).
