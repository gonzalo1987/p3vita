# El oráculo: comprobar contra el código del juego

Para saber si una parte de la simulación se comporta exactamente como el
original no hace falta jugar: se puede ejecutar **solo la función del juego**
que interesa dentro de un emulador de CPU ([Unicorn](https://www.unicorn-engine.org/))
y comparar sus resultados con los de p3vita.

- Solo se emula la CPU x86 con las secciones de `Patrician3.exe` en memoria; no
  se carga Windows ni ninguna DLL, no se abre ninguna ventana y no se toca el
  sistema. Si el código intenta salir de la función (por ejemplo, llamando a
  una importación), la emulación se aborta.
- Se prepara en memoria emulada lo que la función lee (una ciudad, una tabla
  global...), se la llama con su convención y se lee el resultado.
- La FPU se pone a 53 bits de precisión (palabra de control 0x27F), como la deja
  el runtime de MSVC al arrancar el juego (`_controlfp(_PC_53, _MCW_PC)` en
  0x63EF71); el juego no la vuelve a cambiar. Con 64 bits, algunos precios en la
  frontera entre dos enteros salen distintos.

## Precios

`tools/oracle/price_oracle.py` llama a `get_buy_price` (0x52E430, `stdcall`:
mercancía, índice de ciudad, cantidad) y `get_sell_price` (0x52E1D0, `thiscall`
con el objeto 0x6DE3D8, cuyo float en +0x64 es el factor de dificultad) con una
ciudad de prueba: existencias en +0x4, umbrales en +0x4F0, mercado en la bandera
0x100 de +0x76C y la mercancía con recargo en el byte +0x6F0.

```sh
python3 -m pip install --user unicorn
python3 tools/oracle/price_oracle.py <ruta>/Patrician3.exe 20000 /tmp/casos.csv
build/tools/oracle/compare_prices /tmp/casos.csv
```

Resultado: los 20 000 casos que genera este script (umbrales aleatorios)
salen idénticos al entero, y también otros 20 000 hechos con los umbrales reales
de las 24 ciudades de `missav/1.pat`; cubren todas las mercancías, las tres
dificultades, ciudades sin mercado, mercancía con recargo, compras mayores que
las existencias y almacenes con menos de una unidad. `tests/prices_test.cpp` guarda una selección de esos casos para
no depender del ejecutable.

### Lo que el código del juego añade a P3Modding

- El precio es un entero: el resultado se **trunca** (`__ftol`), no se redondea.
- Las cuentas se hacen en float de 32 bits: el factor de cada tramo es una recta
  sobre la posición absoluta (`pendiente · (inferior + superior) / 2 + ordenada`)
  y se acumula `cantidad · factor` tramo a tramo; el precio base se multiplica
  al final.
- Comprar: hace falta al menos una unidad en el almacén (200, o 2000 para las
  mercancías por cargas); lo que se pida por encima de las existencias se cobra
  al factor 4,0; si la mercancía es la del byte +0x6F0 de la ciudad, el precio
  se multiplica por 1,15 (0x673A7C). Las partidas de `missav/` tienen 0xFF
  (ninguna) en todas las ciudades.
- Vender: se ajustan a 0 las existencias negativas; con cantidad < 1, 0.
- Sin la bandera de mercado (0x100), ambas devuelven 0.

## Partidas y comercio

`tools/oracle/save_oracle.py` hace lo mismo con una partida entera: carga en
memoria emulada el mundo (0x52FB60) y los barcos (0x504230) de una partida ya
descomprimida con el propio código del juego y vuelca, tal como quedan en
memoria, las ciudades (existencias y umbrales de precio), los comerciantes, las
oficinas y los barcos. Después ejecuta compras y ventas aleatorias con los
manejadores de las operaciones 0x02 y 0x01 (0x537450 y 0x537340) sobre los
barcos atracados de todos los comerciantes, cambiando a veces el dinero del
comerciante y la dificultad, y anota el resultado de cada una.
`tools/oracle/compare_save.cpp` lee la misma partida con `src/p3data`, repite
las operaciones con `src/p3data/trade.cpp` y compara campo a campo; el precio
medio de la carga, bit a bit.

Para que el código de carga corra fuera del juego, el script sustituye
`operator new`/`delete` por un montón propio, pone un puntero falso en
0x6DF2E0 (si no, el constructor del comerciante abre
`scripts/Expeditionen.dat`), crea los nodos centinela de las 15 `std::list`
del mundo (que no se ha construido) y salta dos funciones que no leen nada del
fichero: la matriz de distancias entre ciudades (0x4482C0) y el cálculo de la
ruta de un barco por el mar (0x445010).

```sh
build/tools/p3save/p3save p2arch0_eng.cpr missav/1.pat raw /tmp/1.raw
python3 tools/oracle/save_oracle.py <ruta>/Patrician3.exe /tmp/1.raw /tmp/1.csv 2000
build/tools/oracle/compare_save /tmp/1.raw /tmp/1.csv
```

Resultado: en las 12 partidas v0x82 de `missav/` (`1`–`7.pat` y `tut0`–`tut4.pat`)
coinciden todos los registros (dificultad del comercio, ciudades con sus 96
umbrales, comerciantes, oficinas y barcos) y 24 000 compras y ventas: cantidad, precio, dinero,
existencias, carga, precio medio, bodega ocupada y equipo.

Con `--navdata` (una carpeta con `navdata/` y `scripts/StadtDaten.ini`,
sacados con `cprtool extract`), el script crea además el objeto de navegación
del juego, deja que calcule las rutas entre ciudades al cargar y las vuelca;
`compare_save`, con el archivo CPR como tercer argumento, las compara con
`src/p3data/navigation.cpp`. Resultado: las 6633 rutas de las 12 partidas,
idénticas punto a punto. Así se encontraron, por ejemplo, que las distancias
van en 16.16 y que la visión directa recorre la línea desde el segundo punto.

```sh
build/tools/cprtool/cprtool extract p2arch0_eng.cpr /tmp/datos navdata
build/tools/cprtool/cprtool extract p2arch0_eng.cpr /tmp/datos stadtdaten
python3 tools/oracle/save_oracle.py <ruta>/Patrician3.exe /tmp/1.raw /tmp/1.csv 200 --navdata /tmp/datos
build/tools/oracle/compare_save /tmp/1.raw /tmp/1.csv p2arch0_eng.cpr
```

Esta comparación encontró algo que el oráculo de precios no podía ver: el
juego recalcula los umbrales de precio al cargar cada ciudad y no usa los
guardados (ver [formats/savegame.md](formats/savegame.md), §4.1). Con los
guardados, las compras de ladrillos de cuatro partidas salían más baratas que
en el juego.

## Navegación

`tools/oracle/sail_oracle.py` carga la partida con navegación (como
`save_oracle.py --navdata`) y hace pasar el tiempo con el código del juego:
en cada tick sube el tick del mundo, recalcula la fecha al empezar el día
(0x5310D0) y llama a la actualización de barcos (0x506720) entera. Para que
corra fuera del juego, unos ganchos en los dos saltos por estado de la
función dejan pasar solo los estados que reproduce `src/p3data/sailing.cpp`
(en puerto: 1, 2, 3 y el 0 de los barcos de jugadores humanos; en el mar,
0x0F) y saltan el bucle de los convoyes. Las llamadas a la interfaz, a la
escena del puerto y a la cola de mensajes se cambian por funciones vacías, y
también las decisiones de la IA (pedir una ruta, buscar otro puerto, la ruta
automática), que quedan anotadas. Cada 24 ticks de media da una orden de
zarpar (operación 0x00, 0x537670) a un barco al azar de un comerciante que no
va en convoy ni está en los estados 6 u 8, hacia una ciudad o, una de cada
diez, hacia un punto de agua del mar. Vuelca cada N ticks y tras cada orden el
estado de movimiento de todos los barcos, sus rutas cuando cambian, las
cabezas de las dos listas y la mercancía en camino de cada ciudad.
`tools/oracle/compare_sail.cpp` repite los mismos ticks y órdenes con
`src/p3data` y compara.

```sh
python3 tools/oracle/sail_oracle.py <ruta>/Patrician3.exe /tmp/1.raw /tmp/datos /tmp/1-nav.csv 8192 32
build/tools/oracle/compare_sail p2arch0_eng.cpr /tmp/1.raw /tmp/1-nav.csv
```

Resultado: en las 12 partidas v0x82, 32 días de juego (8192 ticks) en cada
una, con 4065 órdenes de zarpar (415 hacia el mar), 0 diferencias en 426 316
estados de barco, 4626 rutas y las listas y la mercancía en camino. Por el
camino pasan unas 1900 salidas de puerto, 2400 llegadas, 80 barcos que dan la
vuelta al entrar o al salir y 200 que se quedan en el mar al final de su
ruta. No ha habido hundimientos ni puertos bloqueados. Así se encontraron,
por ejemplo, que la orden a un barco de un convoy o del estado 6 sigue otro
camino y que, si el punto de destino no tiene agua cerca, el juego lee fuera
de su tabla de ciudades al salir del puerto (ver
[formats/navigation.md](formats/navigation.md), §6).

## Ciudades

El tick de ciudad (0x51BA10) son unas 9000 instrucciones repartidas en más de
cien funciones, y toca casi todo el struct town (muchos campos sin nombre), las
oficinas, los comerciantes y algunos barcos. Para compararlo entero, p3vita
guarda esos objetos con la misma disposición que en memoria
(`src/p3data/game_memory.hpp`) y la comparación es byte a byte.

`tools/oracle/town_oracle.py` carga la partida como el juego (además de lo de
`save_oracle.py`: los ajustes en `*0x6CC3E8`, 0x5348B0, el jugador en
0x6DFC14, la dificultad del comercio y las tres secciones que siguen a los
barcos, con la cola de eventos) y hace pasar los días con la fecha y los ticks
de ciudad del juego. `rand` se lleva fuera, con el generador de MSVC y semilla
1 (el estado es por hilo); se saltan la interfaz (0x548CA0, 0x4D6530,
0x613920, y al cargar la tabla de textos 0x511270), y las operaciones que se
encolan (0x54AA70) se anotan sin ejecutarlas. Cada vez que se entra en una de
las funciones pedidas guarda el estado de antes y el de después: copias de la
memoria por regiones (globales, ciudades, oficinas, comerciantes, barcos,
capitanes, registros del mundo, asedios, cola de eventos, registros de
edificio, rejillas y nodos de cada ciudad, `rand`) como diferencias, y `esp`
para resolver punteros a la pila del llamador. Se pueden grabar a la vez
funciones que se llaman entre sí.

`tools/oracle/tick_probe.cpp` repite cada llamada con su traducción
(`src/p3data/town_tick`, registradas en `tools/oracle/probes_*.cpp`) y
compara todo, también eax y las operaciones encoladas:

- por omisión, cada llamada parte del estado del juego justo antes de ella;
- `--continuo`: p3vita evoluciona solo desde el principio (con 51ba10);
- `--carga partida.raw`: compara el estado del juego recién cargada la partida
  con lo que lee `src/p3data/savegame.cpp`; con `--continuo`, la simulación
  parte de esa lectura.

```sh
scripts/tick-probe.sh 527d40,51c830 8            # 8 días en las 12 partidas
python3 tools/oracle/town_oracle.py <exe> /tmp/1.raw /tmp/1.probe 60 51ba10
build/tools/oracle/tick_probe /tmp/1.probe --continuo --carga /tmp/1.raw
```

Resultado: 0 diferencias en cada una de las funciones traducidas (las de
las seis partes, de 8 a 96 días en las 12 partidas, y con estados retocados
para recorrer ramas que las partidas no recorren), en la carga de las 12
partidas y en el tick de ciudad entero partiendo de la partida que lee
p3vita: 60 días en las 12 partidas y 240 días en `1.pat`, `3.pat` y
`tut2.pat` (23 040 ticks de ciudad). Por el camino se encontraron, por
ejemplo, los 11 movimientos de dinero de la ciudad (el fichero guarda 0x2C
bytes y no 0x28), que las operaciones encoladas son de 0x14 bytes y que la
cola de eventos de la partida decide si la ciudad avisa de sus obras. Ver
[formats/town_tick.md](formats/town_tick.md).

## El mundo entero: ciudades, barcos y la IA

Con `--barcos DATOS` (la carpeta de `--navdata`), `town_oracle.py` hace en
cada tick lo que reproduce p3vita de `advance_time`: la fecha, el tick de
ciudad, la actualización de barcos del juego (0x506720) con los estados en
puerto 0 a 5 (también las decisiones de los barcos de la IA, 0x518B80) y en el
mar el 0x0F, sin convoyes en el mar, piratas ni encuentros, y al final del
tick ejecuta las órdenes de zarpar encoladas (0x537670). `--sin-ia` deja los
barcos como en `sail_oracle.py`. Con los barcos ya como memoria del juego, la
comparación es del barco entero salvo el puntero de la ruta.

`tick_probe --continuo --carga partida.raw --cpr p2arch0_eng.cpr` repite una
grabación de `51ba10,506720,537670` partiendo de la partida que lee p3vita:
el mundo entero tick a tick (`Sailing` y `advance_game_tick`).

```sh
python3 tools/oracle/town_oracle.py <exe> /tmp/1.raw /tmp/1-w.probe 60 51ba10,506720,537670 --barcos /tmp/datos
build/tools/oracle/tick_probe /tmp/1-w.probe --continuo --carga /tmp/1.raw --cpr p2arch0_eng.cpr
```

Resultado: 0 diferencias byte a byte en las 12 partidas v0x82 durante 60
días (15 360 actualizaciones de barcos y unos 1440 ticks de ciudad por
partida), con los barcos de la IA comerciando, eligiendo destino, yendo al
astillero y formando convoyes. Sin la IA (`--sin-ia`, y `tick_probe
--sin-ia`), también 0 en 32 días; el oráculo de navegación de antes sigue en
0 con `Sailing::set_ai(false)`.

Las funciones de la IA se comprobaron también una a una (grabando con
`P3_SHIPS=/tmp/datos scripts/tick-probe.sh ...`) y con estados retocados al
azar para las ramas que las partidas no recorren. Así se encontraron, por
ejemplo, que el juego exige el casco por encima del 20 % solo a los barcos
con capitán (p3vita lo tenía al revés), que la IA crea convoyes en puerto, los
avisos a la interfaz que pone cada estado y la lista de barcos ordenada por x.

## Convoyes

`town_oracle.py --barcos` ejecuta ahora también el recorrido de los convoyes
de 0x506720 (`--sin-convoyes` lo salta, como antes). Los convoyes de los
piratas se quedan quietos: en el salto por estado (0x50719D) pasan al
siguiente, porque sus ataques acaban en batallas (0x50BC40 → 0x605420) que
el emulador no puede ejecutar (se descubrió al dejarlos: la emulación se
caía en 7 de las 12 partidas). Tampoco se ejecutan los encuentros del final
(0x5053C0). Las grabaciones llevan una región `Q` con la ruta de cada barco
que tiene (en el juego, [+0x24] es un puntero), que tick_probe reconstruye y
compara: así las funciones que mueven barcos por su ruta se comprueban una a
una. Con `--cpr`, tick_probe crea la navegación (`Sailing`) también para las
llamadas sueltas, y las sondas la tienen en `probe_sailing()`.

Las funciones de los convoyes (0x502110 y lo que cuelga, 0x5017F0, 0x509F80,
0x50A580, 0x50A3D0, 0x501EB0, 0x503B50...) se tradujeron en tres partes, cada
una comprobada sola en las 12 partidas (de 8 a 150 días) y con convoyes,
barcos y ciudades cambiados al azar para las ramas que no salen; el
recorrido, al juntarlas. Resultado del mundo entero (ciudades, barcos, IA,
convoyes y órdenes de zarpar) partiendo de la partida que lee p3vita: **0
diferencias byte a byte en las 12 partidas durante 60 días**, comparando
también las rutas. Por el camino apareció que p3vita no leía los 15 objetos
del mundo de [+0xB10] (0x52BBE0), que usa 0x534F10 para las operaciones
que encola un convoy al zarpar: la comparación de la carga no los miraba
porque solo compara los globales que llena el lector.

El tick de los comerciantes (0x4F7BB0) también está en el oráculo del
mundo (`--sin-comerciantes` lo salta); para repetir con tick_probe
`--continuo` hay que grabar `4f7bb0` con el resto. Traducido
([formats/town_tick.md](formats/town_tick.md) §9), el mundo entero con
ciudades, comerciantes, barcos, IA y convoyes sale idéntico al juego, **0
diferencias en las 12 partidas durante 60 días**:

```sh
python3 tools/oracle/town_oracle.py <exe> /tmp/1.raw /tmp/1-w.probe 60 51ba10,4f7bb0,506720,537670 --barcos /tmp/datos
build/tools/oracle/tick_probe /tmp/1-w.probe --continuo --carga /tmp/1.raw --cpr p2arch0_eng.cpr
```

El oráculo de partidas (`compare_save`) compara ahora, después de cada
compra y venta, las estadísticas del comerciante (ventas [0x49C], compras
[0x4A0]) y su reputación en la ciudad: 0 diferencias en las 24 000
operaciones de las 12 partidas.

## El resto de advance_time

Con `--barcos`, el oráculo del mundo hace ahora por omisión todo el resto de
advance_time (`--sin-resto` lo quita; `--resto PIEZAS`, de
`5315c0,535450,52d7d0,6349f0,4d85c0,633a90`, solo las pedidas): lo diario,
las tareas programadas, los 15 objetos del mundo, los asedios y la cola de
eventos, en el orden del juego
(ver [formats/world_tick.md](formats/world_tick.md)); las operaciones
encoladas se ejecutan al final del tick. Con `--cpr` crea con el código del
juego lo que la cola de eventos necesita: el objeto de los nombres
(`scripts/Namen*.txt`), la tabla entera de `StadtDaten.ini` y
`Expeditionen.dat` (p3vita, con `load_game_scripts`). Las grabaciones llevan
los ejércitos sitiadores y las listas de los asedios (regiones `Ji`, `Ui`,
`Li`, `Hi`), y la carga de las 12 partidas compara ya los asedios: 0
diferencias. Resultado: el mundo entero con lo diario, las tareas, los
objetos del mundo y los asedios, idéntico 30 días en las 12 partidas.

La cola de eventos se tradujo en dos tandas (la segunda, en cuatro grupos
de tipos, cada uno con su agente y comprobado función a función en las 12
partidas y 60 días, más unos pocos estados retocados por rama). Para ella
la grabación lleva también el buzón de avisos (región `B`, *0x6DD730) y los
5 objetos de los piratas (`Z0..Z4`, *[0x6DD7AC + 4·i]) y la lista de encargos
de cada uno de los 15 objetos del mundo (`F0..F14`), y p3vita los lee de la
partida. Con todo junto salía igual en 11 de las 12; tut3 se separaba el día
18 en la llegada de una expedición (evento 0x12, 0x4E6B4A–0x4E79F1), que se
tradujo después. Resultado, el mundo entero con todas las piezas (las que el
oráculo hace por omisión):

```sh
python3 tools/oracle/town_oracle.py <exe> /tmp/1.raw /tmp/1-w.probe 60   51ba10,4f7bb0,506720,537670,5315c0,535450,52d7d0,6349f0,633a90,4d85c0 --barcos /tmp/datos --cpr p2arch0_eng.cpr
build/tools/oracle/tick_probe /tmp/1-w.probe --continuo --carga /tmp/1.raw --cpr p2arch0_eng.cpr
```

**0 diferencias en las 12 partidas durante 60 días** (unos 56 minutos con
las 12 en paralelo), y la carga, también en 0.

## Las operaciones encoladas y la candidatura a Gobernador

El oráculo del mundo ejecuta ahora al final de cada tick las operaciones
encoladas con el ejecutor del juego (0x535760, ver
[formats/world_tick.md](formats/world_tick.md) §7), en su orden, las de los
códigos de `--operaciones` (por omisión `0,12,1e,1f,22,23,24,27,3b,46,4b,78,79,7a,7b,85,86`:
zarpar, construir con sus materiales y murallas, los encargos de la Hansa y
el alcalde de una ciudad nueva); las demás se siguen descartando, como en
p3vita
(`run_operation`, `simulation.cpp`). El ejecutor se llama por un trampolín
que le deja en la pila los 0x14 bytes de la operación y la marca «P3OP», así
que al grabar `535760` tick_probe repite cada operación (sonda en
`probes_alderman.cpp`). El juego también llama a 0x535760 desde dentro (el
evento 0x03, los barcos), con la operación en su pila: esas muestras no
llevan la marca y tick_probe las salta («llamadas saltadas»); las repite la
sonda de la función que las contiene. Para el mundo entero con `--continuo`
se graba `535760` en vez de `537670` (las dos a la vez repetirían la orden de
zarpar; tick_probe lo rechaza):

```sh
python3 tools/oracle/town_oracle.py <exe> /tmp/1.raw /tmp/1-w.probe 60   51ba10,4f7bb0,506720,535760,5315c0,535450,52d7d0,6349f0,633a90,4d85c0 --barcos /tmp/datos --cpr p2arch0_eng.cpr
build/tools/oracle/tick_probe /tmp/1-w.probe --continuo --carga /tmp/1.raw --cpr p2arch0_eng.cpr
```

Resultado con el ejecutor: el mundo entero sin retocar, 0 diferencias en las
12 partidas durante 7 días (los 60 no caben en una ejecución en primer
plano; en las partidas no sale ninguna 0x85 ni 0x86, así que lo único nuevo
es que la orden de zarpar pasa por el ejecutor).

**Estados retocados.** `tools/oracle/retouch.py` graba como el oráculo del
mundo partiendo de la partida cambiada tras la carga por un escenario, y
tick_probe repite cada llamada desde el estado del juego (sin `--continuo`
ni `--carga`: p3vita no conoce el retoque). Los escenarios de la candidatura
a Gobernador (un alcalde con 120 de reputación, que las partidas no tienen
en 60 días; ver la cabecera del script) se comprobaron grabando
`4f7bb0,5326e0,535760,4d85c0` durante 3 días:

| Escenario | Partidas | Resultado |
|-|-|-|
| `candidato` (un alcalde de la IA) | las 12 | 0 diferencias: la candidatura, sus 5–6 operaciones, el tick de los comerciantes y la cola de eventos (con los encargos nuevos) |
| `jugador` (el jugador humano) | 1, 3 | 0 diferencias |
| `dos_candidatos` (la segunda candidatura no crea nada) | 1, 5 | 0 diferencias |
| `sin_carretera` (sin encargo de carretera) | 1 | 0 diferencias |
| `encargos_viejos` (la 0x86 anula uno guardado y salta el que tiene comerciante) | 2 | 0 diferencias, sin grabar 4d85c0: el encargo con comerciante pasa por la parte del evento 0x32 que aún falta |

Por el camino apareció que el plazo del encargo de la carretera lee la
tabla de los meses (0x672D78) hasta la entrada 129: p3vita lleva copiados
esos 130 valores del ejecutable.


## Los encargos de la Hansa

El evento 0x32 con comerciante y las operaciones 0x4B y 0x3B
([formats/world_tick.md](formats/world_tick.md) §8) se comprobaron con más
escenarios de `retouch.py`. Estos hacen candidato a un comerciante con el
código del juego al cargar (la candidatura y sus operaciones, sin grabar) y
colocan cada encargo en una rama; graban `535760` y `4d85c0` (con
`51ba10` el de las obras de la carretera). Cuando hace falta un barco quieto
o un barco navegando junto a la guarida, el escenario mueve la guarida (su
posición en la tabla de StadtDaten.ini, en los globales) y no el barco, y
puede hacer pasar el mundo sin grabar hasta el tick anterior al encargo.

| Escenarios | Partidas | Resultado |
|-|-|-|
| `encargo_nuevo`, `encargo_cumplido`, `encargo_vencido`, `barco_perdido`, `jugador_coge`, `jugador_vencido` (lo común y los tipos 2 y 4, la operación 0x4B) | 1, 3 | 0 diferencias |
| `carretera_ia`, `carretera_tramos`, `carretera_ultimo`, `carretera_obra`, `carretera_hecha`, `jugador_carretera_vencida`, `jugador_materiales` (el tipo 1 y la operación 0x3B) | 1, 3 (`carretera_ultimo` también 5 y tut2) | 0 diferencias, también en las ciudades (rejilla, registros, obras) |
| `guarida_lejos`, `guarida_cerca`, `guarida_rondando`, `guarida_hecha`, `guarida_fallida` (el tipo 3 sin el ataque) | 3, 5 | 0 diferencias, también en los barcos piratas nuevos |
| `fundar` (el tipo 0: la ciudad nueva) | 1, 3 | 0 diferencias en la fundación (0x4EBF54 con 0x531D50 entero) y en cada pieza suelta, y en los 6 días siguientes grabando todo el mundo (los ticks de la ciudad nueva, su asedio, su muralla con el evento 0x39) |
| `fundar_aceite` (la máscara de cuando falta aceite: el nodo de 0x5462F0) | 1, 3 | 0 diferencias grabando `4ebf54` (2 días) y `51ba10,4d85c0,535760` (4 días: los ticks de la ciudad nueva ya trabajan con el nodo) |

Para fundar una ciudad el oráculo lee del archivo como el juego
(`Archiver.dll`: `arc_CreateFile`, `arc_FileLength`, `arc_Read` y
`arc_ReleaseFile`, desde DATOS o `--cpr`), y tick_probe da a las sondas las
plantillas de mapa (`SaveGame::town_templates`). El registro que recibe
0x531D50 está en la pila del juego, fuera de lo que graba el oráculo: se
comprueba entero grabando 0x4EBF54.

No se puede comprobar el ataque a la guarida (un barco justo en ella:
empieza una batalla).

**El desarrollo de la ciudad nueva** (evento 0x2F, 0x4EA0D4, y la operación
0x46, 0x535FD6; [formats/world_tick.md](formats/world_tick.md) §8). El
evento llega a los 180 días de fundar, así que los escenarios lo adelantan
al tick siguiente: lo desenganchan de la cola, lo ponen en cabeza y lo
colocan con 0x4D8DD0 del juego (o, en una ciudad que ya existe, lo crean con
0x4D8CF0), con las fases y los bits de [0x76C] de cada rama. Los cuatro
primeros fundan antes la ciudad sin grabar (`fundar` y el mundo hasta que
0x4EBF54 la crea); los otros dos usan ciudades de la partida de más de 1000
habitantes, que ya tienen muralla. La muralla (0x5252F0) se dirige con los
puntos de muralla [0x7B0 + 2·i] (0x4FCFE0), que solo cuentan sin piezas de
muralla pendientes ([0x766]): en la partida 3 todas las ciudades tienen, así
que allí no sale 0xFF. Graban `4d85c0,535760`; la rama tomada se ve en el
tick al que vuelve el evento (`retouch.py` lo escribe al final):

| Escenario | Días | Ramas | Partidas | Resultado |
|-|-|-|-|-|
| `nueva_sin_marca` | 2 | sin el bit 1 de [0x76C]: 21 días | 1, 3 | 0 diferencias |
| `nueva_alcalde_ia` | 2 | el fundador, de la IA, es su alcalde: su oficina (0x5308A0) y la fase 1; después la bandera 0x80 (4 pobres más) y menos de 500 habitantes: 28 días | 1, 3 | 0 diferencias |
| `nueva_alcalde_humano` | 2 | el jugador de alcalde: sin oficina; después 699 habitantes: 0x88DB − 35 · 699 ticks | 1, 3 | 0 diferencias |
| `nueva_sin_alcalde` | 16 | la operación 0x46 (el comerciante 23, el de la IA con más rango que no es alcalde; en la partida 1 con rango 2, entra por la marca 0xBADEAFFE), que el ejecutor ejecuta; a los 14 días, su oficina | 1, 3 | 0 diferencias |
| `poblada` | 3 | muralla 2 (partida 1, retocada) o 1 (partida 3): el mercado, a los 5 ticks la fase 2 y al día el prestamista (0x51FAB0 con 0x25); 0xFF: 28 días; 0 con un tramo de la ciudad en obras (el último de 1 o de 3): 14 días; 0 sin él: el mercado y 28 días | 1, 3 | 0 diferencias |
| `rica` | 2 | la fase 2 con el prestamista (bit 0x800): fase 3 y 21 días; sin él y 3 · 400 + 300 = 1500, que no pasa: 28 días | 1, 3 | 0 diferencias |

El mundo sin retocar, con la 0x46 entre las operaciones del oráculo: 0
diferencias en las 12 partidas durante 7 días.

## Las obras: la operación 0x22

Construir (0x53CE30 y lo que cuelga: 0x521900, la rejilla de `grid.cpp`,
las torres 0x523830) se comprobó función a función con el oráculo
ejecutando la 0x22 y grabando la función (`re/emu/sesion5/ops22.sh DÍAS
FUNCIONES`, fuera del repositorio: `town_oracle.py --operaciones
0,3b,46,4b,85,86,22` en las 12 partidas y `tick_probe` llamada a llamada):

| Funciones | Días | Llamadas | Resultado |
|-|-|-|-|
| 0x4FB9C0 (poner un edificio en la rejilla, con sus calles) y 0x4FCBD0 (si el solar vale) | 30 | 260 y 137 | 0 diferencias |
| 0x521900 (el edificio entero: registro, materiales de la oficina y los barcos, pago, reputación) | 30 | 137 | 0 diferencias |
| 0x523830 (las torres) | 30 | 35 | 0 diferencias |

Después, con la 0x22 entre las operaciones por omisión (en p3vita y en el
oráculo), el mundo entero sin retocar: 0 diferencias en las 12 partidas
durante 7 días (`world.sh 7`). No salen en las partidas: 0x523D70 (tipos
0x34 y 0x35), el almacén de un comerciante (0x4FF2D0, por reescribir), los
edificios 0x22, 0x29, 0x2A, 0x2B y 0x2C pagados por un comerciante, ni
construir sin oficina (0x4F5450).

Con los materiales (0x27) y las murallas (0x23) también entre las de por
omisión: el mundo entero sin retocar, 0 diferencias en las 12 partidas
durante 7 días (la 0x27 no sale en ellas), y el escenario `fundar` 40 días
grabando `535760,51ba10,4d85c0` (la ciudad nueva pide materiales, los recibe
y levanta su primer edificio municipal): 0 diferencias en las partidas 1 y 3
(85 operaciones, 1998 ticks de ciudad).

Las murallas (la operación 0x24, 0x522C70 con 0x51F3A0 y la rejilla):
llamada a llamada con `ops22.sh 30 522c70` (`OPS` con la 0x24), 4154
llamadas iguales en 30 días de las 12 partidas, entre ellas el cierre de la
muralla de la ciudad 16 de la partida 5. Con la 0x24 entre las de por
omisión, el mundo entero sin retocar, 0 diferencias en las 12 partidas
durante 7 días; y `fundar` 420 días grabando `535760` (partida 1): las 756
operaciones de la ciudad nueva y de las demás, iguales al juego (la ciudad
nueva levanta sus edificios municipales, acaba su muralla y empieza a
crecer: 272 habitantes).

**Qué operaciones cambian el mundo.** `re/emu/sesion5/opsdiff.sh PARTIDA
DÍAS` hace pasar el mundo del oráculo (sin grabar) con las operaciones que
reproduce p3vita y con cada una de las demás añadida, y compara cada día una
huella de cada región: en las partidas 1, 3 y 5 y 20 días cambian el mundo
la 0x7B, 0x78, 0x79, 0x7A, 0x1E, 0x1F, 0x12 y 0x64 (la 0x8E para el
emulador). Con la 0x79, la 0x7A y la 0x7B reescritas y entre las de por
omisión: el mundo entero, 0 diferencias en las 12 partidas durante 7 días.
La 0x1E (expediciones) salía distinta en la partida 2 porque `set_sail` no
hacía la rama de convoy de 0x537670; con ella reescrita, la 0x1E y la 0x1F
entre las de por omisión: el mundo entero, 0 diferencias en las 12 partidas
durante 7 días.
Con la 0x12 (capitanes) y la 0x78 (un barco nuevo) también: el mundo
entero, 0 diferencias en las 12 partidas durante 7 días.
La 0x64 (los robos en las oficinas del jugador, con el evento 0x33) sale
poco sola (en 20 días, una vez en las partidas 4 y 5, con el evento unos 8
días después). El escenario `robo` de `retouch.py` la encola dos veces al
final del primer tick con eventos a 16 y 32 ticks, uno en la oficina del
jugador con más mercancía y otro en una ciudad donde no tiene oficina
(`ret2f.sh robo:1`, grabando `535760` y `4d85c0`): 0 diferencias en las
partidas 1 a 7. Y entre las de por omisión, el mundo entero, 0 diferencias
en las 12 partidas durante 7 días.
La 0x8E (asedios) paraba el emulador: 0x629C60 lee la ciudad que se ve
([*0x6E51AC + 0xC324]). El oráculo salta ahí y en la ventana al jugador
(`EVENT_JUMPS`: 0x629CEA → 0x629D3B y 0x62B239 → 0x62B261). En 20 días crea
5 ejércitos en las partidas 4 a 7 (`re/emu/sesion5/armies.sh`); los de los
días 1 y 5, con el mundo entero (partidas 7 y 6, 7 días), y los de los días
9, 19 y 20 llamada a llamada grabando solo esos días (`late.sh
PARTIDA:DESDE:DÍAS`, con `--desde`; 535760, 633a90 y 6349f0): iguales al
juego. Las ramas que no salen, con el escenario `asedio` de `retouch.py`
(sin muralla, y la petición de ayuda 0x8B con el jugador de rango 5): 0
diferencias en 6 partidas (en la 3 todas las murallas tienen piezas
pendientes). Con la 0x8E entre las de por omisión, el mundo entero, 0
diferencias en las 12 partidas durante 7 días.
Con más días y la ciudad fundada salen otras: `opsdiff.py` con `FOUND=1`
funda antes la ciudad (`retouch.found_town`), y `opsdiff_n.sh DÍAS
PARTIDA...` compara varias partidas a la vez. En 40 a 200 días de las
partidas 1 y 3 cambian el mundo la 0x29, la 0x81, la 0x37, la 0x61 y la
0x2C. Las tres primeras, reescritas: llamada a llamada en la ciudad fundada
(`DESDE=14 FUNCS=535760 ret2f.sh fundar:32` en la partida 1 y `DESDE=28
... fundar:88` en la 3; `ret2f.sh` acepta `DESDE`), 193 y 2591 llamadas
iguales, y el mundo entero 7 días en las 12 partidas, 0 diferencias.

**Los eventos que p3vita creaba y no atendía** ([inventario.md](inventario.md),
parte A): escenarios de `retouch.py` que crean el evento para los ticks
siguientes, grabando `4d85c0` (`FUNCS=4d85c0 ret2f.sh ESCENARIO:DÍAS`):
`capitanes` (0x27, uno por estado de barco), `impuesto` (0x31, con deudas y
la queja a la Hansa) y `monumento` (0x38, con alcaldes de la IA puestos a
mano). Iguales en las partidas 1 a 7; con el impuesto, en las partidas 5 y 6
la IA de un comerciante endeudado encola después una 0x28 que p3vita no: es
la variable sin inicializar de 0x4F5A20 (fallo del juego; ver el roadmap), no
el evento. El monumento llama a 0x590680 si la ciudad es la que se ve: el
oráculo salta ahí (`EVENT_JUMPS`, 0x4ECD3E → 0x4ECD71).
Los incendios del asedio (0x25 y 0x26): `incendio` (partidas 3 a 7: una
torre, otra pieza de muralla, una empresa, una casa y un edificio de la
ciudad) y, sin retocar, los asedios de las partidas: `events_seen.sh DÍAS
TIPOS PARTIDA...` (re/emu/sesion5) dice cuándo aparecen (el primero, el día
13 de la partida 7) y `FUNCS=4d85c0 late.sh` los compara llamada a llamada
(días 13 a 19 de la 7, 19 a 23 de la 5, 28 a 32 de la 4 y 39 a 43 de la 3):
iguales. Las 60 jornadas de antes no llegaban a ninguno.
Las misiones de la dieta (0x23, 0x24, 0x34): en las partidas la dieta nunca
aprueba nada, así que el escenario `dieta` crea los tres eventos como los
deja el 0x21 al aprobar (fase 0). Grabando `4d85c0` y `535760` los días 1 a
12 (`dieta:12`) y 36 a 52 (`DESDE=36 ... dieta:52`) de las partidas 1, 3, 5
y 7: iguales (las 11 fases: la flota, la caza en el mar, la vuelta, la
protección, los encargos 0x81 y el final). El oráculo salta la ventana de la
fase 1 del 0x24 (`EVENT_JUMPS`, 0x4E0DB9 → 0x4E0E13).

**Las operaciones de la simulación que p3vita descartaba**
([inventario.md](inventario.md), parte B): cada una entre las de por omisión
(`OPERATIONS` de `town_oracle.py` y `run_operation`), con escenarios de
`retouch.py` que la encolan o la provocan, grabando `4d85c0` y `535760`
(`ret2f.sh ESCENARIO:DÍAS` con `SAVES`), y el mundo entero 7 días en las 12
partidas (`world.sh 7`, 0 diferencias tras cada una):

| Operación | Escenarios | Partidas | Resultado |
|-|-|-|-|
| 0x61, la fiesta, con el evento 0x07 | `fiesta:1` (la IA con precio, sin dinero, con deudas, sin oficina, un comerciante que no existe; el jugador con reputación 100 y la oficina llena en una ciudad con el bit 0x1000), `fiesta_vacia:1` (el jugador con una sola mercancía), `fiesta_ciudad:32` (la fiesta de la ciudad pasa y el evento 0x03 se adelanta: 0x5316E0 encola la 0x61 y el evento llega a los 12 a 30 días) | 1, 3, 5, 7 | iguales; en `fiesta_ciudad` de la partida 3, el día 20, una diferencia en el buzón que no es de la fiesta: el evento 0x03 adelantado le toca a un comerciante con avisos caducados (0x4D6780, por traducir) |
| 0x2C, un barco encargado al astillero | `astillero:1` (en la ciudad A con astillero y 150 de cada material: un comerciante de la IA con paño negativo en su oficina y un barco con ruta automática y materiales, otro sin oficina allí, el jugador con dinero; y no se pueden: un tipo grande en una ciudad con [0x2C8] & 1, una ciudad sin astillero, uno sin dinero y sin forzar, una ciudad sin materiales), `astillero_ciudad:1` (el evento 0x2B adelantado, con la ciudad 0 muy poblada y materiales: encola la 0x2C), y `astillero:8` grabando también `51ba10` y `506720` (el barco en obras en el astillero) | 1, 3, 5, 7 | iguales; en `astillero:8` de la partida 5, el día 1, la IA del comerciante al que el escenario deja 100 monedas encola una 0x28 que p3vita no: el fallo de 0x4F5A20 (variable sin inicializar, en el roadmap), no la 0x2C |
| 0x38 (subasta de barco), 0x7C (la peste), 0x7F (el bit 0x4000000 y los eventos 0x35), 0x80 y 0x83 (partidas en red) | `eventos_op:2` (la 0x80 la primera, sobre el registro 0x80 libre con el tipo 5 o en uso; la 0x38 a 40 días y a menos; la peste mañana y con un día pasado; la 0x7F con una ciudad que no existe y con un tick pasado; un evento 0x00 con grano) | 1, 3, 5, 7 | iguales |
| 0x84 (el evento 0x30), 0x67 (un administrador), 0x48 (una propuesta) | `propuestas:4` (la 0x84 pedida antes de 0x100 ticks y a 3 días; la 0x67 válida, con otro administrador y con un comerciante que no existe; la 0x48 como la ampliación de 0x51E270 en una ciudad con consejo y, en la ciudad 5 sin los bits 0xE0, el impuesto extraordinario y el impuesto por cabeza con 7 y con 25) | 1 a 7 (la 0x67, en 4, 5 y 6) | iguales |
| 0x28, un edificio en venta (0x4DAB00) | `subasta:2` (en la ciudad A se añade a una subasta en fase 2; en la B abre una nueva y otro edificio abre otra; sin el bit de la ciudad en [+0x468]; una celda vacía) y `subasta_ajuste` (con el byte [+0xD] de los ajustes a 0: el segundo se añade a la de fase 1), 2 días y 30 días (las subastas acaban y se venden) | 3, 5, 7 (2 y 30 días: 3 y 5) | iguales (en las partidas 1 y 2 ningún comerciante de la IA tiene dos empresas en la ciudad de una oficina) |
| 0x7E, la temporada de piratas | `temporada:1` (los bits 0..2 a 0 y otros) | 1, 3, 5, 7 | iguales |
| 0x7D, un incendio en la ciudad, con el evento 0x1D | `incendio_ciudad:4` (tres incendios, cada uno en su ciudad: en un almacén de un comerciante, 0x500C30; en una casa de una oficina; en un edificio de la ciudad; se extienden a 3 y 4 edificios, uno se para sin más cerca, y se apagan) | 1, 3, 5, 7 (en la 1 solo el de la casa) | iguales |
| 0x13, a human player's captain retires (event 0x27) | `capitan_jugador:1` (the player's first ship with a captain; and a captain that does not exist) | 1, 3, 5, 7 (in 1 the player's ship has no captain) | equal |
| 0x60, a wedding (event 0x15, with 0x50E000 and the feast) | `boda:2` recording also `506720` (the AI merchant with the biggest fleet, its first ship with a bigger hold, in a town with [0x2C8] & 1; the player; a merchant whose [+0x28] has passed; a past tick) | 1, 3, 5, 7 | equal |
| 0x4D6780, old letters (part D) | `fiesta_ciudad:32` (saves 3, the case of day 20) and `cartas:38` (event 0x03 moved to the player's day, letters kept 5 days: many types, 0x71 with its heap record, region L) | 1, 3, 5, 7 | equal |
| 0x4F69B0, a child from event 0x03 (part D) | `hijo_natural:1` (every AI merchant married 300 days ago, the even ones with 9 children; event 0x03 moved: the operation 0x87 it queues) | 1, 3, 5, 7 | equal |
| 0x0A, a ship deleted (0x507FB0) | `desguace:1` recording also `506720` (an AI ship in port, one at sea, a convoy member, the player's first ship; the wrong owner: nothing) | 1, 3, 5, 7 | equal |
| 0xB8, network sync checks | `red:1` and `red_activa:1` (kinds 0 with flag 0 and 1, 1 to 5 and 9; [0x6DF31C] 0 and 1) | 1, 3, 5, 7 | equal, also the operations queued in each call |
| 0x87, a child of a married merchant | `hijo:1` (married 300 days ago: one child, not a second right after; unmarried; married 100 days ago) | 1, 3, 5, 7 | equal |
| 0x65, an AI merchant goes bankrupt | `quiebra:2` recording also `4f7bb0` (made mayor of his home town, with a debt owed to him and one he owes; and the player: nothing) | 1, 3, 5, 7 | equal |


## Speed, the storms and the battle steps (2026-10-31)

From the cloud sessions merged on 2026-10-31 (notes in
[cloud/oracle-speed.md](cloud/oracle-speed.md) and
[cloud/battles.md](cloud/battles.md)).

- **About 4 times faster** (`cloud/oracle-speed`):
  - `regions()` reads each block once and takes the pointers and counts from the blocks it has already copied;
  - `write_diff` compares 4 KB blocks first;
  - the `Recorder` skips the snapshot before a call when nothing can have changed (checked from the code bytes);
  - `tick_probe` skips equal stretches with `memcmp`;
  - the PC builds use `-O2 -fwrapv -fno-strict-aliasing` when there is no build type (before, `-O0`).

  The `.probe` files are byte-identical to the old ones. `world.sh 7` in the 12 saves: 98 s on the PC (it was 392 s).
- **`P3_ORACLE_CHECK=1`**: the `Recorder` takes every skipped snapshot anyway and compares it (it raises if it differs). Use it after changing the recording machinery or the trampolines. New regions go through the fast readers of `regions()` (`read`, `block`, `gu32`), not `self.uc.mem_read`/`self.u32`.
- **The storms run by default** (0x5053C0 every 8 ticks, `src/p3data/battle/storms.cpp`), in p3vita (`Sailing`), `tick_probe` and `town_oracle.py`, as in the game; `--no-storms` turns them off in both (`--storms` is still accepted). The whole world for 7 days in the 12 saves: 0 differences with and without them. Recordings made before 61cdbfa have no storms: repeat them with `tick_probe --no-storms`. Retouched states: `tools/oracle/retouch_storms.py`.
- **The battle steps (decided, not implemented yet)**: the game steps the battles with operation 0x94, queued by the real-time driver (0x546620 → 0x612DB0) with steps taken from the real clock, 84 per tick on average at any speed. p3vita and the oracle will queue **one operation 0x94 with 84 steps after each tick in which there are battles**. The result of an automatic battle doesn't depend on how the steps are cut, only the tick in which it ends.
- **Known tool bug**: without `--barcos` (as `scripts/tick-probe.sh` runs it when `P3_SHIPS` is unset), `town_oracle.py` stops at the first snapshot with `UC_ERR_READ_UNMAPPED` in the routes (region `Q`): the ships' route pointers `[+0x24]` are the save's, which point nowhere without navigation. It was so before the speedup too. Fix: record `Q` only with `--barcos`, or clear `[+0x24]` on load without navigation.

## The pirates moving (2026-10-31)

From `cloud/battles`, piece 2 ([cloud/battles.md](cloud/battles.md) §7).
- `town_oracle.py --pirates` and `tick_probe --pirates` (`Sailing::set_pirates` in p3vita) move the pirate convoys: their state 0x12 (0x507A65) with 0x505C90, 0x50D9E0, 0x515360, 0x612930, 0x50E340 and 0x5159C0. **Off by default** until the automatic sea battle (piece 3) exists.
- With `--pirates` the oracle runs, at the load, the per-town waypoints 0x448780 (otherwise skipped with the navigation), from which the pirates choose where to go: 2.8 s more per load.
- Provisional rule, the same in p3vita and in the oracle (`PIRATE_JUMPS`): a pirate that would attack (0x507BE9 → 0x50BC40) goes on as if it had no target; a convoy that ends its route in a town (0x507C0B) goes on as if it still sailed; a convoy at its nest is not disbanded (0x505FF1 → 0x506029, until 0x514B80 is rewritten).
- Checked: call by call, 0 differences in the 12 saves for 7 days; the whole world with the pirates on in both, 0 differences in the 12 saves; the default world, unchanged.

## What tick_probe skips: the pointer fields (2026-11-01)

From `cloud/unchecked-branches` ([cloud/unchecked-branches.md](cloud/unchecked-branches.md)). Until then `compare` skipped, in every region, any 4-byte word whose game value looked like a pointer (`looks_like_pointer`: the oracle's stack 0x01000000..0x010FFFFF, save file 0x04000000.. and heap 0x10000000..0x17FFFFFF). That hid grid words (0x10101010...), building records (type 0x10..0x17 in the high byte), town, office and merchant fields, the businesses' staff, event bytes (a started road task's `01 merchant 00 01`) and routes. Now `pointer_field(region, word, game bytes, value)` decides:
- the globals (`G`) and the armies (`J*`): the old rule, because not all their pointer fields are known;
- elsewhere, only the known pointer fields: towns `T` [+0x75C], [+0x80C], [+0x9B4] (records, grid, nodes); merchants `M` [+0xE4], [+0xE8] (the name's strings); ships `P` [+0x24] (the route, apart in p3vita); sieges `X` [+0x8], [+0x101C], [+0x1020]; nodes `N*` each node's address; pirates `Z0..Z4` [+0x4]; letters `B` [+0x8] of types 0x29, 0x47, 0x63, 0x83 and [+0x8], [+0xC] of 0x3C..0x40 and 0x71; events `E` [+0x8], [+0xC] of type 0x1B and [+0x8] of 0x34 (the buffers p3vita's loader leaves at 0). Everything else is compared.

A new region with pointers must add its fields here; otherwise they show up as differences. The whole world for 7 days in the 12 saves stayed at 0 differences with the new rule, and every retouched scenario gave the same equal calls.

## The pirates and the sea battles, on by default (2026-11-01)

From `cloud/battles-2` ([cloud/battles-2.md](cloud/battles-2.md)), merged on 2026-11-01.
- **On by default** (the user's decision): the pirates move and attack, and their automatic sea battles run, in p3vita (`Sailing::set_pirates`, also in the viewer), `town_oracle.py` and `tick_probe`; `--no-pirates` turns them off in both, and `--pirates` and `--battles` are still accepted. Recordings made before this have no pirates: repeat them with `tick_probe --no-pirates`. The oracle is about 10 % slower with them (`world.sh 7`: ~160 s for the 12 saves on the PC).
- **New regions**: `ZMi`, `ZDi`, `ZPi` (what pirate i points to: the map of its nest, its cells, the pool; recorded even when empty), `BT` (the battles object of 0x6E55D0 and every heap block that hangs from it, the pointers turned into block indices) and `BA` (their addresses, for the probes). The battles' bit tables can hold 0x10000000, which looks like a heap pointer: the oracle, p3vita and tick_probe treat them as numbers.
- **The load reads the battles** (0x611AE0, the third section from the end): saves 6, 7 and tut4 start with their saved sea battle (pirates against a merchant; tut4's has a human side and waits for the player's window, operation 0x96, each step). Apart from the new regions, the default recordings change only in those three saves, by heap addresses (an `ecx` of 0x535760, a pointer in the globals): checked region by region against main's for saves 1, 3, 5, 6, 7 and tut4 and the `robo` scenario.
- **The clock rule**: after each tick with battles, one operation 0x94 with 84 steps (`BATTLE_STEPS`; p3vita `Sailing::step_battles`).
- **`HeapReAlloc`** keeps only the old block's requested bytes and zeroes the rest, as `alloc` (it used to copy up to the rounded size, bringing stale bytes of the slack).
- **Jumps over the interface**: the news window at a sea battle's end (0x60EB55 → 0x60EBAC, in `PIRATE_JUMPS`), and `WINDOW_JUMPS` (always on): 0x469380 opens the news ticker's window at once only when no battle is open ([0x6E59CC] = 0xFF, [0x6E59CD] = 0), which is the case once the battles are read; the emulator has none (0x4B4E30 jumped to 0 with `retouch_unchecked.py road_expired`), so the message always waits (0x46938F → 0x4693A1), as before.
- Provisional rule left (`PIRATE_JUMPS`): a convoy that ends its route in a town (0x507C0B) goes on as if it still sailed, instead of attacking the town (town battles, piece 6). The battles' rocks are multiplied by half the town view's width (*0x6E51AC), which the emulator has not: 0 in the oracle and in p3vita (`kTownViewHalf`), so the obstacles agree with each other, not with the game.
- Checked on the merge: the whole world 7 days in the 12 saves, 0 different with the pirates (now the default) and without; the writer's checks as before, and save 7 after 4 days now 0 bytes different (the battles are written from memory); the 19 player scenarios and the 47 of `unchecked.sh` (saves 3 and 5) as before.

## A battle of the player's ship (2026-11-03)

A battle with a human side used to wait forever: each step queued operation 0x96 for the player's sides and nothing executed it. 0x96 (0x536C52 → 0x60FEC9 on the battle in that slot) hands a merchant's sides to the computer (with 1) or back to the player (with 0); p3vita has it (`Sailing::fn_60fec9`, `run_operation`) and the oracle executes it with the pirates (`PIRATE_OPERATIONS`).
- **No battle window** (the question «Do you want to direct the ships by hand?», 0x41D9B0 on *0x6CBB10, part 7 of the battles). `BATTLE_WINDOW_JUMPS`, with the pirates: at a battle's setup a human side of the player takes the game's path for a player busy with another battle window (0x60659B → 0x606BAE: operation 0x96 with 1 at once and the side's count 0xFFFF), which p3vita takes too; the step never opens the window of a battle that asks for it ([+0x12E9] 1, from a save: 0x606E7E → 0x606EA5, 0x606FEA → 0x607011), nor does a boarding with a human side of the player (0x60CA4E → 0x60CA6F), skipping the window's writes as p3vita does.
- **The boarding's message** (0x60C3D6..0x60CA6F, `Sailing::boarding_message`): when a ship of the player boards or is boarded, the game writes «The crew of the "%s" has captured / plundered %s "%s" %s.» or «Your ship "%s" lost the boarding fight against / was plundered by ...» into the battle's [+0x1310], whether the side is human or not. p3vita writes it with the texts of the executable (`GameTexts::raw`, the game's sprintf `GameTexts::sprintf_raw`, the exact names of 0x512A60 and 0x512AE0); tick_probe loads them from the `Patrician3.exe` next to the CPR (`--exe` for another), so the comparison is byte for byte.
- **A pirate convoy without a guide** (its guide taken by the player's ship; also when its pirate goes away): 0x507A65 sorts ship 0xFFFF in the list by x (0x50D0C0), past the ships array; the emulator's zeros there make the list a ring and the sort never ended (event_attack, save 1). The oracle returns at once from 0x50D0C0 for a ship that doesn't exist (`_sort_x_guard`, with the pirates), and p3vita does nothing with a convoy without a guide (`pirate_convoy`; it used to read past the vector).
- **Numbers that look like pointers in the battles**: a sea battle's scene's arrays of bytes and u16 ([+0x18], [+0x1C], [+0x24]) and the items' boxes ([+0x28], [+0x2C], [+0x30], [+0x38], [+0x3C], [+0x40]: x1, x2 and y1, y2 per item) are numbers, like the bit pages: two coordinates such as 0x0CEA, 0x1028 make 0x10280CEA, which fell inside a heap block and the oracle turned it into a pointer (event_attack, save 5). `SCENE_NUMBER_ARRAYS` in the oracle, `BattleGraph::bit_pages` in p3vita and tick_probe.
- Checked: the whole world 7 days in the 12 saves, 0 different (tut4's saved battle, with a ship of the player, now ends: the «Viking» captures a pirate cog); `retouch_pirates.py event_attack` for 3 days in saves 1, 3 and 5 (the attack, the battle, the boarding and plunder messages), 0 different; the other 12 scenarios of `retouch_pirates.py` (1 day, saves 1, 3, 5) and the 19 player scenarios, as before. `retire` with days still differs: its convoy without a guide goes on with ship 0xFFFF in the game (zeros in the emulator), which p3vita doesn't reproduce; it can only happen when the pirates are switched off in the game's options, which p3vita has not.
- **The battle's question** (the attack message, 0x60659B..0x606AF5) isn't written with the busy path; p3vita composes it for the viewer (`Sailing::attack_message`, in `take_player_messages`, nothing in memory). Checked against the game with the window's path in the oracle for that check only (scratchpad `window_path.py`: 0x60659B not jumped, only the window call 0x606B86 → 0x606BA7): the game writes the text into [+0x1310] and it equals p3vita's in saves 1, 3 and 5 of `event_attack` (a ship alone, one in a convoy, a name with «ö»; `tick_probe --messages` prints p3vita's). The oracle doesn't run the static initializer 0x46BFC0, which fills at start the English exe's table 0x6A1778..0x6A17A0 («Your snaikka»..., «Your convoy», «the convoy»): without it the game's sprintf writes «(null)»; the check filled it as the initializer does. The Spanish exe has that table in its .data.
- **Pointers to blocks of 0 bytes** (2026-11-03): an array without items (a sea battle's [+0x664] and [+0x668], the second the cannon balls', in save 7's saved battle) is a heap block of 0 bytes, and `battle_graph` didn't convert a pointer to it (`lo <= v < hi` with `lo == hi`): it stayed a raw address, which tick_probe skips, so the whole world matched (p3vita has its own pointers there), but a call-by-call comparison (`ret2f.sh`) rebuilt p3vita from the game's graph without those blocks (32 against 34; the feast scenarios of save 7). Now the pointer to a 0-byte block's start is converted too; world 7 days in the 12 saves, the feast scenarios in saves 1, 3, 5, 7, `event_attack` and the pirate attacks, and the writer after 4 days: as before or 0.
- The end of a battle writes its messages into [+0x1310] (0x60E03B..0x60E8CE) only for a human side of the player (a battle directed by hand, part 7); in an automatic battle the report goes to the player as a letter (0x4D6530; see «The mailbox: sending letters» below).

## The mailbox: sending letters (2026-11-03)

The game sends a letter or notice with 0x4D6530 on the mailbox 0x6DD730 from 154 calls ([formats/mail.md](formats/mail.md)). p3vita has it in `src/p3data/mail.cpp` (`send_letter`, with 0x4D6680, 0x4D6B40, 0x51AB20 and 0x51AAB0), and the callers are connected group by group.
- **The oracle runs 0x4D6530 only from the connected calls** (`MAIL_CALLS` in `town_oracle.py`, as call addresses; the hook compares the return address): from the others it is still silenced (`QUIET`), so the world stays comparable while the groups are connected. `--letters all` lets every call through (to explore), `--letters none` silences them all (the recordings before this). `retouch_mail.py` and `TownOracle(letters=...)` take the same choice.
- **The letters' buffers**: a new region `LB` (u16 letter, u32 size and the bytes of each letter with a buffer: types 0x29, 0x47, 0x63, 0x83 at [+0x8], [+0xC] bytes; 0x3C..0x40 and 0x71 at [+0xC], the record's [+0x0] bytes). p3vita keeps them in `SaveGame::mail_buffers` (live state now; before, `SaveOpaque::mail_extras`, only for writing) and tick_probe compares them. The pointers in `B` stay skipped (`pointer_field`); the records stay region `L`.
- **First group**: the merchant's tick (0x4F7BB0, `merchants.cpp`): the weekly accounts of a human merchant (letters 0x0F, 0x10 and 0x11) and the promotion in the home town (0x06, to the chronicle). Checked: the whole world 7 days in the 12 saves, 0 different (the player gets his weekly letters: saves 1 and tut0 checked with the scratchpad's `mailcheck.py`); `retouch_mail.py grow` (the mailbox without free entries: it grows by 200; 8 days) and `promotion` (the player rises to rank 2 on day 1; 2 days) in saves 1, 3 and 5, every call of 0x4F7BB0 equal; the writer after 8 days in saves 1, 3 and 7 (`write-after-days.sh`), 0 bytes different and the reload equal. `tests/mail_test.cpp` keeps the rules (the human filter and the settings, −1, −2, growing, buffers, records, releasing).
- **The sea battles** (2026-11-03): the report of 0x60D299 (letter 0x29 to each side of the computer; the player's sides are the computer's while the battle window is missing) with the game's texts (`GameText::BattleReport*`, `BattleShip*`, slots in both exes; `GameTexts::sprintf_raw` takes `%d`, `%i`, `%u` now), the pirate's win in the chronicle (0x2A) and the letters 0x72; 0x50BFD0 (0x54, 0x2A), the boarding 0x60C1C9 (0x2A, 0x54, the share 0x30), operation 0x91 (0x54, 0x30), the privateer going home 0x514D40 (0x2A) and a pirate's ship sunk 0x61F96F (0x2A). Checked: the whole world 7 days in the 12 saves, 0 different (the reports reach the player in tut4); `retouch_pirates.py` `event_attack`, `attack_one`, `leave` and `daily` in saves 1, 3, 5 and the new `retouch_mail.py privateer` (every pirate ship a privateer of the player, so the shares come to him) in 9 saves, every call equal; the writer after 8 days in saves 6, 7 and tut4, the same bytes (tut4 with the player's report). Not reached, marked «sin comprobar»: the 0x72 to the attacking side (a merchant attacks: the Hanse fleet, the player's battle), the 0x54 and 0x2A of 0x50C274 and the share of operation 0x91.
- **The merchant's tick and the tasks** (2026-11-03): 0x4F7510 (0x5E, 0x5F; `has_rank_letter`, 0x4D7AC0), 0x4F75F0 (0x6D, 0x82), event 0x05 (0x4E5B84: 0x19 or 0x0A, 0x4A, 0x4B) and event 0x16 (0x4E8234: 0x21). Checked: the world 7 days in the 12 saves, 0 different; `retouch_mail.py commission` (34 events 0x05 of the player: the 16 kinds starting, ending and two failed) and `reputation` (saves 1, 3, 5; the letters in 5), and `retouch.py jugador` (the candidacy), every call equal.
- **The small files** (2026-11-03): `facilities.cpp` (0x00, 0x03), `offices.cpp` (0x60), `core.cpp` (0x35), `events.cpp` (0x81), `construction.cpp` (0x0C, 0x2F), `convoys_members.cpp` (0x32, 0x31; one letter for both, as in the game). Checked: the world 7 days in the 12 saves, 0 different; `retouch_mail.py hulk`, `wall_bill` (save 3: the others have no pending wall piece in the player's home town) and `convoy_fees` (direct calls through `retouch_unchecked.direct`: a call from Python with `o.call` returns to the sentinel and the recorder never writes its sample), every call equal.
- **The rare events** (2026-11-03, `events_rare.cpp`, 21 calls): the pirate hunt of event 0x1E (0x41, 0x42, 0x43), the plague (0x58), the council's vote (0x6B), the Hanse leader's task (0x77, 0x78), the extra tax (0x6C), the theft (0x73), the monument (0x7B) and the expedition (0x34, 0x1C, 0x56 and the report 0x63, whose buffer is the text composed by 0x4E6A54 with the CStrings of 0x52BFE0 and 0x52C6C0: the game's texts, new `GameText::Expedition*` and `Contract*` with their slots in both exes; the Spanish build passes the new contract's arguments in another order, `GameTexts::spanish()`). Checked: the world 7 days in the 12 saves, 0 different (the plague in save 3, the Hanse meeting 0x78 in saves 4 and 6); new `retouch_mail.py` scenarios `pirate_hunt`, `council`, `hanse_task`, `hanse_task_ai` (saves 1, 3, 5) and `expedition`, `expedition_lost`, `expedition_four`, `expedition_villages`, `expedition_new_world`, `expedition_nothing`, `expedition_contract` (the tutorials: only they have an expedition under way), and `retouch.py` `robo`, `impuesto`, `monumento`, every call equal. Things learned on the way:
  - a letter only reaches the player if his settings let its class through: the tutorials' player doesn't receive trading information (class 3, his [+0x3A]), and the expedition scenarios set it; an expedition's convoy goes back to its guide's owner in 0x502B20, so they make the ships the player's too;
  - **ZEROED_FRAMES** (`town_oracle.py`): 0x4F5A20 reads a local it never sets (the best rent, a game bug; p3vita takes 0). The oracle's stack had 0 there until the letters ran the real 0x4D6530, deeper in the stack (the extra tax's 0x6C before an AI merchant's debts, save 5 of `impuesto`); now its locals are set to 0 at its entry;
  - tick_probe gives each call's state the town names by number too (`SaveOpaque::town_names`, the table 0x6DDA00), which the report uses;
  - `retouch_mail.py pirate_hunt` first hung the oracle: the state 4 of event 0x1E doesn't move the event's tick, so with the event still «in force» the queue runs it forever in one tick (a possible game bug, in the roadmap); the scenario gives that event past deadlines;
  - the game's letters often hold the function's working state (0x4F6570's impounding letter is its «paid», «sold» and «settled»; 0x500C30's keeps the three wares that burn; the dowry 0x25 is the wedding's 0x23 with the ships' cargo added in its [+0xC], [+0xE]): read every store to the letter's slots, also the indexed ones (`[esp+reg*2+X]`). And mind the slots' order: the letter at Ln has [+k] at L(n−k), so Lf is [+0xD] and Ld [+0xF];
  - the debugging scripts' `fr.py` took the CRT's `_allmul` and `_alldiv` as cdecl and lost 16 bytes of the frame after each (`mail_calls.py`'s `ret_n` knows them now); `match.py` (`re/emu/sesion5/mail/`) finds an English code range in the Spanish exe with its addresses masked and pairs the text slots of both.
- **The towns' events** (2026-11-03, `events_towns.cpp`, 14 calls): the debts' notices (0x4DB4E0: 0x12, 0x26, 0x79), the impounding (0x4F6570: 0x13 four ways), the feast (0x24), the wedding (0x23, 0x25), the town's fire (0x59) and a burnt store (0x75), a new office (0x0D) and a captain's progress (0x4D; operation 0x12 now runs the same `fn_538a80` as 0x4DCEA0). Checked: the world 7 days in the 12 saves, 0 different (the new office in save 4, the impounding with money in saves 6 and 7); new `retouch_mail.py` scenarios `debts_notices`, `debts_office`, `debts_ship`, `debts_partial`, `captain` and `retouch.py` `fiesta`, `incendio_ciudad`, `boda` in saves 1, 3, 5: every call equal.
- **The elections, the Hanse and the auctions** (2026-11-03, `events_mayor.cpp`, 9 calls, and the Alderman's notice 0x5299F0, rewritten whole: 2 more): the mayor's election (0x528E60: 0x47 with its text to the human merchants of the town, 0x55), the Alderman's (0x5299F0: 0x47 to each merchant, 0x57), the Hanse vote's result (0x4DC1F0: 0x0B, to each merchant, not to one as appendix A said), the auctions' end (0x4E2CD4: 0x2C/0x2D, 0x5D, 0x2E, and 0x76/0x7D, 0x7F, 0x7E; 0x76 was missing from the inventory). New GameText entries `MayorElection*` and `Conference*`. Checked: the world 7 days in the 12 saves, 0 different (the mayor's election in saves 7 and tut1, the Alderman's in tut3, its letter in the player's chain); new `retouch_mail.py` scenarios `mayor_election`, `alderman_merchant`, `alderman_citizen`, `hanse_vote`, `auction_end` (saves 1, 3, 5, 7, tut0), every call equal. On the way:
  - tick_probe gives every probe the event queue's Sailing (`tick::set_event_sailing`), so the letters' texts reach the probes that don't set it (0x528E60's);
  - **`tick_probe --names SAVE.raw`**: the players' own names (`SaveGame::custom_names`) are in the save, not in the recording; without `--continuo` each call gets them from that save (`rm.sh`, `rp.sh` and `ret2f.sh` pass it). A letter that names the player needs it;
  - `P3_SHOW_LB=1` makes tick_probe print both sides' letters' buffers as text when the region `LB` differs in size (`re/emu/sesion5/mail/showlb.sh`);
  - becoming Alderman ends the game (the window 0x5499F0): a scenario that makes the player win the election stops the oracle there.
- **The Hanse tasks** (2026-11-03, `alderman.cpp`, 6 calls): a task started (0x4EBF54: 0x80 the road, with the Alderman's names from 0x5333C0, rewritten; 0x6E and 0x84 the pirate nest), expired (0x4EB0EB: 0x70) and done (0x4EC354: 0x6F to the chronicle and to a human merchant). Checked: the world 7 days in the 12 saves, 0 different; `retouch.py` `encargo_nuevo`, `encargo_cumplido`, `encargo_vencido`, `jugador_coge`, `jugador_vencido` and the new `retouch_mail.py hanse_task_letters` (saves 3 and 5), every call equal.
- **The sieges** (2026-11-03, `sieges.cpp`, 4 calls): the news 0x38 to the chronicle when the town pays the ransom (0x6281F0: 0x628A52) or the army leaves (0x629A2B), 0x53 a new army (0x629C60: 0x629F63) and the prince's payment 0x85 (0x636230: 0x6364E9). Checked: the world 7 days in the 12 saves, 0 different (a new army's 0x53 in saves 6 and 7); the new `retouch_mail.py siege_letters` (saves 1, 3, 5: two new armies, the ransom's and the retreat's 0x38, four 0x85, one over 65 535), `retouch.py asedio` (saves 1 and 5) and `retouch_unchecked.py` `siege_ops`, `siege_branches`, `siege_gates` (saves 3 and 5), every call equal; `siege_fixes` as before (only its known difference in the army's overwritten fields, J1). Saves 3 and 5 already had many 0x38 and 0x53 in their chronicle, with the same layout. The 0x6A of 0x633DB0 (0x6345D3) stays quiet: it is in the convoy branch, reached only from the battle in a town (0x5FEAC9), which p3vita doesn't have.
- **The operations and the Hanse's missions** (2026-11-03, `operations.cpp` 4 calls, `diet.cpp` 3): a captain retiring (operation 0x13: 0x52), a wedding arranged (0x60: 0x33), a manager's progress (0x67: 0x7C), a child (0x87: 0x7A), and the missions of 0x4E09D4 (0x48 in phase 0, 0x4C in phase 2, 0x5C when the fleet disbands). Checked: the world 7 days in the 12 saves, 0 different; the new `retouch_mail.py` scenarios `operation_letters` (saves 1, 3, 5: the four operations for the player; a captain's ship out of the towns run at once with its [+0x39] 0xFF) and `diet_letters` (saves 1, 3, 5: the 0x24 ending protected, the 0x23 with a convoy of the player's ships, the 0x34 with the player twice in its list), `retouch.py` `capitan_jugador`, `boda`, `propuestas`, `hijo` and `dieta` (12 days; saves 1, 3, 5) and `retouch_unchecked.py diet_branches` (saves 3, 5), every call equal. On the way, `dieta` showed that 0x4E09D4 takes the first pirates' captain for the 0x48, not the last: the game ends both loops by setting the pirate index (edx) to 0xFFFF. Queuing the same captain's retirement twice hung the oracle later on (not looked into; the game never does it).
- **Saving and loading the new letters** (2026-11-03): `scripts/write-after-days.sh 8` in the 12 saves, 0 bytes different from the game's writer and the game's reload of p3vita's `.pat` and `.pst` equal (the elections' 0x47 with its buffer in tut1 and tut3, the battle reports 0x29 in tut4). For the letters only retouched states reach, the new `scripts/write-scenario.sh SCENARIO DAYS SAVES` (`retouch_mail.py --write OUT`: at the end the game saves the state reached): the recording call by call, then the game (`write_oracle.py`) and p3vita (`p3save write`) load that save and write it again, compared byte for byte, and the game reloads p3vita's file. Not the first save against p3vita's: a load recomputes fields such as the price thresholds (t2, t3 of ware 19 in four towns differed), so a save written from memory after a day isn't what a load and a save give. Checked: `expedition` (tut0..tut4) and `expedition_four` (tut0, tut1, tut3, tut4: the report 0x63 without its final 0), `siege_letters` (save 1), 0 bytes different and the reload equal.
- **Which calls run**: with `P3_MAIL_STATS=1` the oracle prints at the end, to stderr, every call to 0x4D6530 by its address, «(quiet)» when it was silenced (the scratchpad's `stats.sh` runs the 12 saves).

## The letters' texts: the composer, in English and Spanish (2026-11-03)

The letter window composes each letter's text with 0x47F3B0 (a header with
the town and the date, then a case per type of the table 0x48664C;
[formats/mail.md](formats/mail.md) §4). p3vita's is `compose_letter`
(`src/p3data/letters.cpp`), with the game's texts by their address
(`GameTexts::raw_at`, the table `game_text_addresses.inc`). **Every type
with a text is done** (`letter_type_rewritten`; the offers 0x1E/0x1F
since 2026-11-12, with the world's offers list, but not compared with the
game's: below, «The player's actions: the offers»). Some cases change the
save when shown (`letter_viewed`: the loan dates of 0x12 and 0x26, the
women's bit of 0x4F6420, also for both merchants of 0x1E/0x1F).

- **The two letters with a picture** (2026-11-04), 0x46 and 0x6E: their
  text is only «\n\n\c\h%u_» with the number of the texture 0x51AC60 makes
  through the graphics library (what it draws: [formats/mail.md](formats/mail.md)
  §4). The emulator has no graphics library: before, the game's composer
  «failed» on them. `letter_oracle.py` now stubs 0x51AC60 (`PICTURE`, also
  in `SpanishExe`'s `CODE`): it returns p3vita's `kLetterMapPicture` (1) and
  checks that it got the letter's entry; the fake window's [+0xB8] (the last
  picture, which the next one frees through the library) is cleared before
  each letter. Checked: `all_letters` in save 3 (three of each, the same
  bytes in both languages), a real pirate nest's letter
  (`retouch_mail.py hanse_task_letters`, `re/emu/sesion5/mail/s6/nest.sh`),
  and the 12 saves again (24 comparisons equal). The picture itself
  (`letter_map_picture`) is p3vita's reading of 0x51AC60 and the library's
  blitters, without an oracle: a test with made-up images
  (`tests/mail_test.cpp`, values worked out by hand from the code) and the
  same pixels as a separate Python version from the game's files; the viewer
  draws it (`s6/shot.sh`, the scenario's save loaded from a slot).

- Found on the way, all in `extra_texts.txt` (`re/emu/sesion5/mail/s3`):
  the alignment missed tables whose first element isn't a text (0x0A's
  reasons, 0x19's kinds 9..15), took slots loaded by their address for
  strings (0x6B48EC, 0x6C3054), and paired some texts one slot off (0x1B)
  or with another text (0x07's convoy, 0x78's reasons); the Spanish code
  differs in 0x03, 0x0B, 0x12, 0x1A, 0x27, 0x78 (the order of its
  arguments, or code of its own); 0x63ADD0 is strcpy, not strcat.
- **Two static initializers** (0x46BD80, 0x46BFC0; Spanish 0x46BE60,
  0x46C0A0) fill tables of text pointers at start: the monument's and the
  ranks' adjectives (0x6A0C18, 0x6A0C54), the battles' «Your snaikka»...
  The oracle now runs them (`TEXT_INITIALIZERS`, also in `SpanishExe`) and
  `GameTexts` reads their stores (`static_slots`). The world 7 days stays
  0 different.
- **The game's sprintf with %$N$** gives a conversion without `$` the
  argument of its place among all the conversions, the positional ones
  counted (checked in the emulator, `s4/sprintf_test.py`):
  `GameTexts::sprintf_raw` did otherwise (its test said so; it had never
  been checked against the game).

- **`tools/oracle/letter_oracle.py`** runs the game's composer on a fake
  window whose list row points at each letter of the player's chain (the row
  as 0x47C520 makes it: entry, type, [+0x5], unread, the date «DD.MM.YYYY»),
  takes the text when it is complete (0x48654B: buffer in eax, length in
  esi) and jumps to the composer's exit (0x4865E5). `p3save CPR SAVE letters
  EXE` prints p3vita's; `compare_letters.py` compares them by type (equal,
  different, not rewritten, failed in the game: the game's composer reading
  a bad pointer). `scripts/letters-check.sh [SAVES | x.raw]` does it all.
- **The Spanish exe** (`tools/oracle/spanish_exe.py`, `letter_oracle.py
  --spanish`, `P3_EXE_SPA` in `letters-check.sh`): the Spanish composer is
  not the English one with other texts: some cases have code of their own
  (0x03 picks «Nuevo » by the building's gender, a table the English exe
  lacks; 0x0B passes its arguments in another order, for its `%$N$s`). The
  world is still loaded with the English exe; `SpanishExe` makes a second
  emulator with the Spanish exe mapped, copies the English one's heap as it
  is and the game's globals moved to the Spanish layout (`STATE_RUNS`:
  +0x21FA4 from 0x6DD5BC, +0x21FA8 from 0x6DD628, +0x21FA0 from 0x6DE3D4,
  and two words of the initialized data), and hooks the Spanish addresses of
  malloc, free, new, delete, rand and the queue (`CODE`). Both come from an
  alignment of the two exes' whole code that pairs the addresses each
  instruction uses (`re/emu/sesion5/mail/s4/data_map.py`, outside the
  repository); `CODE` was checked byte by byte (the CRT's functions are in
  another order: malloc is +0x410, the rest +0x530). `reads_outside` lists
  what the Spanish code read of the globals not copied before writing it:
  nothing (the CRT's sprintf reads only what it writes). The towns' names
  stay the English archive's in both.
- **`retouch_mail.py all_letters`** (with `--letters all --write OUT`): three
  letters of each type with a text and random small fields, and for the
  types p3vita composes more with the fields a real letter has
  (`real_fields`, from each sender: the reasons 5..8 of a charge, the six
  Hanse votes rejected and carried, buildings, ship types with the convoy,
  captains and ships in range). The small random fields often fall out of a
  table's range (a ship type 770, a captain 514): the game then composes
  whatever its memory holds past the table, which can't be matched, and the
  game's reads past each table differ between the English and the Spanish
  exe.
- Checked: the 12 saves, every letter equal in English and Spanish (none
  left not rewritten); `all_letters` in save 3 with seeds 1..5, every type
  equal in both languages but the out-of-range fields (each checked: a
  reason, town, building, month, ship type, captain or merchant past its
  table, where the game composes «(null)» or whatever follows the table),
  the English blockade rejected (a game bug: the game prints the address of
  the town's name where p3vita writes «?») and 0x42's null slot (a game
  bug: the emulator copies its page 0, Windows would crash).
- On the way: 0x0A's reason table (0x6B4A0C) has its texts at 5..7 (0..4
  fall on other data), which the alignment missed (it counts a table's
  texts from its first element); the ship names past both lists (0x512B20)
  give a type's word («cog», «nao»), not nothing; the Spanish table of
  0x02's types has no convoy (roadmap, «Corregir los fallos del juego»).
- **`lstrlenA` as Windows has it** (`TownOracle._lstrlen`): the game's
  sprintf (0x64D410, its own, through the static buffer 0x6D84E0) makes a
  first pass that measures each conversion's argument in the order the
  conversions come, not by their `%$N$`, so a Spanish text with «%$2$s ...
  %$1$i» measures the number as a string. Windows' lstrlenA returns 0 for a
  pointer it can't read (and nothing is mapped below 0x10000); the oracle
  read the memory and stopped (numbers from 4096 up; below, the emulator's
  page 0). Now it returns 0 as Windows: the Spanish loan letters (0x12) that
  «failed in the game» compose, and the world 7 days stays 0 different.
- **The viewer's texts' cache** keeps the texts by address too (version 2);
  `p3save texts-cache EXE CACHE` writes it and checks that it reads back the
  same (both exes: 805 texts by address).

## The mailbox window: reading, deleting and the chronicle (2026-11-03)

The viewer's mailbox is the game's letter window (0x47C520 fills its list,
0x47D570 draws it; [formats/mail.md](formats/mail.md) §4). What it changes
in the game goes through the game's own code, checked here:

- **Operations 0x6E and 0x6F** (0x536AC7 → 0x4D69D0, a letter read: clears
  the month's 0x80 if the entry is in the merchant's chain; 0x536AE1 →
  0x4D6A50, a letter deleted: out of the merchant's chain, or of the
  chronicle for a negative merchant, to the head of the free list, released):
  `mark_letter_read` and `delete_letter` in `mail.cpp`, in `run_operation`
  and in `OPERATIONS`. Scenario `retouch_mail.py read_delete` (16 operations:
  the player's head letter, one in the middle, one with a buffer; the
  chronicle with −2 and −1; another merchant's, past the mailbox, a negative
  merchant for 0x6E): every call of 0x535760 equal in saves 1, 3, 5, 7 and
  tut4. The world 7 days in the 12 saves stays 0 different (nothing in the
  simulation queues them).
- **The chronicle** (0x47DD40; Spanish 0x47DDE0, the same code 0xA0 further
  on): `tools/oracle/chronicle_oracle.py` runs it on the loaded world, takes
  the buffer when it is complete (0x47E57B) and jumps to its end (0x47E599),
  past the text window (0x41D9B0 on *0x6CBB10); `--spanish` through
  `SpanishExe` (its `CODE` has the three addresses). It also prints the
  merchants whose [+0x1C] the composition changed (0x4F6420). p3vita's is
  `compose_chronicle` and `chronicle_viewed` (`letters.cpp`), `p3save CPR SAVE
  chronicle EXE`; `compare_chronicle.py` compares news by news and
  `scripts/chronicle-check.sh` does it all (`re/emu/sesion5/mail/s5/cc.sh`
  with this machine's paths). The texts' Spanish slots came from an alignment
  of the two functions (`s5/chron_texts.py`, `letter_texts.py` for a switch
  through an index table), into `game_text_addresses.inc`.
- Checked: the 12 saves, the same bytes in English and in Spanish (1,140
  news; the merchants' [+0x1C] unchanged in both, a load already leaves them
  as 0x4F6420 does). The cases and branches the saves don't reach, with the
  new `retouch_mail.py all_news` (`--letters all --write`, then
  chronicle-check on the written save; `s5/news.sh SAVE SEEDS`): the 21 cases
  with a man and a woman, a merchant past the merchants (the cases that then
  append the local buffer as it was), the pirates' four results, the siege's
  three ends (a sum over 2³¹ printed as a negative %i), the attacks beaten
  off and the lairs, the Hanse tasks' five kinds and one past them, and small
  random fields of each case: saves 1 and 3, seeds 1..5, the same bytes in
  both languages. Random fields out of range (a town or a title past its
  table, the 0x57's sex above 1) make the game read garbage and stop: the
  scenario keeps them small.
- On the way: the Spanish code differs in three cases: the promotion 0x06
  passes the town before the title (its text has %$6$s, %$5$s), the siege's
  0x38 passes the days before the town, and the new country 0x56 takes the
  capitalized articles (0x6C1418) where the English takes the lowercase ones
  (0x6C0ED8). Two game bugs (the 0x6F's adjective and the pirate's family
  name), in the roadmap.

## The ticker lines (2026-11-04)

The game's other messages to the player, the ticker lines of 0x548CA0
([formats/mail.md](formats/mail.md) §6), which compose their text in
0x5483D0(kind, e). Two checks:

- **The text**: `tools/oracle/ticker_oracle.py` calls 0x5483D0 on the
  real-time object for every kind 0..0x2A with arguments from the loaded
  world (the player's ships and others in port and at sea, one past the
  ships, towns and one past them, small numbers, a land transport's two
  towns), takes the CString it hands to the interface (0x5487BA) and skips
  the interface (to 0x5487C5); `--spanish` through `SpanishExe` (0x5488A0,
  +0x4D0). p3vita's is `compose_ticker` (`letters.cpp`), `p3save ... ticker
  EXE PAIRS`; `compare_ticker.py` and `scripts/ticker-check.sh`
  (`re/emu/sesion5/mail/s5/tc.sh`). The 12 saves, every pair the same in
  English and in Spanish (348 to 396 pairs each, 9 to 12 failing in the game:
  a town past the names' table). The texts' Spanish slots from the
  alignment of the two functions (`s5/chron_texts.py` with CASES=19).
- **The calls**: the oracle still silences 0x548CA0 but records the calls
  for the local player whose kind has a line as the region `TK` (u8 kind and
  u16 argument each, since the start; the argument 0 for a fixed text), and
  tick_probe compares it with `SaveGame::player_ticker` in every call. The
  world 7 days in the 12 saves, 0 different (a line in tut4); the scenarios
  `retouch_mail.py` `commission` (32 lines: 0x1B, 0x1C), `hanse_task` (0x21),
  `debts_office`, `debts_partial` (0x15), the new `ticker_lines` (the player
  of rank 6 in every town, then a Hanse vote, the Alderman's election, a
  council and the diet's blockade at the next day's start: 0xD, 0x20, 0x2A),
  `ticker_ships` (his ships sail to the next town: 5, and 8 in tut4) and
  `ticker_shipyard` (direct calls: 6, 7, 0xA), `expedition` and
  `expedition_lost` in the tutorials (4, 0x1D), and `retouch_pirates.py
  event_attack` (0xB), every call equal (`s5/tk.sh`, `s5/tkshow.sh` with
  `s5/probe_tk.py`, which prints a recording's last `TK`). `PLAYER_RANK=N`
  gives the player that rank in every town before a `retouch_mail.py`
  scenario. Not reached by a scenario: the end of the game (0xC), the famine
  (0x19), a convoy of his (3, 0x22), the auction's announcement; their code
  is a line each, next to the letters that are checked.
- **A ship of the player sunk** (0x506CF2): 0x519D90, which p3vita skipped,
  sends a human owner the letter 0x1B (rewritten in `Sailing::sink`, its call
  0x519E87 in `MAIL_CALLS`), then the ticker line 0x16. New scenario
  `retouch_mail.py ship_sunk` (two of his ships sail, at sea their hull left
  at 4, the second without its captain): saves 1 and 3, every call equal
  (the letters 0x1B and the lines 0x16; one ship sinks with its captain, two
  without), the letters' texts equal in English and Spanish (the scenario's
  save, `--write`, through `letters-check.sh`; `s5/sunk.sh`,
  `s5/sunk_text.sh`), and `write-scenario.sh ship_sunk 1` in saves 1 and 3:
  0 bytes different, the reload equal. The world 7 days in the 12 saves, 0
  different.

## Part C of the inventory (2026-11-04)

The calls from rewritten code to functions p3vita didn't name
([inventario.md](inventario.md), part C), reviewed one by one. Two gaps,
each checked with a new scenario of `retouch_unchecked.py` (saves 3 and 5,
`tools/oracle/unchecked.sh`):

- **`siege_pitch`**: a siege made with the game's code (operation 0x8E)
  retouched so that its army has arrived ([+0x42] = 0), has ammunition and
  attacks a gate 0x34, against a town with defenders of types 1..3; one day,
  recording 0x535760, 0x528070 and 0x6281F0. With p3vita as it was, one call
  to 0x528070 differed in each save, in pitch's thresholds ([+0x5E0..+0x5EC]:
  the game had 7 · 640 more in t0 in save 3, 640 = 6 defenders · 40 + 400 of
  the gate); with 0x636920 the 24 calls are equal, and the 512 and 768 calls to
  0x6281F0 too. The targets `@5281b1`, `@63692e`, `@6326cc`, `@63276a` are
  hit. `siege_branches` had checked 0x6326E0 only with direct calls, without
  the town tick after them.
- **`office_ops`**: in the town of an AI merchant's office, operation 0x5D
  for another AI merchant without an office there and with a ship docked
  there carrying some bricks and timber (0x4F5450 takes them all), 0x5D again
  (he has one: nothing), 0x5D with the merchant and with the town out of the
  world; 0x21 with the type 0x2C for a third merchant, first with the town's
  market empty (0x51F3A0 refuses), then with it full; 0x21 with the types
  0x57 (→ 5, the fisherman, on a site cell), 0x29 (→ 0x33), 0x2F (→ 0x35)
  and 0x70 (not in 0x672FC0). The 10 operations equal; the 9 targets hit.

0x53CE30 took a `request` argument for 0x21; `build_ops`, `siege_ops`,
`siege_gates` and `siege_branches` were repeated (equal), and the world 7
days in the 12 saves: 0 different.

The third gap, a player's action, came right after (the operation 0x4E, a
player's ship turns pirate, with the branch of 0x509250 for a winner that
isn't a merchant and 0x4F5900):

- **`player_pirate`**: the player's first ship in port left without its
  captain, who goes to the head of the town's list of captains ([0x82E]; if
  the ship had none, one already in that list or the head of another town's).
  The operation 0x4E with a captain not in the list (0x526AA0 refuses), with
  him (the ship joins the nearest pirate), and again (the ship is no longer a
  merchant's: refused); then a day recording 0x535760 and 0x506720. Saves 1,
  3, 5 and 7: every call equal, the 7 targets hit. With two details broken on
  purpose (the days of [+0x4C], the waypoint) the call differed in [+0x48],
  [+0x4C] and the route (region Q), so the comparison sees them.
- **`player_pirate_new`**: the same with the five pirate pointers at 0: the
  game makes a pirate in slot 0 (0x513720, 0x513D80 with its nest and
  ships). Saves 1, 3 and 5: equal.

0x509250 now takes the `Sailing` (the auction passes the event queue's,
the probe `probe_sailing()`); `retouch_mail.py auction_end` (the ship
auctions) and `retouch.py desguace` (0x507FB0, now with 0x4F5900) in saves 1,
3, 5 and 7 equal; the world 7 days in the 12 saves, 0 different.

The merchants' ship lists are empty in every save, so for 0x4F5900 the oracle
records a new region `ML` (each list not empty: u16 merchant, u8 list, u16
length and its u16s, read through the merchant's [+0x624 + 4·k]), which
tick_probe loads into `SaveOpaque::merchant_lists` before each call and
compares after it. Scenario **`player_pirate_lists`**: as `player_pirate`,
with three of the player's lists filled (the ship; an AI ship, the ship and
another of his, with the bit 0x8000; the ship twice), 0x4E and then 0x0A on
his other ship (0x507FB0 → 0x4F5900). Saves 3, 5 and 7: equal, both paths of
0x4F5900 hit; with its condition inverted on purpose both calls differed in
M and in ML.

The save after these states, with `scripts/write-scenario.sh` (new:
`RETOUCH=unchecked` runs a scenario of `retouch_unchecked.py`, which got
`--write`): `player_pirate` (1 day; saves 1, 3, 5, 7), `player_pirate_new`
(1, 3, 5), `player_pirate_lists` (3, 5, 7), `office_ops` (3, 5) and
`siege_pitch` (1 day; 3, 5). In every one the game and p3data load the save
the game wrote and write it again with the same bytes, and the game's reload
of p3data's file has 0 differences. (After `player_pirate_lists` the lists
are left empty but for the bit 0x8000; lists with ships in a save were
already checked by `write_retouch.cpp`, merchant 1.)

Then the last operation of part B, **0x9F** (0x536CD5 → 0x611309: ships join
a sea battle and its music level [+0x1E94] goes down once per bit of their
number; queued only by the chase 0x50B250, not rewritten yet). Scenario
**`battle_join`** on the sea battle saves 6, 7 and tut4 start with: 1, 0x2D,
0x7FFF and 0 ships, a slot without a battle, slot 0xFF and the battle with
[+0xAD2] = 3. The 7 operations equal in the three saves (region BT), the 5
targets hit; with the factor 950 changed to 951 on purpose, two calls
differed in [+0x1E94]. The save after it (`write-scenario.sh`,
`RETOUCH=unchecked`): the same bytes, the reload equal; the world 7 days in
the 12 saves, 0 different. When the chase is rewritten, 0x9F goes into the
oracle's `OPERATIONS`.

## Part D of the inventory (2026-11-04)

The marks «Por reescribir» of the code, reviewed. One gap: 0x633AE0 (is a
siege going on?) said «no» whenever the town's siege object had an army; now
0x629C30 on the army, as the game. Scenario **`siege_sale`** (saves 3 and 5):
a siege made with the game's code and direct calls to 0x4DAF10 (a building's
sale price) with the army besieging, without besiegers of type 0, retreating
before and after [+0x6A], with the flag (60 %) and in a town without a
siege: the 6 calls equal (the price halved while it besieges; p3vita gave
the whole price before). `siege_branches`, `siege_ops`, `siege_gates`,
`siege_pitch`, `retouch.py subasta`, `subasta_ajuste` and `asedio` equal;
the world 7 days in the 12 saves, 0 different.

## Part D: the unchecked branches of operations.cpp (2026-11-04)

The last block of part D, the branches marked «Sin comprobar con el
oráculo», file by file (`ENCARGO_SIN_COMPROBAR.md`). `operations.cpp` had
30 (one more than the count, written «sin comprobar» in lowercase): all
checked with four new scenarios of `retouch_unchecked.py`, operations run
with the game's executor while recording 0x535760, each branch a target
(`@A>B` for the early returns). Only comments changed in the simulation.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `operation_guards` | 0x7B with a town out, the slot 6 and the slot 4 (the jump for 3..5); 0x7A with each town out and a town whose [0x83F] is a merchant; 0x37, 0x87, 0x61 and 0x81 with a merchant out; 0x61 with a price over the money; 0x2C with a town out; 0x38 less than 40 days ahead; 0x7C on a past day; 0x7F and 0x60 with a tick not to come; 0x80 with a queue of 0x80 records (save 5's own; the others lowered for the call); 0xB8 of kinds 5 and 0 (the pirates' ships); 0x78 with the 16 entries of [0x6DD7C0] in use; 0x7E with 18 towns without the bit 0x40 | 1, 3, 5, 7 | 21 calls equal in each, 20 of 20 targets |
| `operation_convoys` | 0x1E and 0x1F with a convoy out of the table, its leading ship out, and in port with a leading ship that can't sail ([+0x3F] = 0); 0x1E asking for more than the owner has (1000) and with the owner in debt (−500: nothing) | 1, 3, 5, 7 | 9 calls equal, 7 of 7 |
| `operation_loans` | 0x29 with a town out, an AI merchant lending without the amount, and lending (0x4F8FE0: his reputation in the town) with the tavern's slots 1 and 4 and the kinds 2 and 9 (→ 4) | 1, 3, 5, 7 | 4 calls equal, 6 of 6 |
| `operation_sale` | 0x28 with a town and a merchant out, a merchant without an office in the town, the bit 0x10 of [0x2C8] with the building's cell without the bit 0x80 and with it (the auction), and a cell with no building (0x4FF2D0) | 3, 5, 7 (in save 1 no AI office has a building in its lists) | 6 calls equal, 7 of 7 |

With four details broken on purpose (0x7E not writing past [+0x17], the
0x1E taking 1 from an owner in debt, the 0x29 kind 9 taken as 3, the 0x28
cell test the other way round) the comparison caught each one (the next
event record, the owner's money and the convoy's [+0x20], the lender's
reputation [+0x120 + 12·town], the two calls with the bit 0x10). The old
`retouch.py` scenarios of these operations (`eventos_op`, `temporada`,
`red`, `subasta`, `fiesta`, `boda`, `hijo`, `propuestas`) again in saves 3
and 5: equal.

Found on the way:
- **0x7E doesn't look how many towns fit** (0x53F91E..0x53F941; certain,
  seen in the oracle): the towns without the bit 0x40 of [0x2C8] go to
  [+0x8 + k] of the new event 0x1F with no limit, so from the 17th on they
  overwrite the next record of the queue (its tick), or go past the
  queue's heap block if the record is the last one (save 5: record 0x7F of
  0x80; p3vita can't write there). It doesn't happen in a game: 12 of the
  24 towns lack the bit and at most 2 more can be founded.
- **0x28 doesn't look whether the cell is in the grid** (0x53D213, only in
  a town with the bit 0x10 of [0x2C8]): the AI always sends its own
  building's cell, so only the interface or a network game could read past
  the grid. p3vita doesn't read there.
- The marks undercount: 15 more «sin comprobar con el oráculo» are written
  in lowercase inside other sentences (most where the game reads past a
  table), in the files still to do and in `merchants.cpp`.

## Part D: the unchecked branches of events.cpp and events_towns.cpp (2026-11-04)

`events.cpp` had 43 marks: 36 checked with 5 new scenarios, 7 unreachable
(explained in the code). `events_towns.cpp` had 45 (and its header, which
described the convention): 40 checked with 7 new scenarios, 5 unreachable.
Only comments changed in the simulation. New for the oracle:
`probes_unchecked.cpp` repeats 0x4DAFE0 (its price and tick in scratch
globals), 0x4DAB00 and 0x50E000 (the type in a scratch global);
`unchecked.sh` passes tick_probe the save's players' names (`--names`, as
`ret2f.sh` does), which the first names written by the players need. With
that, every older scenario of `retouch_unchecked.py` again in its saves:
the same as before (the two known exceptions: `housing`'s target never
reached, `siege_fixes`'s call different on purpose); the world 7 days in the
12 saves, 0 different.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `event_queue_branches` | the queue called directly with an event 0x37 (a merchant may trade again in a town; made by 0x4E62F6) and an event 0x04 of a merchant out of the world; the grain event 0x00 with [0x6DF31C] and in a network game (operation 0x83); the queue without a free record (0x4D8CF0 reserves 0x80 more: the new ones zeroed, as the oracle's heap) | 1, 3, 5, 7 | 4 calls equal, 5 of 5 targets |
| `ai_debt_branches` | 0x4F42B0 in a network game; 0x4F9580 with a town out and a reputation over 32758; 0x4F4A20, 0x4F4B40 and 0x4F4E50 with [0x6DE52A]; 0x4F4A20 for a merchant with [+0x8] & 4; 0x4F4E50 under −50000 with houses (0x4F5A20 looks at them), with nothing on sale (bankrupt, operation 0x65) and with a building in an auction (0x4DB220: the loan) | 3, 5, 7 | 9 calls equal, 11 of 11 |
| `sale_branches` | 0x4DAF10, 0x4DAFE0 and 0x4DAB00 with a town and a record out; operation 0x28 twice on a building (on sale already: the phase-1 wait), on a second one with the settings' [+0xD] at 0 (added to the auction), on a town with an auction in phase 2 (added), on a building whose owner lacks the town's bit; 0x4DAB00 on a record of no merchant | 3, 5, 7 | 20 calls equal, 12 of 12 |
| `ice_storm_branches` | 0x4E45C4 on day 0x3A, on day 0x30 with an ice of 1 (melts below 0) and on day 0x10 with the speeds 3 and 4 and a level going up; 0x4E43E4 with a ship of [0x6DD7C0] where its storm would go (found first with the same rand state, not recorded) | 1, 3, 5, 7 | 5 calls equal, 4 of 4 |
| `jobs_captains` | 0x4E8E24 with 70 people, with [0x6DF31C], with [0x6DE52A], with no more merchants than towns (the count lowered); 0x4E2634 with every tavern but one empty (a new captain, 0x526A50 with 1: 0x4FDF50 not young) and [+0xC] at 0x1A | 1, 3, 5, 7 | 5 calls equal, 7 of 7 |
| `debt_mail_branches` | a debt paid with a ship's cargo past 65000; a debt of a debtor out of the world; 0x4D6780 for a merchant out and with an old letter of type 0x90 in the player's chain (cut; the free list lost); operation 0x12 for a ship out and one without a captain | 1, 3, 5, 7 | 6 calls equal, 6 of 6 |
| `fire_branches` | four fires: the nearest building's owner a merchant without an office there; its owner 0xFF (not in the town's list); the player's store (0x500C30); a burning list with a tower 0x32 and a building with [+0x6] 0x40 | 3, 5, 7 (in 1 the player has no store) | the queue's call equal, 5 of 5 |
| `wedding_feast_branches` | weddings of a merchant out, of one whose [+0x28] passed, of one whose [+0x13] is over his fleet, and of the biggest fleet in a town with [0x2C8] & 1 in a network game (a crayer, [+0x138] = 0x15); the player's feasts in a town without his office and with his reputation −100 and 100 inhabitants; 0x50E000 with a strength (the interface's and the new game's); 0x531470 on a town out and, through 0x5316E0, with an office of no merchant | 1, 3, 5, 7 | 6 calls equal, 11 of 11 |
| `event03_branches` | 0x4DE790 with [0x6DF31C]; 0x4DCEA0 with the player's administrators at 0xF0 (+0x2B overflows; the rand state and the phase chosen); 0x4DDA40 with [0x6DF31C], no more merchants than towns and [0x6DE52A]; 0x4DCBF0 with every town on fire; an office under the number of merchants freed and opened again (operation 0x5D: no news 0x0D) | 1, 3, 5, 7 | 11 calls equal (0x4DCEA0 and 0x4DCBF0 also inside 0x4DDA40), 7 of 7 |
| `child_names` | 0x4F69B0 with 2 and 3 children and the first name the player's own, the players' index 85 and past them (110); with a sister whose name the first rand() gives (> 0x7F: a woman's) | 1, 3, 5, 7 | 7 calls equal, 3 of 3 |
| `yard_branches` | operation 0x2C with the yard's level below 0, a cog in a town with [0x2C8] & 1, the shipyard's bit off, no money without force, and the player's order | 1, 3, 5, 7 | 5 calls equal, 5 of 5 |
| `captain_retire_branches` | events 0x27 with the ship in the states 0, 4 leading a convoy, 5, 7 (its captain already free: 0x5098B0), 12, 8, 9, 10 and 0x15; a captain out; a ship whose captain isn't the event's (found in the player's first ship) | 1, 3, 5, 7 | the queue's call equal, 10 of 10 |

With details broken on purpose the comparison caught each one: the new
event records' links, the event 0x37's bit, the phase-1 wait, the ice's
speed table, the event 0x08's 3, the 65000 cap, the letters' chain, the
tower, the guests, the captain already free, the first names' lengths and
the player's ship's name. Two didn't change anything and couldn't: a fleet
of 0 or 1 gives the same dowry.

Unreachable (explained in the code): in `events.cpp`, an auction's search
past day 0x190 (nothing blocks a day past 0x180), the best building of
0x4F5A20 with the setting off (the uninitialized rent is 0, as the oracle's
zeroed frame), the person's kind over 5 in 0x4E8CA4, the room over
0x78 − people in 0x4E8E24, a new captain's [+0xA] over what is left, and an
order's price under 1 (63 at least); in `events_towns.cpp`, a letter setting
past 9, a 0x71 without its record, a feast's share over 0x63, a dowry ship
without room and the event 0x03 without merchants. Found on the way: the
interface's operation 0x3C (0x535ECA, putting a building on sale) calls
0x4DAB00 with no check of its own; p3vita doesn't run it yet (a player's
action, phase 5). And a limit of the targets: an edge `@A>B` can't be seen
when B is the instruction right after A (the jump table of 0x4DDC00 at
0x4DDCF5); then an `@B` target does.

## Part D: the unchecked branches of events_mayor.cpp (2026-11-04)

31 marks: 28 checked with 4 new scenarios, 3 not reproduced or unreachable
(explained in the code). Only comments changed in the simulation.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `alderman_hanse_votes` | the Alderman's election (0x4DBBD0, phase 0, the event at the head) with every Hanse town's mayor a merchant but one's and two merchants with [+0x37] = 4: that town of 3000 (the least half the most − 1); then three citizens' towns of 17, 20 and 21 (the most 0x40, the least 0x10); the Hanse's vote (0x4DC1F0) with the player's rank 6 (a weight of 2) and in phase 5 with [+0x15] = 2 (retouched: phase 0 leaves it at 0) | 1, 3, 5, 7 | 4 calls equal, 5 of 5 targets |
| `ship_making_branches` | 0x507D60 in the modes 0, 1, 3 and 4 and with no free slot (0x40 more, zeroed as the oracle's heap); 0x52A8D0 with a level below 0 and an extra size past the most; 0x4F4400 with [+0x470] at 0; 0x509250 selling a big ship to a merchant whose home has [0x2C8] & 1 | 1, 3, 5, 7 | 9 calls equal, 9 of 9 |
| `auction_phases` | the queue with auctions at the tick: phase 0 with a town out (retouched: the game makes them with a town); phase 2 with only [+0xC] (a ship, a building) and with nothing; phase 7 with a town out (retouched), a ship without owner sold to the player (the seller's name from the tick in his letter 0x5D), unsold, and a building's auction going on with its second building; phase 9 | 3, 5, 7 (in 1 no AI office has two buildings) | the queue's call equal, 9 of 9 |
| `building_sale_branches` | 0x4F4550 (an AI bid) for houses of classes 1 and 2 with one of the class in the works list, for a fisherman (category 2) with [0x2CC] at 2000, with the town's offices and without; 0x5256F0 for a building whose owner has no office there, the third of a list (the walk takes more than a step) and to a buyer without an office (0x5308A0 makes one) | 3, 5, 7 | 7 calls equal, 6 of 6 |

With details broken on purpose the comparison caught them: the clamp
0x10 of the least (with the towns of 17, 20, 21: their shares of the
votes), the rank 6's weight, the new ships' state after the table grows,
the mode 3, the ship's size cap, the bid's factor, the sold ship's base
and the seller's name. Not every detail shows in the state: with a single
town among the candidates its weight is the whole one whatever the least
is, and the shares are floors of about 38 votes, so the clamps of the most
and of the least only show in states like the one chosen.

Not reproduced: the eleventh of a merchant's ship lists (0x4F5900; it isn't
saved and nothing in the simulation fills one), and a ship sold with a trade
route (0x509250 → 0x4D4DD0 on the routes object, which no save has: phase
6). Unreachable: a building's buyer letter with an owner who isn't a
merchant (0x4DAB00 only puts merchants' buildings on sale).

## Part D: the unchecked branches of events_rare.cpp (2026-11-04)

66 marks (and one more written over two lines in 0x4E4A44), in two parts:
the events 0x0E, 0x1C, 0x1E, 0x1F, 0x25, 0x26, 0x30, 0x31, 0x38 and 0x4DB100
first, then the council 0x2E, the Hanse's tasks (0x532C50, 0x4EAFE4) and the
expeditions (0x4E6A54). 62 checked with 5 new scenarios, 3 unreachable and 1
where the game fails (explained in the code). One branch of p3vita was
wrong and is fixed (below); the rest, only comments. New for the oracle:
`probes_unchecked.cpp` repeats 0x4DB100 (a building out of the auctions),
and the scenarios' block hooks follow 0x4E9A94 (for an edge whose second
block is the next instruction).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `game_end_branches` | the end of the game (0x4E4A44, called on one event record rewritten each time, with the game's start [0x6DE4AC] chosen for the branch): the goal 1 (rank 4) with the limit passed, the player at rank 4, an AI merchant at rank 4 with the settings' [+0xD] at 0 (not counted: a month after the tick of the event record of index the merchants' number), clamped to the limit, with 20 merchants and without a limit; the goal 2 (a mayor) and 3 (the Hanse's head) the same way, with an AI mayor or head not counted, no event 2 in the queue and the first event 0x20 of the array; the goals 4 and 5 before and at the limit; the goal 6 under and over the people (town 0 gets 70000 more: the saves have under 70000); a goal 7 | 1, 3, 5, 7 | 25 calls equal, 32 of 32 targets |
| `siege_fire_branches` | the queue called directly with the siege's fires 0x25 (a wall piece in works, a cell with no piece, burnt out with an empty burning list and with one without it) and 0x26 (a town out, the types 0x28, 0x32 and 0x33, a merchant's building without his office in the town and with it but not in its lists, one in works, one of type 0x29 with a merchant's owner, one of no merchant out of [0x764], a town with [0x2C8] & 0x8000, burnt out and not in the burning list), the tax 0x31 of a town out and the monuments 0x38 (a town out, a merchant out, another 0x38 of the mayor later in the queue, the town's first 0x2D a merchant's); 0x4DB100 with a town out, a record out, an auction with another lot (kept) and alone (removed); the plague 0x4E9094 of a town out and with the tick & 0x7F the next office's (the administrator leaves, 0x5098B0; the first free captain given to the office if it had none) | 1, 3, 5, 7 | 12 calls equal (0x4DB100 also inside the fires), 27 of 27 |
| `council_task_branches` | 0x4E9A94 (event 0x2E at the head; the world's tick with its low byte 0 shares the votes, 0xFF with the event's counts them): a town out; the extra tax recent, with the share between 10 and 90, over 90 and under 10; the wall with [+0x15], with works pending, and without them and with [0x78C] = [0x78E] (0x4FAC70); [0x9A0] with [0x2C8] & 0x10 and the weight between, under 100 and over 0x398; the tax per head under and over the town's rate; a proposal 4; passed: the extra tax (an event 0x31), the wall's side 2 (the point 1 out of the grid: 0x522B20), [0x9A0] under 0x8000 and at it, the tax per head (0x52A150). 0x532C50 (on a new event) past the queue, of another kind, with the merchant the count; the kind 1 with a town out and with [0x76C] & 0x8000; the kind 2 with a ship out, not in state 0x12, without a captain, with the captain's names and another first or family name; the kind 3 with the object 5 and a missing one; the kind 4 with a town out; a kind 5. 0x4EAFE4 (the event 0x32 at the head, no merchant, [+0xE] 0x3F): two AI merchants with [+0x37] 2 (the lowest gets it), and none | 1, 3, 5, 7 | 37 calls equal (0x532C50 also inside 0x4EAFE4), 36 of 36 |
| `expedition_branches` | 0x4E6A54 (event 0x12) on a new event with a convoy out of the table, and the save's expedition arriving as the player's (the report 0x63 reaches him) without a guide (0x512B20 with 0xFFFF) | 7, tut0, tut1, tut3, tut4 (the saves with an expedition under way) | 2 calls equal, 2 of 2 |
| `pirate_event_branches` | 0x4DFD44 (event 0x1E): the state 0 over without and with [0x2C8] & 0x600 (the state 4), the state 1 going on and over with a mood of −20 (the town's [0x2C6] back), the state 2 over and a state 5; 0x4E0334 (event 0x1F, its first slot the town): before March, the kinds 4 (six low moods), 2 (a pirate object of 600) and 1 (a business over 950 with 200 workers) with the other kinds' conditions emptied, and the operation 0x84 with every Hanse town's mayor the player but the last one's, an AI merchant; 0x4EA594 (event 0x30 at the head) without a task tick, and of kind 5 with an AI head | 3, 5, 7 (save 1 has no world records: the kind 1 needs one) | 12 calls equal, 15 of 15 |

With details broken on purpose the comparison caught each one: the goal
1's clamp, the goal 2 without the settings' test, the life of a wall piece
in works, the empty auction not removed, the administrator kept, a merchant
without an office going on, the bit 0x8000 skipped, the later 0x38 not
seen (its town has a monument, so the event would have gone on), the
town's [0x6F0] and [0x2C6] of event 0x1E, the kind 2's pirate in the
operation 0x84 (the queued operations are compared), the kind 5 of
event 0x30, the recent extra tax, the wall's 9/10 with [+0x15], the double
people with the bit 0x10, the passed tax per head and [0x9A0] at 0x8000, the
family name in 0x532C50, the task's new tick in 0x4EAFE4, the name of an
expedition without a guide in the report (the letter's text is compared)
and a convoy out going on. The older scenarios through the file again
(`re/emu/sesion8/old_rare.sh`: `retouch.py` `impuesto`, `monumento`,
`incendio` and `retouch_mail.py` `pirate_hunt`, `council`, `hanse_task`,
`hanse_task_ai` in saves 3 and 5, the seven `expedition*` in tut0 and
tut1): equal.

Found on the way:
- **p3vita had the operation 0x84's mayor the other way round** (0x4E0834,
  fixed): the pirates' season looks, from a random town, for the first one
  with [0x2C8] & 0x40 whose mayor isn't human, a citizen or an AI merchant
  (its names go in the operation); p3vita took the first human mayor and
  skipped the AI ones. In the saves those mayors are citizens, so the world
  didn't show it. With every such town a human's the game would loop
  forever, which can't happen in a game (a merchant can only be the mayor
  of his home town, 0x528CF0). The scenario's first version did that and
  hung the oracle (a loop inside Unicorn: `re/emu/sesion8/one.sh` runs one
  save with `timeout -s KILL`).
- 0x4E4A44 without a limit (the index 14, 15 or past 18) reads an
  uninitialized local ([esp+0x10]); the scenario zeroes the function's
  frame at its entry (as `ZEROED_FRAMES` does for 0x4F5A20), which is
  p3vita's 0. With the goal 3 and no event 0x20 in the array the game would
  read the address 0: the Gobernador's election never leaves the queue.
- Unreachable: an office without a merchant in a town's list (event 0x31: a
  freed office leaves it; the game doesn't check and would write past the
  merchants), and a fire 0x26 on a record past the count (the siege's
  groups are the town's buildings; the game would read the address 0).
- The game's end window (0x469380, 0x469AF0 and the ranking 0x4220B0 on
  *0x6CBB30) runs in the oracle without trouble; it only writes the
  interface's objects.
- An expedition's convoy without a guide when it arrives: the report takes
  the guide's name from 0x512B20 with 0xFFFF, which gives the text of
  [0x6C0CB4] (p3vita's `GameText::ShipUnnamed`); in a game a convoy always
  has one. Unreachable: a sunk ship of an expedition convoy without a
  merchant (0x502B20 reads through a null pointer; the convoys 0x501680
  makes have no expedition route). The game fails: a sale of less than a
  barrel or a load divides by 0 (`idiv` at 0x52C5B6; in the roadmap's
  bugs), which p3vita skips.

## Part D: the unchecked branches of the mail, events_big.cpp, merchants.cpp and the ships' trade and AI (2026-11-04)

17 marks: 11 checked with 4 new scenarios, 5 unreachable and 1 where the
game fails (explained in the code). Only comments changed in the
simulation. New probes in `probes_unchecked.cpp`: 0x4D6530 (sending a
letter without a buffer; the letter in scratch globals, and the date the
game writes back into it) and 0x500F50 (where to start looking for a site).
To let a direct call of 0x4D6530 run, the scenario adds its trampoline's
return address to the oracle's `MAIL_SITES` (the connected calls).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `mail_branches` | 0x4D6530: a letter of type 0x86 to the chronicle (which keeps any type), to a merchant past the merchants, to −3 (the owners of the offices of a town where the player has one: he keeps it; no caller of the game sends to −3), and to the chronicle with the free list's head past the entries (0x4D6B40 brings it down to the count and grows the mailbox) | 1, 3, 5, 7 | 4 calls equal, 4 of 4 targets |
| `site_start_houses` | 0x500F50 with house types (only the interface's 0x41B7B2 asks for them): the office with the most houses of a type, n 0 (the second) and 5 (the last), and a type it hasn't | 3, 5, 7 (save 1's offices have no houses in their lists) | 3 calls equal, 2 of 2 |
| `ship_trade_branches` | 0x526AA0 on a town without captains and with one that doesn't have the captain; 0x519920 with the ware 0 of the ship's town at 2000 and thresholds below 0, so that 0x52F030 asks for more than the store has (cut to it) | 1, 3, 5, 7 | 3 calls equal, 3 of 3 |
| `ship_ai_branches` | 0x519BA0 on an AI ship that may sail, in the states 11 to 15; 0x501BE0 with the convoy's guide in the state 1 and another ship's [+0x138] over the convoy's [+0x16]; a tick of the world with the player's first ship in port in the state 4, recording the ships' update 0x506720 (its handler 0x506A19 counts the player's ships, [0x6DD8A0]) | 1, 3, 5, 7 | 7 calls equal (8 in save 7), 3 of 3 |

With details broken on purpose the comparison caught them: the 0x86 type
let through (a letter of type 0x86 to the player isn't kept anyway: its
class is 0, so the scenario sends it to the chronicle), the town's offices
not written to, the free head not brought down, the counter of the houses
(with three of a type, save 5), the cut to the store, the captain not found,
the state 12, the convoy's wait and the player's ships in port.

Unreachable: a letter's merchant out of range in 0x4D6680 (the offices of a
town's list always have one), a negative code other than −1..−3 (no caller),
the court letters of events_big.cpp with neither [+0xA] nor [+0x9] a merchant
([+0x9] is then a town: 37 merchants in the saves, 26 towns at most) and the
letter 0x6D of merchants.cpp with the Hanse's town [+0x8E] out of the towns.
The game fails: 0x52F030's `idiv` at 0x52F3B7 with a divisor of 0 or
INT_MIN / −1 (with the rising thresholds the game makes, the divisor is over
0).

## Part D: the unchecked branches of sailing.cpp (2026-11-04)

6 marks: 5 checked with 3 new scenarios, 1 not reproduced (a ship with a
trade route [+0x132]: 0x507FB0 releases it with 0x4D4DD0 on the routes'
object 0x6DD728, which no save has; phase 6). New: `Sailing::fn_50b030`
(a public door to the chase, `pursue`) and the probes of 0x50B030 and
0x507FB0 in `probes_unchecked.cpp`; `retouch_unchecked.py --first-arrival`
(hidden: another process runs a copy of the world to find which ship arrives
first, as two oracles don't fit in one process).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `ship_delete_branches` | 0x507FB0 on a ship out of the table, the first of the free list, and a pirate's ship (out of the pirates' lists) | 1, 3, 5, 7 | 3 calls equal, 3 of 3 targets |
| `pursue_branches` | 0x50B030 on an AI ship at sea: in the state 0x11; raiding a ship in port, one in the state 0x13 and one far away; not raiding, a merchant's ship; in the state 0x16 a pirate convoy's ship out of the list by x (far away, so that only that test drops it) and a pirate far away (kept); near a raiding ship (20, 10 away) a cog at the ticks & 7 1 and 0 (the new heading), a snaikka at 0 and a cog in the shallows. Not the battle when it catches it (0x50B250: the battles' piece 4) | 3, 5, 7 (in save 1 no pirate is in the list by x) | 11 calls equal, 11 of 11 |
| `raid_arrival` | the AI ship at sea that arrives first (found by `--first-arrival`), raiding ([+0x15C]), its port closed ([0x2C8] & 0x200): the ships' update 0x506720 tick by tick until it arrives (0x506E19: first of the sea's list again, without a town; 0x50BA80 finds no Hanse fleet) | 3, 5, 7 (in save 1 another ship enters that port first) | 6, 36 and 6 calls equal, 1 of 1 |

With details broken on purpose the comparison caught them: the pirate's
ship left in its pirate's list, a free ship deleted again, the route kept
when the raided ship is in port, the target dropped in the state 0x16, the
shallows' rectangle, the pirate out of the list by x (alone: with the state
0x16's broken too, the two give the same) and the raiding ship not put back
at the head of the sea's list.

## Part D: the unchecked branches of the convoys (2026-11-05)

14 marks in `convoys.cpp`, `convoys_sea.cpp`, `convoys_port.cpp` and
`convoys_members.cpp` (and the state 4's, written over two lines): 10 checked
with 2 new scenarios, 3 unreachable, 1 not reproduced. Only comments changed.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `convoy_states` | a tick of the world recording the ships' update 0x506720, with AI convoys in port (waiting, put in the state 0) with [+0x14] & 0x10 (disbanded), led by a ship given to the player with its trade route's bit (no routes: interrupted), and with another destination (it sails: 0x519B50 for each AI ship, a destination unlike their [+0x13B]); convoys in the main list put in the states 4 (with the town 0 and without a town), 9, 0xA ([+0x16] 5) and 5 (a state the switch doesn't take: disbanded) | 1, 3, 5, 7 | 1 call equal, 8 of 8 targets |
| `convoy_ship_branches` | 0x50A580 with a convoy out of the table; 0x502110 with a convoy at sea whose guide has no hull (0x5017F0); 0x501EB0 with a convoy in port whose second ship has no sailors (it leaves the convoy) | 1, 3, 5, 7 | 3 calls equal, 3 of 3 |

With details broken on purpose the comparison caught them: the disbanding
by the bit 0x10, the player's ship's notice, 0x519B50 (only once the
destination differs from the ships' [+0x13B]: before, it changed nothing),
the state 0xA's countdown, the state 5's disbanding, the new guide and the
ship without sailors. The first version put a convoy at sea in the state
0xC: 0x509F80 takes ships out only in the states 0..5, 0xF and 0x12, so the
«any other state» branch (0x507C7F) loops forever with any other state, in
the game as in p3vita; in a game only the state 5 gets there (the convoys in
6 and 0x14 are out of the list).

Unreachable: a convoy's route index past its points at the end of the route
(`convoys_sea.cpp`), a pirates' convoy at a closed port (they returned
before), and the check after the loop of 0x503B50 (the loop returns first).
Not reproduced: the node a sunk ship adds to the diet mission's list (event
0x34, [+0x8]), which p3vita doesn't keep.

## Part D: the unchecked branches of the battles (2026-11-05)

The last 8 marks of part D, in `battle/`: 2 checked with a new scenario,
6 unreachable. Part D is closed: no «sin comprobar con el oráculo» is left.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `battle_branches` | the operation 0x91 (0x540520) of a pirate convoy's ship, its guide a privateer of the player, taking an AI merchant's ship at sea (out of the sea's list first, as in a battle: the player gets its worth and the letter 0x30); 0x50BFD0 on a pirate convoy (out of the list of convoys at sea and its guide out of the list by x first, as at a battle's start) with a sunk ship with a captain, beaten by the player; 0x509250 selling the player's ship to no merchant (it turns pirate) with a town out | 3, 5, 7 (save 1 has no pirate convoy of two ships) | 3 calls equal, 4 of 4 targets |

With the letter 0x30's amount broken on purpose the comparison caught it
(the letter is compared). The scenario's first versions hung the oracle in
0x504970 (the towns' wares on the way): the taken ship still in a port's
list, and then the convoy still in the list of those at sea, which
0x50BFD0 puts it back into, made a ring of a list; a battle takes them out
first (0x50BC40).

Found: **the letters about a pirate captain sunk by a merchant's convoy are
never sent** (0x50C1C7..0x50C20B, a game bug): 0x50BFD0 deletes the sunk
ship (0x507FB0, which frees its captain: [+0x42] 0xFFFF) and only then looks
at its captain, so the letter 0x54 and the news 0x2A never go out and
0x4F8D90 always gets «no captain». Seen in the oracle (the ship deleted, the
jump at 0x50C20B taken). Fixed behind `fix_game_bugs()` (the user's
decision): the captain the ship had, looked at before 0x507FB0, as the
broken-up convoy's path does (0x50C7EC). With `tick_probe --fix-game-bugs`
(`re/emu/sesion8/uc_fix.sh battle_branches:3`) the call of 0x50BFD0 differs
there: the player's reputation in the towns (0x4F8D90 with a captain) and
the letters; without it, equal.

Unreachable: the side a pirate beats past the merchants (`battle_end.cpp`)
and the side that takes a pirate's ship (`capture.cpp`): pirates don't fight
each other and a side's owner is its ships' (`battle_setup.cpp`), a merchant
or 0xFF; a plundered ship's owner neither 0xFF nor a merchant
(`capture.cpp`); the privateer's random merchant past the merchants
(`pirate_objects.cpp`: a random AI's index plus the humans at or before
it); and the news of a sunk pirate with a side past the merchants but not
0xFF (`ship_step.cpp`).

## The player's actions: buying and selling (2026-11-05)

The first of the player's actions (`ENCARGO_ACCIONES_JUGADOR.md`; the table of
the codes, [formats/operations.md](formats/operations.md)): operations 0x02
(0x537450) and 0x01 (0x537340), rewritten literally in `trade.cpp`
(`fn_537450`, `fn_537340`, with 0x52F3E0 and the merchant's statistics) and
run by `run_operation`; the viewer queues them with the bytes the market window
builds (`player_actions.cpp`: the steps 1, 5, 50 and all, clamped by what the
window keeps of the town, 0x4AAB10, and of the ship, 0x4AA9D0). New for the
oracle: 0x01 and 0x02 in `OPERATIONS` (`town_oracle.py`), probes of the prices
0x52E430 and 0x52E1D0 (`probes_unchecked.cpp`), `player_ops buy` and `sell`
(the market's bytes from the values the window reads), and in
`retouch_unchecked.py` `player_op` and `run_bytes` (an operation as the viewer
builds it, run with the game's executor).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `trade_window` | the viewer's bytes: the player's first ship in port, rich, buys beer (barrels) and grain (loads) with each step and sells them back with each step; grain by 50 with room for 3 loads; beer with the hold past its capacity (the window sends −20000; nothing is bought) | 1, 3, 5, 7 | 16 calls equal, 3 of 3 targets |
| `trade_branches` | operations made by hand: buying in a town out, in another town than the ship's, banned ([+0x608]), more than the store (rounded to barrels and loads), with the hold past its capacity, with 100, 0 and 1 coins, 1100 of beer with a coin less than its price, 40 barrels of a store of 41 with a coin less than the price of 10 (0x52F3E0 climbs barrel by barrel), 0, −200; selling in a town out, banned, more than the cargo, in another town (0x537340 doesn't look) | 1, 3, 5, 7 | 20 calls of 0x535760 and every price call (0x52E430, 0x52E1D0) equal, 18 of 18 targets |

Also `compare_save` (`save_oracle.py`, random trades with the game's handlers
on every merchant's docked ships), now on the rewritten handlers: 2000 per save
in the 12 saves, 0 different (`re/emu/sesion9/trade_check.sh`). With details
broken on purpose the comparison caught them: the sale paid with the store after
the sale (`trade_window`, 6 calls) and 0x52F3E0 climbing two barrels at a time
(`trade_branches`, saves 1 and 5; in 3 and 7 both ways end on the same amount).
Taking a ship's flag 0x517770 (4) away from the sale wasn't seen: the purchase
before it (0x517FE0) sets the same bit. Careful: PowerShell's `Copy-Item` keeps
the copied file's date, so a file put back with it isn't rebuilt by make
(`touch` it).

The world 7 days in the 12 saves, 0 different; the old scenarios of
`retouch_player.py` (`take_road`, `give_road`, `vote_self`, `diet_yes`), equal.

## The player's actions: the crew and the captain (2026-11-05)

Operations 0x04 (0x537C20, with 0x4F6CA0 and 0x4F6BD0), 0x05 (0x537DD0), 0x06
(0x537EE0) and 0x07 (0x538000, with 0x526B00), in `town_tick/ship_operations.cpp`;
their windows' bytes in `player_actions.cpp` (`player_ops hire-sailors`,
`dismiss-sailors`, `hire-captain`, `dismiss-captain`). The letter 0x04 of 0x537EE0
(0x537FC6) joins the oracle's `MAIL_CALLS`.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `crew_ops` | the viewer's bytes on the player's first ship in port: hiring 5, 1000 (cut to the room), with a quota of 2, with 1 unemployed (0x4F6CA0 gives 0), with the owner 0xFF and 3 unemployed, in a convoy, without sailors with and without a captain, at sea, a ship out; dismissing 3, all, more than it has, with a low morale, none, at sea; the captain dismissed, again (none), hired back (the letter), one not in the list, a town out, in the state 4; the ship made a convoy's guide (the game's 0x509B90, after 25 sailors and 7 guns) dismissing its captain (0x50A580) | 1, 3, 5, 7 | 28–29 calls equal, 24 of 24 targets |

With the morale's drop divided by the sailors instead of the sailors + 1 and
the quota not lowered, the comparison caught both (8 calls). The world 7 days in
the 12 saves, 0 different.

## The player's actions: repairs (2026-11-05)

Operations 0x03 (0x5357AA → 0x52ACD0, the cost 0x52A9E0) and 0x1D (0x539990,
0x52A950), in `town_tick/ship_operations.cpp`; their bytes in
`player_actions.cpp` (`player_ops repair`, `repair-convoy`). The letter 0x02 of
0x52ACD0 (0x52AEDD) joins `MAIL_CALLS`.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `repair_ops` | the viewer's bytes on the player's first ship in port: without damage (the letter 0x02), half its hull rich and poor, damaged less than the hull / 100, the town's [+0x818] at 2, 5, 10, 15 and 25 (the five rates), the ship given to an AI merchant in debts and to no one, made a convoy's guide (rich, poor, without damage), a ship out, at sea, in the state 4; 0x1D on that convoy with its town out, in its town, in the state 4, and a convoy out | 1, 3, 5, 7 | 21–22 calls equal, 24 of 24 targets |

Broken on purpose and caught: the rate above 20 and the least damage (2 calls);
0x1D without the expenses [+0x4AC] (1 call). Seen in the code (roadmap, «Corregir
los fallos del juego»): the letter 0x01 of a paid repair is built and never sent,
and the rate above 20 goes up again; both fixed behind `fix_game_bugs()` (with
`uc_fix.sh repair_ops:3` only the 9 repairs the player pays differ: the mailbox
and, at the level 25, the price). The world 7 days in the 12 saves, 0
different.

## The player's actions: the ship's windows in the viewer (2026-11-05)

The viewer's tavern, shipyard and ship's window queue the operations of the
sections above; what decides their bytes is what each window lists and offers,
rewritten in `player_actions.cpp`: the ships of 0x504AC0 (`window_ships`, its
modes 0, the tavern's sailors; 1, the shipyard's repairs; 3, the ships that can
hire a captain), the tavern's captain (0x5269A0, already in `ship_trade.cpp`),
the sailors it says there are (0x4F6CA0, or above 50 a number from the roll
the window takes with `rand()` when it opens, 0x5CC479: `tavern_sailors`,
`tavern_roll`) and the repair's operation (0x03, or 0x1D for a ship in a
convoy, 0x5F9327). The game's list is on the heap, so the scenario calls
0x504AC0 through a copier in the oracle's sentinel page (`WINDOW_SHIPS`,
SENTINEL + 0xF80) that copies it into the scratch globals 0x6DFF00, and
tick_probe's probe at that address writes p3vita's there; 0x4F6CA0 has a
probe of its own. The oracle replaces `rand()` (`_rand`), so the roll isn't a
recorded call: the scenario runs the window's own code (0x5CC479..0x5CC4AC,
then 0x5D03A5..0x5D03F3) and compares the roll's float and the number shown
with `player_ops tavern-sailors`.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `ship_windows` | the three lists on the player's first ship in port: as loaded, marked [+0x136] & 1, in the states 1 and 2, damaged and whole, without and with a captain; made a convoy's guide (0x509B90) with another ship of his chained in without a captain, the convoy's flag 2 and its states, its members damaged or not, the guide marked; a merchant out of the world. The tavern's captain: all free, the first busy, one kept for the player behind a busy one, one kept for another merchant, none free, an empty list. 0x4F6CA0 with 1, 3 and 200 unemployed and quotas 2, 30 and 100, and the tavern's count under and over 50. Then the viewer's bytes with the window's choices: the offered captain hired for the listed ship, the shown number of sailors hired, all of them dismissed, the convoy repaired | 1, 3, 5, 7 | 76 calls equal (50 lists, 15 of 0x4F6CA0, 7 of 0x5269A0, 4 operations), 29 of 29 targets, the tavern's count equal |

Broken on purpose and caught: the convoy's state in the repairs' list (≤ 2
instead of ≤ 1): 1 call different in saves 1 and 5. The world 7 days in the
12 saves, 0 different; `trade_window`, `trade_branches`, `crew_ops` and
`repair_ops` as before. The viewer without a window (save 1, Lübeck, with
`--debug-state damaged,tavern-captain`): 15 sailors hired of the 17 shown (the
ship's room), 3 dismissed, a captain hired (the letter «Contratación») and
dismissed, the ship repaired for 2,476 coins (the state 4); touching the
tavern and the shipyard opens them.

## The player's actions: the office (2026-11-05)

Operations 0x08 (0x538100, with 0x5180C0 and 0x4FF6F0: the cargo and the office
with their average prices), 0x58 (0x53D2B0) and 0x59 (0x53D3C0, with 0x5007A0),
in `trade.cpp`, run by `run_operation` and in the oracle's `OPERATIONS`; their
bytes in `player_actions.cpp` (the market window's modes 0 and 2, read in
0x4A8CF0: the window keeps two sides and the ship goes on the first one in
the modes 0 and 5; `player_ops office-to-ship`, `ship-to-office`,
`office-buy`, `office-sell`). The window's office side (0x4AA7C0) is computed
in the scenario as the viewer does and compared with the game's own, run on a
window of its own (its redraw 0x4AA2A0 skipped).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `office_trade` | the player's office in the town of his first ship in port (0x5D if he has none) with beer and grain; the viewer's bytes: the office buys and sells beer and grain with each step, the ship takes from it and gives to it with each step; by hand: 0x08 with a ship out, a ware out, the ship in the shipyard, an owner without an office there, a negative amount, the hold full, more than the office and the ship have, swords (pieces of 10) both ways; 0x58 and 0x59 with a ware out, 0 and a negative amount, no office; 0x58 with more than the stock and the office's town out; 0x59 with more than the store (barrels and loads rounded), 300 coins (0x52F3E0), none, a store of 0 into an empty stock | 1, 3, 5, 7 | 50–55 calls equal, 34 of 34 targets, the window's office side equal |

Broken on purpose and caught: the swords rounded to 20 instead of 10 (1 call,
saves 1 and 5; with 25 swords both gave 20, so the scenario moves 37). The
owner of an office that isn't a merchant (0x53D322) can't happen: 0x5308A0
finds the office by its owner. The world 7 days in the 12 saves, 0 different;
`trade_check.sh` (24,000 trades), 0 different; the other scenarios of the
player's actions as before.

Then operation 0x09 (0x538210, `trade.cpp`): the ship's artillery and hand
weapons with the office, read whole and rewritten literally (its two walks,
its unsigned compares, a big piece in the slot 23 that clears the slot 24,
i.e. the hand weapons' low byte); its bytes are the market window's mode 5
(rows 4..10; rows 0..3 send 0x08 for the weapons), with the window's counts
(0x4A8B3C, 0x4A8B7E) and a game bug of its weapons rows reproduced
(`player_ops artillery`, `weapons-to-ship`, `weapons-to-office`).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `office_artillery` | the office with pieces of each type (one weight not a multiple), hand weapons and weapons (no crossbows), the ship with free slots and two marked 7; the viewer's bytes: each type and the hand weapons to the ship and back, the weapons both ways (the crossbows: the bug's 0x09 of hand weapons); by hand: a town out, a ship out, the shipyard, another town, no office, hand weapons from the ship more and fewer than it has and to it with the hold full, small pieces fewer than it has (an even slot before a 6 skipped), a big piece in the slot 23, to the ship more than the office has and than its room, fewer than the slots marked 7 and than the free pairs, a convoy's guide without and with the convoy's flag 2 | 1, 3, 5, 7 | 62–63 calls equal, 27 of 27 targets |

Broken on purpose and caught: the small pieces not filling the slots marked 7
first (1 call, saves 1 and 5). The viewer without a window (save 1, Lübeck):
the player's kontor drawn and pointed at, the office's market (mode 2) buying
5 barrels of beer, the ship taking them (mode 0) and giving 1 back, the mode
5's rows; the world 7 days in the 12 saves, 0 different.

## The player's actions: the shipyard and the convoys (2026-11-05)

The third batch of the player's actions (`ENCARGO_ACCIONES_JUGADOR_3.md`, item 1):
the convoys 0x15 (0x509B90, already there), 0x16, 0x17 (0x539270), 0x18 (0x509D10
with 0x5039F0 and 0x4F8D20), 0x1C and 0x20 (0x539CF0) in `convoys_members.cpp` and
`simulation.cpp`; a convoy's trade 0x19, 0x1A (0x539300) and 0x1B (0x5396B0) in
`trade.cpp`; the shipyard's 0x0C (0x508660 with 0x52B670 and 0x52AAD0), 0x2D, 0x2E
(0x53CCE0 with the names object's 0x512D40, 0x512FC0, 0x512B20) and 0x2F (0x52B110)
in `town_tick/ship_operations.cpp`; their windows' bytes and what they offer in
`player_actions.cpp` (`player_ops create-convoy`, `join-convoy`, `leave-convoy`,
`convoy-buy`, `convoy-sell`, `office-to-convoy`, `convoy-to-office`, `order-ship`,
`cancel-order`, `upgrade`, `rename`). All in `OPERATIONS`; the letter 0x14 of
0x52B110 (0x52B288) in `MAIL_CALLS`; the port scene 0x6141D0 (0x16, 0x17) in `QUIET`.

New for the oracle:
- two copiers in the sentinel page, as `WINDOW_SHIPS`: `CONVOY_CHOICES` (the game's
  convoy window 0x40C170 on a window of its own, with the ship alone selected: its
  choices into the scratch globals) and `CONVOY_SUMMARY` (the market window's
  0x4AA4A0 in its mode 4, its redraw 0x4AA2A0 skipped: the convoy's units, what it
  holds and its capacity); tick_probe's probes make p3vita's (`convoy_choices`,
  `market_convoy_*`), and a probe of 0x52B670 (its 0x44 bytes in the scratch globals);
- the region `SN`: the ship names the players write (the names object's second list,
  on the heap: its buffer up to the offset of its last name), so that tick_probe
  rebuilds `SaveGame::player_ship_names` before each call; without it p3vita's
  list went out of step with the game's and the names object's buffer size
  ([0x6DDB80]) came out different.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `convoy_ops` | the player's first ship in port made fit to guide; the convoy window's choices as loaded, fit, with and without the guild's licence (the town with and without the bit 0x80); the viewer's bytes: a private convoy (and again: in one already), an AI ship into it (one owner), another ship of his into it, out of it (0x17), the guide disbanding it; a public convoy to another town and, into it, a ship with few sailors, a sixth of its hull, waiting longer, in another town, the bit 0x10, a big ship with the bit 4 and to a town of no big ships, an AI ship; the convoy of an event (states 9 and 0xA, events 0x23, 0x34, 0x24 in the phases 1 and 2: 0x5039F0, 0x4F8D20, the event's merchant byte); 0x16 and 0x17 with things out; 0x20 to another town, the same, waiting already, a town out, the convoy's town out, a convoy out; 0x1C | 1, 3, 5, 7 | 39–40 operations and 11 choices equal; 42 of 42 targets (34 in save 1, where the player has one ship) |
| `convoy_trade` | a private convoy of the player's ships (one in save 1) and his office; the viewer's bytes from the game's own summary of the convoy (0x4AA4A0): buying and selling beer and grain with each step, office to convoy and back; by hand: an AI ship chained in (it doesn't trade), more than the room and the store, short of money (900, 5000, 0, −100), a ware, convoy and merchant out, another town; 0x1B both ways, the first ship's room under a load and for one load, the office empty, no office | 1, 3, 5, 7 | 53–57 operations and 65–67 summaries equal; 25 of 25 targets |
| `shipyard_ops` | two ships ordered (0x2C, the viewer's bytes) and cancelled (0x2F: refunded, its work started, another merchant's, not ordered, a town out); the upgrade list (0x504AC0 mode 2); 0x52B670 for 1, 2, 3 and 0 levels, with his own timber, pitch and tools, the town without timber, short of money, at the level 2, of no merchant, a ship out; 0x0C to the levels 1 and 2 and with things out; rename: a short name, a long one (0x2E onto the last name), a game's name, the long one again, the short one again (one of the players'), 0x2E alone (a new name from the index's, with 12 characters taking the ship's number's bytes), on a type's name, and 40 names more (the tables grow) | 1, 3, 5, 7 | 105–106 operations and 10 costs equal; 35 of 35 targets |

Broken on purpose and caught: 0x20's days shifted 7 bits instead of 8 (1 call),
a convoy's sale paid with the store after it (8–10 calls), the names' buffer
grown 0x10 bytes before its end instead of 0x18 (1 call). Two readings of
mine corrected by the comparison: 0x4F8D20 does walk every town (its loop
goes back to 0x4F8D3D, before the two subtractions: no game bug there), and
0x52B670's days include the repair's (0x52AAD0 with 1).

The save after the renames (`re/emu/sesion11/names_write.sh`: the game's
`--write` after `shipyard_ops` and `tick_probe --write` from the state the
comparison ends in): the names' section is the same bytes (45 names; the file
851 bytes longer in both). That state has neither the header's [0x50..0x5B] nor
the events' extras, so those differ with any scenario (`office_trade` too).

The viewer without a window (`re/emu/sesion11/yard_shots.sh`): save 1 with
`--debug-state convoy-leader` (a private convoy formed and disbanded, the AI's
public convoy joined, the market with it, mode 4); save 1 with
`--debug-state shipyard-materials` (a snaikka ordered, its order cancelled with
the letter «Anulación», the ship renamed with a typed name, upgraded); save 5
(the player's convoy in the market, modes 4 and 3). The world 7 days in the 12
saves, 0 different; `trade_check.sh`, 0 different; the scenarios of the earlier
batches, as before.

## The player's actions: loans and company shares (2026-11-05)

The fourth batch's first half (`ENCARGO_ACCIONES_JUGADOR_4.md`, item 1): the
moneylender. Operations 0x2A (0x539F30, a loan paid off) and 0x2B (0x535C5A →
0x4D98F0 on the event queue, company shares), read whole (the table had them as
guesses) and rewritten in `operations.cpp`; the event 0x18 they make (0x4E8804,
the shares and their dividends each quarter, which p3vita didn't attend) in
`events_towns.cpp`, with its letters 0x62, 0x28, 0x27 in `MAIL_CALLS`; 0x2A and
0x2B in `OPERATIONS`. What the window decides, in `player_actions.cpp`: the loans
offered (0x51CE80), the townsmen's requests (0x51D160) and their terms
(0x51D270, which rolls the game's rand()), the debts and the loans granted
(0x4D9100, 0x4D9210), the shares on sale (0x4D9320, which may drop a second pool
of the player's company) and to sell (0x4D9620). The lists are on the heap: four
copiers in the oracle's sentinel page (`LENDER_LISTS`, SENTINEL + 0xC00 + 0x50·k)
call each one on the queue, copy its entries into the scratch globals and free
it; tick_probe's probes make p3vita's. 0x51CE80, 0x51D160 and 0x51D270 have
probes of their own (the window's buffer in the scratch globals). `player_ops
loan`, `pay-off`, `shares` give the viewer's bytes.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `lender_loans` | the offers (0x51CE80) as set, with a bad payment history, half the value under 2000 with and without debts, an offer past the limit, the reputation under 0 and over 30, the extra over 2000 and an amount past 65535, a repayment over 65000, slots without weeks or amount; two loans taken (the viewer's bytes) and the debts (0x4D9100); one paid off (the viewer's bytes), a debt to an AI merchant made and paid; 0x2A with an event not a loan, another debtor, a record out; the requests (0x51D160) with the offers still in the buffer (no roll), again (it rolls), none; their terms (0x51D270) with each kind, over 65000, under the rank's floor; a loan granted (the viewer's bytes) and the loans granted (0x4D9210); the day with the loans due | 1, 3, 5, 7 | 308–332 calls equal (13 of 0x51CE80, 4 of 0x51D160, 15 of 0x51D270, the operations, the lists, a day of the queue), 27 of 27 targets |
| `lender_shares` | the player sells new shares of his company and buys some back; an AI merchant's shares (made here) bought (a holding), again, sold back (the viewer's bytes), fewer than offered, more than held, none left; the owner past 45 % (cut, then nothing); a buyer in debt (compared unsigned: he buys) and short of money; both or neither merchants; a pool with none; the AI's pool bought out (more than it has); the lists with small values and the player's company counted over 100 %; a second pool of his (dropped); then 0x4E8804 on the queue's head: the dividends (the AI's pool, the player's holding grown and not, the player's pool and the AI's holding of it with the player short of money: the debts and the letter 0x28), the offers of the pools and the holdings, a tick past the year's end (the quarters' loop reads past its table), just before the next quarter (clamped), a company out and no shares; and the day | 1, 3, 5, 7 | 34–83 calls of 0x4E8804, 27–51 operations, the lists and a day of the queue equal; 56 or 57 of 57 targets (the new shares cut to what is left over 55 % only in save 3: they depend on the tick's bits) |

Broken on purpose and caught: the interest's +15 as +16 (10 calls of
0x51CE80), the dividend / 401 (8 of 0x4E8804, 1 of the queue), the owner's cut
to 44 % (1 operation). The tick of 0x4D9620's new shares is a float's low bits
(the tick / 1987), as the game. Two game bugs of the shares fixed behind
`fix_game_bugs()` (roadmap, «Corregir los fallos del juego»): with
`re/emu/sesion8/uc_fix.sh lender_shares:1,3` only those calls differ (an AI
merchant in debt no longer buys; the pool bought out gives the buyer what it
has, for its share of the price; a pool of 4 % offers 4, not 5). The world 7 days in the 12 saves, 0 different;
the earlier batches' scenarios as before. The viewer without a window
(`re/emu/sesion12/lender_shots.sh`): save 1 with `--debug-state lender`, a loan
taken and paid off, one granted with a very high interest, the loans granted,
an AI merchant's shares bought.

## The player's actions: demolishing and streets (2026-11-05)

The engine of two of the build window's operations (the window itself is left
for the next session): 0x26 (0x53CF50, demolish, with 0x51F050 and 0x4F8D70) and
0x25 (0x5244F0, streets, with 0x4FB580), in `construction.cpp` and `grid.cpp`; both
in `OPERATIONS`.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `build_player_ops` | demolishing, for a merchant with a business and a house: a town and a merchant out, no office, a cell with nothing, the town's bit 0x10 with the cell without and with its bit 0x80 (the building put on sale first: refused), a business, a house, one moved into the town's works; streets: a town and a merchant out, no office, short of money, rich (his office with part of the materials), with the town's planned streets (16 built a call), and three planned streets only (the middle and two corners: the rings walk the whole grid, cut at its edges) | 3, 5, 7 | 16–18 operations equal; 22 of 24 targets (the street without an office is refused by 0x51F3A0 first; the 16th street on the ring's first side) |

Save 1 has no office with a business and a house. Broken on purpose and caught:
the 16 streets as 15 (3 calls). The world 7 days in the 12 saves, 0 different.

## The player's actions: the build window (2026-11-05)

What the game's build window (the side menu SIDEMENU_BUILD, *0x6CC95C) and the town
view decide, read whole and rewritten in `player_actions.cpp`: the menu of its five
categories (0x47AB20, `build_menu`), what choosing a building does (0x47A833..0x47AB13:
0x51F3A0's costs and the buttons of the streets, the well and the wall, `build_choice`),
whether a building fits a cell (0x47B8C0 with 0x4FD020, `fn_47b8c0`: it may turn the
pitch shoot's type into 0x34 or 0x35 by the gate, and asks the town view for the
building's picture, whose key carries the 0x21's parameter), the marks of where it fits
(0x47B830: 0x4FD5E0, 0x4FD4A0, 0x4FD0D0, 0x5241E0, `build_marks`; they clear the town's
[0x7A4], the grid's «changed» flag, as the game), the bytes of the town view's 0x21
(0x590840, `place_operation`), of the window's buttons 0x22, 0x24, 0x25, and of the
player's building's window 0x26 and 0x28 (0x5AF5C0, 0x5AFD80; 0x5AFC50 is the auction's
question, not the demolishing's). The window's tabs (`build_tabs`) keep a state from
frame to frame in the game; p3vita gives the state they settle in (interface only).

The windows aren't in the emulator, so three copiers in the oracle's sentinel page run
the game's functions on a window of their own (`BUILD_MENU`, `BUILD_FITS`, `BUILD_MARKS`:
SENTINEL + 0x200, + 0x280, + 0x300): the buttons' methods return at once, the menu gets
a town view of its own for the call (*0x6E51AC), 0x4C7780 (a button's text) and 0x58CC90
are skipped and 0x5928A0 (the town view's picture) is a stub that keeps its picture and
key in the scratch globals; the marks' map (one byte per cell, at y · [0x7A8] + x) is
summed by a hook (the cells, and the sums of their indices, squares and cubes). The
probes of `probes_unchecked.cpp` make p3vita's. `player_ops build`, `street`, `well`,
`wall`, `demolish`, `auction` give the viewer's bytes.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `build_menus` | the menu: housing with the player's office, in a town without the bits 0xE0 (not the mayor; the mayor without and with buildings), where he has none (no rank: the reputation's text; a rank; the mayor), a town out; public buildings for the mayor with the town's bits [0x76C] one by one and for another player; fortifications for another player (category 3), for the mayor without the bit 0x10, with it and the wall pending or not, with the list's types changed (3 port and 6 gate weapons, a gate) and only walls; the businesses by their productivity (400, 401, 1000) in the categories 3, 4, 7 and −1. 0x51F3A0 for the window's types (the office, streets, well, warehouse, houses, the towers, the pitch shoot, the wall's pieces). The marks of every type 0..0x38, the office where he has none, the towers and gates with the list changed, and in a siege | 1, 3, 5, 7 | 36 menus, 15 costs and 73 marks equal; 68 of 68 targets |
| `build_places` | whether each type 0..0x37 fits where it seems to and beside it; the fixed points of the office, the repair dock and the shipyard; a house and the warehouse with each orientation that fits (both: the town's [0x774] above 0 and not); a sawmill in a siege inside and outside the walls; the port and gate cannons on their towers; the gate bombard beside each gate and on one; the pitch shoot on each kind of gate (the window's type following it), with the gate's kind changed and in works; a town and a type out. Then the viewer's bytes run by the game: the 0x21 of houses each way, the warehouse, businesses, public buildings, each tower and the pitch shoot, the office where he has none; the well (its cell from 0x5250D0), the streets, the next wall piece, demolishing and auctioning one of his buildings (or works) | 1, 3, 5, 7 | 259–274 checks of 0x47B8C0 and 21–24 operations equal; 37 of 37 targets |

A game bug seen here (roadmap, «Corregir los fallos del juego»): a building whose
footprint or surroundings reach past the grid's edge (a fisherman's house at x = 1 in
save 1, which 0x47B8C0 accepts) is written past the grid: the column x = −1 falls before
the grid's block, which in the emulator's heap is the town's building records (record
104's parameter and record 105's cell became 0xEB, 0xEF, 0xEF). p3vita writes only inside
the grid, so the scenario builds away from the edges. Broken on purpose and caught: the
businesses' productivity ≥ 400 instead of > 400 (4 menus), the office's marks 4 · 3
instead of 3 · 4 (2 marks), a house that fits both ways facing 0xE0 with the town's
[0x774] at 0 (11 checks in save 3, whose town has it at 0). The scenarios of the earlier
batches as before; the world 7 days in the 12 saves, 0 different.

## The player's actions: the side panel (2026-11-06)

What the game's side panel queues and decides (the ship menu SIDEMENU_SHIP, `CSideMenu_Ship`, and the
messages SIDEMENU_INFOS with the letters' settings window; read in `re/emu/sesion14/ship_menu_notes.md`),
rewritten literally; the three operations are in `OPERATIONS`:
- 0x70 (0x536AFB → 0x4D6AF0, `mail.cpp`, `set_letter_settings`): the letters' settings window (0x408F50)
  queues it on closing (0x4096DB): the merchant (u16, compared unsigned with the merchants' count), the days
  each class of letters is kept, the event sound and zeros to his [+0x38..+0x3F], the notices to his [+0x26];
- 0x71 (0x536B1C): with its [+0x8] (the settings window's 0x71 {player, 1}, 0x409735), 0x4D7960 repairs the
  letters' chains (`repair_letter_chains`: each merchant's chain and the chronicle's are walked marking their
  letters; a letter reached a second time cuts the link to it; the free list ends at a letter already marked,
  its link set to the count; a free list's head over the count first becomes the count); then 0x4D6780
  removes the merchant's old letters. The letter window queues 0x71 {player, 0} once a tick while it is open
  (0x47CD83), and the viewer does the same;
- 0x0D (0x5358D5 → 0x5386C0, `town_tick/ship_operations.cpp`): the crew page's «Pirate» / «Civil»
  (0x494244: {ship, [+0x15C] == 0}): a ship out of a convoy and sailing (0xF) gets [+0x3D] |= 0x18,
  [+0x15C] = 1 and [+0x136] = 0, or with «Civil» [+0x3D] |= 0x10 and [+0x15C] = 0; in a convoy, the convoy's
  [+0x18] |= 0x1000 and its ships' [+0x3C] |= 0x1000 and [+0x15C] (with «Pirate» only for a convoy of the
  ship's owner, sailing and with its flag 2);
- 0x518750 (`can_turn_pirate`, `player_actions.cpp`): whether the button can be pressed: a sailing ship not
  pursued ([+0x50], [+0x52]), out of a convoy or in one of its owner's that is sailing with its flag 2 and
  whose guide isn't pursued, and away from the towns (0x517260 at its point).

What the ship menu shows (`player_actions.cpp`): the crew's daily wage (0x517F70, already rewritten for the
merchants' tick; the page writes seven times it), the most sailors (0x5185C0, the pirates'), the days at
the shipyard (0x52AAD0, the shipyard's), the days to go ((arrival − tick) >> 8, 0x492C2B), the cargo's
prices (0x5187F0) and the firepower's cannonballs (0x4901C0). The last two are only shown: they have
`tests/ship_menu_test.cpp` as a guard, not the oracle. The probe of 0x518750 is in `probes_unchecked.cpp`;
`player_ops letters`, `letters-check` and `pirate` give the viewer's bytes.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `letter_ops` | four letters sent to the player (one of each class and an old one, 0x4D6530 called directly); the viewer's 0x70 three times with the window's values (days 0..5, the event sound, the notices); 0x70 for a merchant out; 0x71 with 0 (the old letter and the class 5 removed) and with 1 on a sound mailbox; then 0x71 with 1 after breaking the chains: the player's last letter linked back to his first (a loop) and to the chronicle's first, the free list's head over the count and on a letter of his chain; 0x71 for a merchant out | 1, 3, 5, 7 | 4 calls of 0x4D6530 and 11 operations equal; 11 of 11 targets |
| `pirate_ops` | 0x518750 on a ship sailing alone, pursued ([+0x50], then [+0x52]), docked, on its town's point; on a sailing convoy's guide and member with its flag 2 and without, of another owner, not sailing, its guide pursued; then the viewer's 0x0D with 1 and 0 on the convoy's guide and on the free ship, 0x0D on the convoy of another owner, not sailing, without the flag 2, on a docked ship and on a ship out | 1, 3, 5, 7 | 10 calls of 0x518750 and 10 operations equal; 19 of 19 targets |
| `pirate_sailing` | a day of ships after «Pirate» on the first three ships sailing out of a convoy (the ship update 0x506720 with their [+0x15C] at 1) | 1, 3, 7 | 256 calls of 0x506720 equal. In save 5 the emulator stops at 0x58D048 (the town view's geometry): a raiding ship attacks a town, the battle in a town (the battles' piece 6) |

Broken on purpose and caught (2026-11-06): the free list's end set to 0xFFFF instead of the count (1
operation of 0x71 in save 3) and «Pirate»'s [+0x3D] |= 0x08 instead of 0x18 (1 operation of 0x0D). The viewer
left «Pirate» off until 2026-11-07 (piece 6, part 5: on, the user's choice; the player's raids are fought by
the computer until piece 7). The scenarios of the earlier batches as before; the
world 7 days in the 12 saves, 0 different.

The buttons' tooltips are the exe's string table (Windows resources, RT_STRING 20000..20062, the scripts'
«ToolTip=»; `GameTexts::resource`, the texts' cache version 4; `re/emu/sesion14/rsrc_strings.py` lists
them): read the same from the English and the Spanish exe, and the cache gives them back the same
(`p3save texts-cache`).

## The statistics window: the company overview (2026-11-06)

What the game's statistics window (the side menu SIDEMENU_STATISTIK, vtable 0x66F4C8, and its parchment, vtable
0x66FC28) computes for the company overview's five entries, rewritten in `statistics_window.cpp` (read in
`re/emu/sesion15/statistics_notes.md`): the balance (0x4A2F60: 20 texts of the merchant's records summed over the
last 30 days or 3, 6, 12 months, with the period's dates), the graphs of Riqueza, Barcos and Producción (0x4A22A0,
with 0x505A10 for the ships: the series' points along the records' links by days, weeks, months or years, how many
are missing, the texts beside them) and Suministro (the draw 0x4A0F10: the office's and the town's stock and the
buy price of the 20 wares in a town of his offices). The entries' texts are the table 0x6CC830 that 0x46C060
builds at start (the pairs of 0x6C18C8, with the slot 15 set apart to «Goods Supply»). The numbers are the game's
`sprintf` texts: «%.0f» as its CRT (the half away from zero) and __ftol as 0x639C28 (a 64-bit fistp, its low half).

The windows aren't in the emulator, so three copiers (`STATS_BALANCE`, `STATS_GRAPH`, `STATS_SUPPLY`: SENTINEL +
0xD00, + 0xD40, + 0xDC0) run the functions on a window of their own (its buttons' methods «ret 4», the buttons'
texts 0x4C7780 kept by a hook, the drawing DLL's functions of 0x4A0F10 «ret», two fonts and the icons faked); a hook
after the call makes the window's view (the texts, the counts, the labels and series' names as texts, the title,
the points' floats; Suministro's three arrays) and copies its part, its FNV-1a and its length into the scratch
globals, which tick_probe compares with the probes of `probes_unchecked.cpp` (the labels and titles as the English
exe's texts). The oracle runs two static initializers first: the entries' table (0x46C060) and the CRT's float
conversions (0x639BBE, the first part of _fpmath: without it «%.0f» stops with R6002).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `statistics_company` | without any statistics object (the scenarios' saves have none), with another merchant's only, then the player's made by the game (0x54E170) behind a third merchant's, its rings and 5 years filled (floats integral, halves, fractions, negative and 0; some days with nothing traded); each period of the balance and of the three graphs at several dates (the 30 days back from the 1st, 15th, 20th and 31st, in January, April and December; the months from January and April) and ring positions (30, 31, 0; 22, 23, 0), with fewer days, weeks and months recorded than points and more; his ships one by one sunk, at 0xE, without a captain, with no health, with [+0x130] at 0, then all sunk; the player out of the merchants; Suministro in his offices' towns with a ware his workshops need more of than it holds and one with nothing held | 1, 3, 5, 7 | 25 balances, 67–71 graphs and 1–3 Suministros equal; 48 of 48 targets (save 1: 45, one ship and one office) |

Broken on purpose and caught: goods sold summed from [+0x18] (20 balances), Riqueza's volume of trade without its
[+0x14] (20 graphs), Suministro's barrels priced as loads (3). Found on the way: __ftol of an infinity is 0 (a ship
whose [+0x130] is 0). In the viewer, the top bar's money opens the menu (the company overview, the balance shown, as
0x49D380); the other pages are left for the next sessions.

## The statistics window: the competition (2026-11-06)

The competition's page (entries 16..18: the merchants' company value, loading capacity and popularity), rewritten
in `statistics_window.cpp` (read in `re/emu/sesion15/statistics_notes.md`): 0x4A19C0, the graph of the window's four
merchants ([+0xB4..+0xB7], one series each in its slot's colour, by weeks, months or years: the period 0 is turned
into 1, its button hidden; with fewer than 2 years of the towns' list, 0x54E250, it stops) and the six averages
beside it over every statistics object (the current week's record; the value in 64ths, the capacity >> 3 then · 8 /
2000), with the merchants' names on the four buttons («F. Family», [+0xE8] and [+0xE4]: 0x4F6420, 0x4F6450); the
part of the window's show 0x49D380 that fills the empty slots (the player in slot 0; the others by today's company
value, a merchant already shown emptying the slot again when he comes after the best so far); and the list a
merchant's button opens (0x49E850 with the list 0x46F760 in its mode 2: the merchants without the bit 4 of [+0x8]
nor in another slot, from the last, with their keys, and the extra row «no trader» when another slot is shown; for
the popularity, when a merchant was skipped for being shown), sorted by name at its show (0x4720D0: the family
names then the first names as signed chars) and by the key with its button (0x471EA0: the company value's float
bits as ints, the capacity, the popularity of the week ring's first record).

Three copiers on statistics_copiers's window: `STATS_COMPETITION` (SENTINEL + 0xEC0; its view as STATS_GRAPH's, with
the period after the call and each series' colour and merchant), `STATS_CHOICE` (+ 0xF00: 0x49E850 and the sorts; the
list's show +0x120 a plain ret; its view the list's counts, flags, merchants and keys) and `STATS_SLOTS` (+ 0xF40:
0x49DAB7..0x49DB82 with esi the window and its frame, a hook at the end going back; its view the four bytes); the
last two jump to their code on the heap.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `statistics_competition` | without any statistics object (the slots: the player alone; the graphs empty; the period 0 turned into 1; no years; nobody shown); then six merchants' objects made by the game (0x54E170) and filled, today's company values set so that the player (already in slot 0) is the richest and comes after the best so far (every empty slot ends empty, as the game) and so that he isn't; the graphs of the three entries by each period, with fewer weeks and more months recorded than points, a merchant without an object, an empty slot between them, the towns' years 1 (it stops), 5 (an object with only 2 of its own) and 130 (128 points); the lists of each slot and entry, unsorted, by name and by key, with merchants renamed Gutenbach and Gödecke (they differ at «ö»: signed chars) and two Kinski, one with the bit 4 of [+0x8], company values below 0, and with only one merchant shown | 1, 3, 5, 7 | 30 graphs, 45 lists and 6 slot fillings equal in each; 41 of 41 targets |

Broken on purpose and caught: the names compared as unsigned chars (15–24 lists), the slots skipping a shown merchant
instead of emptying (4 fillings), the colours by the series instead of the slot (2–4 graphs). Seen on the way: in
these saves the merchants with the bit 4 of [+0x8] (24 of 37 in save 3) are never offered by the lists. In the
viewer the competition's tab is on: the graph with its four merchant buttons under it (touching one opens its list
over the graph, its sort button, a row puts the merchant in the slot; with the pad Square the next button, X the
list).

## The statistics window: the town comparison (2026-11-06)

The town comparison's page (entries 6..10), rewritten in `statistics_window.cpp` (read in
`re/emu/sesion15/statistics_notes.md`): the towns' residents (0x4A3BB0: the newest week's four classes of each town,
0 below 0, or the towns' [+0x2D4] without weeks; the rows by name, each time the first left with the smallest name by
strcmp; «%.0f inhabitants»; the total of the towns' [+0x2D4]); the graphs of 0x4A3FA0 for the entries 7..10 (the
period 0 turned into 1 as in the competition; one series per town of the window's [+0xB0..+0xB3] in its slot's
colour, along the period's list of the towns' records, a town missing in a record 0: the residents as the four
classes' u32 sum, the incoming ships [+0x1FC], the production [+0x60 + 4w] and the stock [+0xC0 + 4w] of the ware
[+0xBC]; nothing but the texts without a town or without a ware in [+0xAC..+0xAF]), with the texts beside them
(0x4A2AB0: the largest and the smallest town over all the towns and the period's records, the production's smallest
only above 0, the values in the ware's unit: 2000, 200 or 10, as floats for the production and as ints for the stock;
the formats «%.0f inhabitants», «%.1f load»..., through `game_sprintf_float` with the CRT's half away from zero); the
town buttons' list (0x49E850 for 7..10, mode 1: the towns not in another slot, «none» when one is skipped, with the
keys of 0x49EAE4..0x49ED23) and its sorts (0x471FF0 by the window's town names, signed chars; 0x471EA0); the ware
button's list (0x49FC1C: the 24 wares, sorted by 0x471F10); and the start of the window's show (0x49DA61: the first
town past the towns → the player's home town, the first ware past 23 → 0). The towns' names are the table 0x6DDA00
by the town's index, which after a load goes by the town's number: the letters' bug, here too (in save 3 the towns
0..3 are named Edinburgh, Newcastle, Scarborough, Boston, the numbers 0..3); reproduced, fixed behind
`fix_game_bugs()` (`statistics_town_name`).

The copiers of the competition now take the window's choices as u32 arguments (wares, towns, merchants, single)
and three more join them: `STATS_TOWNS` (SENTINEL + 0xF50: 0x4A3FA0; its view as the competition's with the button
[+0x214]'s text), `STATS_RESIDENTS` (+ 0xF58: 0x4A3BB0; each row's town and C string, the total, the title; the
table's scroll bar 0x4311B0 skipped by a hook; the copiers' window grows to 0x3000 bytes: the table writes
[+0x29F0]) and `STATS_WARES` (+ 0xF60: the window's update from 0x49FC1C to 0x49FCB4 and the sort 0x471F10).
`STATS_SLOTS` starts at 0x49DA61 and gives [+0xAC..+0xB7]; `STATS_CHOICE` picks the list's name sort by the entry.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `statistics_comparison` | without the towns' records (the residents from the towns, the graphs empty and their texts 0, no years, the lists' keys 0, the wares' list both ways, the window's start fixing a town and a ware past their ends and keeping valid ones); then 26 weeks (more than the points; one without the last two towns), 10 months (fewer) and 1, 5 and 130 years of records made with random values (a class sum past 2^31, productions 0 and below 0, a ware never produced); the residents' table; each entry by each period with all four towns, with an empty slot and the last town, with one; the wares in loads, barrels and pieces (0, 3, 5, 20, 23); without any town, without any ware; the lists of each slot of each entry, unsorted, by name and by key, from a newest week without the last two towns, and with one town shown | 1, 3, 5, 7 | 37 graphs, 2 tables, 56 lists, 2 ware lists and 2 window starts equal in each; 48 of 48 targets |

Broken on purpose and caught: the towns' names by their number (40 lists, 33 graphs, 2 tables), the production's
smallest counting the zeros (8 graphs), a residents' sum below 0 kept (1 table). The competition's scenario, with the
copiers changed, again all equal (41 of 41 targets). In the viewer the comparison's tab is on: the residents' table
in two columns with its total line, the graphs with their four town buttons, and for the production and the stock
the ware button where «4 weeks» was; the lists over the graph in up to four columns.

Three more of the window's quirks are fixed behind `fix_game_bugs()` (roadmap, «Corregir los fallos del juego»): the
competition's empty slots at the show skip a merchant already shown, the alphabetical orders go as a dictionary (an
accented letter as its plain letter) and the wealth key is compared as a float. With the fix off both scenarios are
all equal as above; with `tick_probe --fix-game-bugs` the competition (save 3) differs in 4 slot fillings and 9 lists,
where the fixes act. In save 3 itself the game leaves two of the four slots empty at the show (the player is the
richest): with the fix all four are filled.

## The statistics window: the town data (2026-11-06)

The town data's page (entries 0..5, the manual's «Ciudades»: the graphs of one town, the window's [+0xBD]), rewritten
in `statistics_window.cpp` (`statistics_towns`; read in `re/emu/sesion15/statistics_notes.md`): 0x4A3FA0's part for
them, the same start as the comparison's (the period 0 turned into 1; with fewer than 2 years it stops; nothing but
the texts without a town of the comparison's four [+0xB0..+0xB3] or a ware of the four wares [+0xAC..+0xAF]), the
texts beside the graphs (the newest week's four classes of the town, «%i», from the weeks' head whatever the period;
empty without the record or the town in it), the title and the button [+0x214] with the town's name (the table
0x6DDA00 by the index: the letters' bug again, `statistics_town_name`), and its handlers and fills: 0 (0x4A42C2,
0x4A4D3A) the four classes' residents (u32, as unsigned floats), four series of which only the colours are set (the
hidden buttons get the classes' names); 1 and 2 (0x4A43C4, 0x4A4E40 and 0x4A4FE1) the three classes' s16 [+0x1F6 +
2k] and [+0x1F0 + 2k], with a point below 0 every point raised by the smallest and a fourth series, colour
0xFFFFFFFF, its zero line (else three series); 3 (0x4A44ED, 0x4A5182) a series per ware of the four slots, in its
slot's colour, of the export balance [+0x120 + 4w], and one more after them (0xA28 bytes: five), the zero line: every
series raised by the smallest point below 0, else by a tenth of the largest above 0 ([0x66FD5C] = 0.1f), else by 100,
and the last overwritten with that height; the game reads the ware 0's balance into the zero line before overwriting
it, so the ware 0 counts in the smallest and the largest even when it isn't shown; 4 and 5 (0x4A4659, 0x4A54A4 and
0x4A5386) the production [+0x60 + 4w] and the stock [+0xC0 + 4w] of each ware. The population's fill also sets the
comparison's first town to 0 when it is past the towns (0xFF, «none» of its list; at the towns' count exactly it is
kept). The lists: a ware button (0x49E850's handler 1, 0x49E906: mode 0, every ware not in another slot, «none» when
one is skipped, no keys; sorted by 0x471F10) and the town button (the window's update, 0x49FB41: mode 1, every town,
no keys, no «none», into [+0xBD]; sorted by 0x471FF0). The first three entries' buttons have no list (0x49E850
returns 0).

The copiers: `STATS_TOWNS` as before, its view with the window's four towns after the period, up to five series, and
the series' [+0x4] as 0 for the entries 0..2 (they leave it unset: what the heap held); `STATS_CHOICE` with the
wares' sort 0x471F10 for the entries 3..5; and a new one, `STATS_TOWN_LIST` (SENTINEL + 0xF68: the window's update
from 0x49FB41 to 0x49FBEB with esi the window and ebp 0, then the sort 0x471FF0; its view the list's mode, count,
«none», keys' pointer, where the choice goes and the towns). `statistics_reset` zeroes the list's sort kind [+0x1098]
too (the wares' lists leave it as it was).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `statistics_town_data` | without the towns' records (empty texts, every point 0, the needs in three series, the export balance raised by 100; no years; the period 0); the ware buttons' lists of each slot of 3..5 unsorted and by name, with one ware shown, with it in another slot, with a ware twice; the town button's list both ways; then 26 weeks (the newest and the 8th without the last two towns), 10 months and 1, 5 and 130 years of records with the town data's fields set per town: town 1 nothing below 0 (three series; the balance raised by a tenth of its largest), town 2 needs and balances below 0 (the zero lines), town 3 a balance of 0 everywhere (raised by 100), town 4 only the ware 0's balance below 0 (shown, and not shown: it still moves the zero line); a class past 2^31 in the newest week; each entry by each period for those towns and the last one; an empty ware slot; no ware; no town; the comparison's first town «none» (set to 0) and at the towns' count (kept) | 1, 3, 5, 7 | 87 graphs, 21 ware lists and 2 town lists equal in each; 48 of 48 targets |

Broken on purpose and caught: the zero line not counted in the smallest and the largest (2 graphs), the needs read
as unsigned (6 graphs), the comparison's first town set to 0 at the towns' count too (1 graph). The other three
statistics scenarios, with the copiers changed, all equal as before. The texts (`game_text_addresses.inc`: the
classes' labels and formats 0x6C1D38.., their names 0x6C1AF8.., and for the viewer the axes' «imp.», «exp.», «max.»,
«min.» 0x6C2250..0x6C2274, paired by their order: spa_ref.py matched one of them to the wrong slot) printed by
`stat_texts.sh` in both exes; the English title of the population has no space before the town («population of the
townLubeck»), the game's own text, given its space behind `fix_game_bugs()` (roadmap, «Corregir los fallos del
juego»). In the viewer the town data's tab is on: the graphs with the town button where
«4 weeks» was, the four ware buttons under the export balance, the production and the stock, the classes' legend
under the others, the zero lines in ink with «max.» and «min.» or «exp.», «0» and «imp.» instead of numbers (as the
game's axes, 0x4A0190). With it the whole statistics window is done.

## The player's actions: the top bar's man and house, the minimap's arrow (2026-11-06)

The side panel's small things (read in `re/emu/sesion16/README.md`). The game screen's update polls the top bar's
man (BUTTON13, «Population») and house (BUTTON14, «Own buildings») at 0x423D4A. The man shows the citizens' window
(*0x6CBA90, «CitizenStats»), whose update 0x40B570 is rewritten in `player_actions.cpp` (`citizen_stats`): for the
town on screen, each class's residents ([+0x2D8 + 4k]); for the three first, the mood (the s16 [+0x300 + 2k] as a
float against −10.5, −0.5, 9.5, 19.5 and 29.5, each bound included in the lower mood: 0..5), the arrow (that value
against twice [+0x308 + 2k]: below, above, equal: none) and the shortage of dwellings (residents · 100 >
[+0x2F8 + 2k] · 95 as signed ints, the product wrapping). The house's number is the player's office's [+0x2D2] +
[+0x2D4] + 1 in the town (0x42B15E; `own_building_count`); the house itself only toggles the town view's [+0x564]
(0x59A1E0), which nothing else reads: the viewer shades the competition's buildings, as the manual says. The minimap's
arrow (SeeTownBtn) is enabled only when the sea map isn't shown (0x42A709) and switches the panel's minimap between the
town's and the sea's (its class 0x66EAB0 has no touch).

The copier `CITIZEN_STATS` (SENTINEL + 0xFC0; its code on the heap): the update from 0x40B595, past its close button,
with ebp a zeroed window of its own and the town view *0x6E51AC a fake one with the town in [+0xC324] (put back
after); the redraw 0x4B9650 skipped by a hook while it runs; its view the window's [+0xA4..+0xBF] and [+0x1AC]
(probe `kCitizenStats`).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `citizen_window` | every town as it is; then the town 1 with its classes' satisfaction at −11, −10, −1, 0, 9, 10, 19, 20, 29, 30 and the extremes, twice [+0x308 + 2k] below, near and above it; the residents at 95 % of their dwellings, one more, a number whose · 100 wraps below 0, the third class short | 1, 3, 5, 7 | 32 calls equal in each; 11 of 11 targets |

Broken on purpose and caught: the shortage compared as unsigned (1 call, the wrapped number). Seen on the way, the
town's drawing (0x521580) also draws each office's lists ([+0x2CE], [+0x2D0]) after the town's [0x762], [0x764] and
[0x768]: the viewer didn't (the merchants' buildings were missing); now it does, and the rival kontor only for an
office whose merchant hasn't the bit 4 of [+0x8] (0x521761).

## The battles' piece 4: the chase that catches, the Hanse fleet (2026-11-07)

Two more ways the ships' update starts a sea battle, rewritten in `battle/attack.cpp` and connected (with
`Sailing::set_battles`, on by default as the pirates):
- 0x50B250, the chase 0x50B030 under 0x190 away from its target: a new battle (0x611CD0); with a merchant's ship
  raiding ([+0x15C], not in the state 0x16) that catches a merchant's ship that doesn't, and the player in the game,
  the operation 0x9F {the battle, the ships near on the player's side} when there are any (the player's: each target
  [+0x50], [+0x52] of his ships within the chase's reach of the chaser; another's: each of his ships targeting the
  chaser; each with its convoy's ships); both out of the list by x; each side a battle side (alone: out of the sea,
  0x505B60, and a convoy of its own, 0x5062F0, in the state 0x12 for a pirate or 0x14 with [+0x14] |= 0x12, and
  0x20 when it raids; in a convoy: the convoy out of the list of those at sea, its ships out of the list by x and,
  for a merchant's, [+0x18] |= 0x20, the state 0x14, the ships [+0x3C] |= 0x20, in the state 0x14, without targets,
  with the guide's route 0x5176C0); both out of the list by x again; the setup 0x605420 between the two ships. The
  chase then clears [+0x3A] and returns true (the walks go on from their link).
- 0x50BA80, a raider at a closed port (0x506E46) or a raiding convoy's guide at a town (state 0x14, 0x507975): the
  first event 0x24 of the queue for its town [+0x39] (only that one: the walk stops after its convoys) and the first
  convoy of the list at sea in the state 9 there ([+0x1C]), taken out of the list; a new battle (none free: the convoy
  back at the head, false); the ship without a convoy gets a free one, unlisted, in the state 0x14 (0x509AE0,
  0x501680 with 0x10); the setup between the ship and the fleet's guide; true. Without a fleet, as before.

The oracle runs the operation 0x9F (`OPERATIONS`); tick_probe has the probe of 0x50BA80 (`probes_battle.cpp`).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `chase_battle` | the chase 0x50B030 called directly under 0x190 away, each case on ships of its own: an AI raider catches an AI merchant's ship, both alone, the player's first ship targeting the chaser (0x9F with 1); two AI convoys' guides, the chaser raiding, the player's ship targeting it by [+0x52]; the player's ship raiding (his own: his ships' targets near and far); an AI ship in the state 0x16 catching a pirate of the list by x (in save 1, where no pirate sails, one put in it alone: the pirate alone's branch; in the others, in its convoy) | 1, 3, 5, 7 | 4 calls equal in each; 19 of 19 targets between them |
| `hanse_fleet` | 0x50BA80 called directly: no event 0x24; an event 0x24 of another town then one of the ship's town without a fleet (false); an AI convoy in the state 9 there against a ship alone (it gets a convoy) and another against a convoy's guide | 1, 3, 5, 7 | 4 calls equal in each; 7 of 7 targets |
| `raid_fleet` | `raid_arrival` (a raider at a closed port, the world running) with the event 0x24 and a convoy in the state 9 at the town set just before it arrives: the battle against the fleet | 1, 3, 5, 7 | the ships' update equal (6–36 calls); 2 of 2 targets |

Broken on purpose and caught: a lone raider's convoy without its [+0x14] 0x20 (2 chases), a ship against the fleet
left out of the state 0x14 (1 call of `hanse_fleet`; in `raid_fleet` the battle's setup sets it again). Save 1 has
no pirate at sea (none in the list by x) and its first AI ship arrives at a town where another arrived before it:
since 2026-11-07 the scenarios put a pirate in the list by x with the game's insertion (0x50CE50, `pirate_into_x_list`)
and close the port and make the raider only for the arrival's tick (`arrival_of`), so `chase_battle`, `raid_fleet`
and the older `pursue_branches` and `raid_arrival` (its far chase now set 1000 away) run in saves 1, 3, 5 and 7,
all equal. Not reachable here: both functions without a free battle slot (255 battles open). Equal as before: `pursue_branches`,
`raid_arrival`, `battle_join`, `retouch_pirates.py event_attack` (saves 1, 3, 5, 3 days) and the whole world 7 days
in the 12 saves.

## The town view, and the sea battles' rocks and islets (2026-11-07)

The battles read the town view (*0x6E51AC, the interface's), which the game always has and the emulator didn't: a
sea battle's rocks and islets (0x60F479 multiplies their boxes by half its tile width `[+0x510]`, which read 0 from
the emulator's page 0), and a town battle (piece 6) its point → cell 0x58D030 (with 0x58B740), cell → point 0x58CFB0
and the attacked town's map file 0x58E760. With the pirates (the battles, on by default) `town_oracle.py` gives it one
(`TOWN_VIEW`, a mapping of its own at 0x05000000) with what the game puts in it:
- at start (0x5871xx, `scripts/iso.ini` [LIGHTNINGVIEW0]): `TileSize 34 21 0` → [+0x510], [+0x514], [+0x518];
  `DownVector 17 11` → [+0x4D0], [+0x4D4]; `TownPath`, `TownFormat` → the CStrings [+0x4C4], [+0x4C8]; and the hit
  mask (0x5894F0 locks the texture `DetectBitmap` 33, `images/module_stadtkarte/detect.aim`, as 8-bit palette indices
  into [+0xC6D8], its pitch at [+0xC6E8]: a 36 × 23 diamond, 0xFF inside, the neighbours' codes 0x00..0xE0 that
  0x58B740 reads in the corners);
- when it shows a town (0x589DE0, 0x58B680): the cells [+0xC314] × [+0xC318] and pixels [+0xC31C] × [+0xC320];
  every `iso/towns/*.town` is 128 × 226, so it doesn't matter which town is shown;
- no town shown ([+0xC324] = 0xFF, as 0x589DE0 leaves it): the simulation's branches «if the view shows this town»
  (0x4E1CC9, 0x521A3C, 0x5240F5... about 20, all found by the loads of *0x6E51AC followed by a null test) only
  redraw it, and with 0xFF they go as without a view. One that doesn't compare the town, 0x4D7B10 (a letter's
  announcement on the local player's screen, from 0x4D6530), is jumped over (`TOWN_VIEW_JUMPS`: in a network game
  it also sets the letter's [+0x1] 0x40);
- its vtable and its animations' list's ([+0x3F8]) go to a trap that stops the emulator with the caller: only the
  interface calls them (the battles' calls to the list are behind an animation pointer the oracle never makes).
The rest is 0, as the page 0 gave for the fields below 0x1000 (the only one the simulation read: [+0x510]).
0x58E760 runs as the game's code (CString::Format and Archiver.dll: the oracle has `arc_Seek` and `arc_GetPos` now).
`re/emu/sesion6/run.sh` extracts the files into DATOS. p3vita reads the same (`SaveGame::TownView`, in
`load_game_scripts`; tick_probe copies it into each sample's save).

Checked: 0x58D030 against a Python reading of it on 124 124 points of the map (and outside it), 0x58CFB0 and back on
the cells, and 0x59B4B0 + 0x58E760 on the 24 towns against their files (re/emu/sesion17/view_test.py). The town battle
reads the attacked town's map (its number | 0x80, a nest's by 0x515D20), not the one shown.

With the real width the rocks and islets got their size, and the ships met them: islets in saves 3, 5 and 6 within 7
days (54, 137 and 84 meetings), rocks in none. p3vita now has the hull on an obstacle (0x60B357: the obstacle's
diamond in its item's box, split as its width and height; the ship's centre inside it, or a side of the hull crossing a
side of the diamond, whose direction it gives) and 0x608850's rock (0x61F96F with speed >> 10, pushed off the side by
(speed >> 4) · sin/cos >> 10 (12 with a human side), turned by 8 (2) away from it, speed − speed >> 4 (6)) and islet
(only the speed). When the battle is the one shown ([0x6E59CC] = [+0x662]), both play a sound that draws a rand() when
the sound has variants: left out with the interface (piece 7), a game quirk for the network game.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `battle_rocks` | 0x608850 called directly on the battle the save starts with, a rock and an islet made first (0x619450; the saves' battles have none) and their diamonds put round a ship: its centre inside (the four turns: away 0x10 either way, 0, 0x80), the nearest corner 10 away on each side (a side crossed), and far away | 6, 7 (automatic), tut4 (a human side) | 18 calls equal in each; 18 of 18 targets between them |

Broken on purpose and caught: the side's direction (m · 0x40 − 0x10) and the islet's slowing (speed >> 5): 12 calls
of 18 in saves 6 and 7, 4 in tut4. The whole world 7 days in the 12 saves: 0 «distintas» (before the rocks were
rewritten, saves 5 and 6 differed in their battles). Equal as before: `chase_battle`, `hanse_fleet`, `raid_fleet`,
`pursue_branches`, `raid_arrival` (saves 1, 3, 5, 7), `battle_join` (6, 7, tut4), `battle_branches` (3, 5, 7) and
`re/emu/sesion8/old_battle.sh`.

A trap of the check (2026-11-07): with tick_probe `--continuo`, functions recorded *inside* another recorded call
(the battle step's pieces inside the operation 0x94) all come out «distintas», even when the outer call is equal:
their state isn't comparable there. To check those, tick_probe without `--continuo` (each call from the game's state).

## The battles' piece 6: the town battle's start (2026-11-07)

With the town view the oracle runs a town battle from its start to its end: in `pirate_sailing` (save 5) an AI
merchant's raider arrives at a town (0x506F33: 0x6130B0, 0x611D80, the setup 0x5FBFE0), the battle takes its 38 steps
(0x5FD510 and what it calls) and ends (0x5FE7E0, 0x602990), without a stop and without queuing any of the battle's
operations (re/emu/sesion17/town_battle.py). For a human side of the local player the oracle takes, as for the sea
battles, the path of a player with another battle window (`BATTLE_WINDOW_JUMPS`, 0x5FD0E7 → 0x5FD483: operation 0x96
with 1). The region BT knows the town battle (0x2F24 bytes, vtable 0x67AAA0: its generator [+0xADC] a number, its
scene's arrays pages) and its scene's ships (0x1168 bytes, vtable 0x67AAD0: as the 0x164-byte ones); p3vita's
`BattleGraph` the same (`battle_block`).

p3vita (`battle/town_battle.cpp`) has the start: 0x611D80, 0x6130B0 (only the town battles answer their method +0x28),
the setup 0x5FBFE0 (towers, the guard ship 0x50CC90, a nest's captain 0x515AE0 and towers 0x515D30, the sides in the
scene, the wind, the steps), its map of the water 0x5FFC10 (with 0x5FFE20 on the town's or nest's grid), the formation
0x600060 and method +0x18 0x600660; the town view's 0x58CFB0 and 0x58D030 as `view_cell_point`, `view_point_cell`. Not
connected yet (part 3: the step). tick_probe has the probes of 0x611D80, 0x6130B0, 0x5FBFE0 and 0x50CC90.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `town_attack` | `pirate_sailing`'s raiders: the first arrival at a town starts a town battle | 5 | 3 calls equal; 3 of 3 targets |
| `town_battle_setup` | 0x611D80 + 0x5FBFE0 directly: six towns by a pirate convoy's guide (an AI ship in save 1) or an AI ship alone; two towns with a guard ship put in [+0x994] (an AI ship in port there; only save 7 has one); town 11 by the player's ship (the busy path, operation 0x96); the first pirate's nest with its ships' convoy as defender and a pool entry made a tower | 1, 3, 5, 7 | 8–10 calls equal in each; 12 of 12 targets in save 7 |

Broken on purpose and caught: a tower's place (· 18) and the formation's step (· 201): every setup. A game bug found
(roadmap, «Corregir los fallos del juego»): the formation checks side D's ships at side A's places (0x6005D2), fixed
behind `fix_game_bugs()`; found by making a town's cell land under a ship and setting the town up again with the same
seed. Not reachable: the formation's placing again (side A stands seaward, out of the town's grid; side D's check
reads side A's ships). The world 7 days in the 12 saves: 0 «distintas»; equal as before: `battle_rocks`,
`chase_battle`, `battle_join`, `battle_branches`.

## The battles' piece 6, part 3: the town battle's step, and three of its starts connected (2026-11-07)

p3vita has the step of a town battle (`battle/town_step.cpp`, `battle/town_ship_step.cpp`): operation 0x94 sends the
town battles to their method +0x14, 0x5FD510 (with [+0x2F1A], a battle read from a save, its towers' places and
items and its map of the water again; the teams' sums with the towers; the wind; each ship's method +0x0; each
tower's step 0x5FE080; the battle over when side A is out, or side D and its towers); the tower's step (0x5FE080:
the attackers' ship nearest where it will be, within 720, unless a defender stands in the way; its damage by the
tower's state, the distance and the difficulty; hit at once in an automatic battle, 0x61F96F); the battle's method
+0x0 (0x5FF8E0: a ship on the town's land, 0x600770 with 0x601C7B and 0x60114B, else the sea's 0x608850); a tower
hit and falling (0x60130B, an event 0x25 for its building). The town battle's scene ships (0x1168 bytes, vtable
0x67AAD0 = the battle's 0x67AAA0 + 0x30: the «methods +0x30..+0x38» of docs/cloud/battles.md are theirs): +0x0 the
sub-step 0x621770, +0x4 the target 0x6247B0, +0x8 the guns 0x624950, and the way round the land 0x625BF0 (a map
of distances to the goal at [+0x164], 64 × 64, 0x6258A0 and 0x625B00; [+0x1164], [+0x1166] the goal's cell). The
sea battles' shared code reads the class now: 0x6212FB's method +0x28 (1 for a town battle), 0x6197F0's method
+0x0, operation 0x96's method +0x18. Left out, as at sea until piece 7: the human side (the window, [+0x2F18] and
0x6100D9) and the cannon balls (only fired with a human side: 0x603130, the towers' 0x602A90, 0x60117B, 0x61E8EF).

Connected (p3vita and the oracle), through `Sailing::town_attack`: the raider at its town (0x506F33, `sailing.cpp`:
a convoy of its own, 0x5062F0; 0x535400; the battle of that town and owner, 0x6130B0 and 0x60234C, or a new one,
0x611D80 and 0x5FBFE0), the raiding convoy at a town without the Hanse fleet (0x50797E, `convoys.cpp`) and the
pirate convoy at its route's end at a town (0x507C0B → 0x507C4C, `pirates.cpp`; the oracle's jump over it,
`PIRATE_JUMPS`, is gone). With them 0x60234C (a ship, or its convoy's owner's ships, join: the scene's arrays
realloc'ed, new 0x1168-byte ships entering at the sea side's edge, 0x6027CC). Not yet: the attack on the nest of
the Hanse task of type 3 (`alderman.cpp`, 0x4EBA71: 0x50A4E0, 0x50E280, 0x514530) and the end (part 4: method
+0x1C 0x5FE7E0, method +0x4 0x602990 and the destructor 0x5FB9F0). No save starts a town battle within 7 days, with
or without the jump (re/emu/sesion18/connect_count.sh).

Two things the comparison needed:
- 0x506720's local [esp+0x18] is never initialized, and 0x506F41 passes it to 0x5062F0 as a list head: the raider's
  new convoy's next [+0x8] is whatever the stack held. The oracle sets it to 0xFFFF at the function's entry
  (`ATTACK_HEAD`, entry esp − 0xC), p3vita the same (`Sailing::attack_head_`), and later it is the last attack's
  battle slot in both.
- The scene ships' marks of the directions [+0x27] (and a town ship's map of distances) can hold bytes 00 00 00 10,
  the word 0x10000000, the heap's first block: the oracle's walk took it for a pointer and put a 0x1000-byte block in
  BT (0x625BF0 all «distintas» in `town_raids`). They are numbers now in both (`BATTLE_NUMBERS`,
  `BattleGraph::number_field`: the words from [+0x24] to [+0x124], and [+0x164..+0x1164] of a town ship).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `town_raids` | 16 ships sailing alone turn raiders (the armed first; eight get the guns of the save's first armed ship) and their towns get guard ships (docked ships, the AI's first); 2 days, the steps and what they call recorded | 3, 5, 7 | 0x5FE080 3002 calls, 0x5FF8E0 27 230, 0x621770 3194, 0x625BF0 2823, 0x6258A0 115, 0x6247B0 27: all equal; 0x5FD510 all equal but the 2 calls of each battle's end |
| `town_step_branches` | on the first town battle of `town_raids`, the game's functions called directly: the step as read from a save; a ship of the owner alone and a convoy of his joining (the first ship on the entry point first: the place tried again); the sub-step near the area's edges aiming at a tower, each rule of an attacker's decision to flee, the defender weak and far (and with tower 0 fallen), sinking with and without [+0x15C]; the ship on the land; before each tower to starboard and to port until it falls; out of the area | 1, 3, 5, 7 | all equal; 24 of 24 targets in save 7 |
| `town_attack` | `pirate_sailing`'s raiders (the real arrival), now with the ships' update 0x506720 | 5 | 0x506720 300 calls equal; the steps but the end |
| `pirate_town_attack` | the first two pirate convoys at sea with a route of their own put at its last point, moved to a town's approach point: the route's end attacks the town | 3, 5, 7 | 0x506720 512–768 calls equal, two town battles each; the steps but the ends |
| `convoy_raid` | the guides of four AI convoys at sea whose ships are all the owner's raid: arriving, they attack | 3, 5 | 0x506720 768 calls equal, three town battles each; the steps but the ends |

Broken on purpose and caught: the land's mark 0xC0 of 0x625BF0 (47 calls) and the sub-step's «near» 0x31A88 (2 calls
and 2 steps). Game bugs found (roadmap, «Corregir los fallos del juego», «Los de la batalla en una ciudad»), among
them a hang of the game: a raiding convoy with another owner's ship makes 0x5FCA7A walk past the convoy's list
(p3vita counts only the attacker's ships then). The world 7 days in the 12 saves: 0 «distintas»; equal as before
the battle regressions (`battle_rocks`, `chase_battle`, `hanse_fleet`, `raid_fleet`, `battle_join`, `battle_branches`,
`pursue_branches`, `raid_arrival`, `town_attack`, `town_battle_setup`, re/emu/sesion8/old_battle.sh). Scripts in
re/emu/sesion18/ (README).

## The battles' piece 6, part 4: the town battle's end, the nest and its attack, the save (2026-11-07)

p3vita has the end of a town battle (`battle/town_end.cpp`), so a town battle now starts, steps and ends as the
game's: method +0x1C, 0x5FE7E0 (the step calls it with whether side A has no ship left; the setup without ships with
1 or 0; method +0x18, 0x600660, with 1 when the battle is over), and method +0x4, 0x602990 → the destructor 0x5FB9F0
(the sea battle's 0x603BC0 inside finds the slot already empty and only frees the scene's blocks).
- 0x5FE7E0: the town is no longer attacked ([+0x2C8] without 0x800), [+0x130E] the result, the owners of the
  attacker's convoy's ships that are no side yet become sides of team 0 (in the arrays only, as at sea). One letter
  object (0x51A850) serves every letter, so a field one letter leaves stays for the next. Side A won: the coward's
  letter 0x3B to the defender's merchant when one of his ships fled, and his reputation there down (0x4F8CA0); a town
  plundered (0x633DB0 with the attacker's convoy; the music by whether it paid, 0x611649 with 0xF, else 0), a nest's
  loot ((r + 2 · its [+0x16]) · 50, r of the battle's generator); the money to the convoy's owner if a merchant
  ([+0x0], [+0x4B8]); the news 0x3A to the chronicle. Side A lost: the news 0x39, unless [+0xAC4] is 3 (no attacker).
  Then the report, as at sea but without the sea's skip of the hull-less ships, the plundered line and the music: the
  result of each team (0x6A227C..0x6A2294, a nest's 0x6AA1A4..0x6AA1AC, new in `GameText`; the town's name from the
  table 0x6DDA00 by the town's index, the letters' bug, fixed behind `fix_game_bugs()`), sent as the letter 0x29 to
  each side of the computer that is a merchant ([+0x5] the town, or his home for a nest). A human side gets the
  battle's window instead ([+0x1310], [+0x12EC], 0x41D9B0: piece 7).
- 0x633DB0 (`town_tick/sieges.cpp`) has its convoy now: the wares go into the convoy's ships from the first one while
  each has room, a full one handing over to the next (the same office goes on with it; the town's whole list again);
  a merchant's convoy has no limit; the offices of the ship's owner are left alone; the town's wares change the
  ship's average price, the offices' don't; the guide's [+0x15D] merchant (with a captain) gets the wares' value, 65
  of fame (0x672DE4) and, with 65 % of the loot, the letter 0x6A.
- 0x5FB9F0: the slot and the count, the scene's ships (side D's hull 0 at a nest the attackers took), and when the
  battle ended: maybe an event 5 for the attacker's convoy (0x50CB80, the town as the other side), 0x50BFD0 for the
  defender's convoy (unless 0xFF), the attacker's and the joined ones ([+0x2F1C], [+0x2F20]); at a nest, 0x514920.
- 0x514920: the nest's convoy broken up (its ships with a hull back to the nest's list [+0x12], the others deleted),
  and with no ship back and no tower standing the nest destroyed: [+0x15] 1, operation 0xB4 (0x542E40: a new pirate
  in the first free slot, 0x513720 or 0x513EC0, and 0x513D80 with two numbers of rand()), the merchants' [+0xE1], its
  map, and the first event 0x32 of the Hanse task of type 3 against it done ([+0x12] 2).
- The event 0x25 of a nest (0x4E1B84 → 0x515C00, `town_tick/events_rare.cpp`, `battle/pirate_nests.cpp`): the tower
  at the cell burns, its damage from 201 to 250 a tick at a time, then it leaves the pool's list (not to the free one).

The oracle: the letters of 0x5FE7E0 (0x5FEA54, 0x5FEEAA, 0x5FF55F) and 0x633DB0's 0x6A (0x6345D3) are in
`MAIL_CALLS` (until then the oracle kept them quiet, and the first comparison showed only p3vita's letters), and
operation 0xB4 in `PIRATE_OPERATIONS`. tick_probe has the probes of 0x5FE7E0, 0x602990, 0x5FB9F0, 0x514920 and
0x515C00, and 0x633DB0's passes its convoy.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `town_raids` | as in part 3, the steps, ends, destructors and convoys after them recorded | 3, 5, 7 (7: 505 ticks) | 0x5FD510 647 calls, 0x5FE7E0 19, 0x5FB9F0 19, 0x50BFD0 34: all equal |
| `pirate_town_attack` | as in part 3, with the ends | 3, 5, 7 | all equal; save 3 with a town plundered by a pirate convoy (0x633DB0) |
| `convoy_raid`, `town_attack`, `town_step_branches`, `town_battle_setup` | as in parts 2 and 3 | as before | all equal |
| `town_end_branches` | on the first town battle of `town_raids` with a defender: another raider of the attacker's owner joins by the game's way (0x506F33 → 0x60234C); 0x5FE7E0 called directly: the attackers win at the town of the player's first office with the player's guard ship fled, a convoy of three ships of two owners nearly full, the player's office and the town with wares and money (and again with every ship nearly full), again at once (no payment, no defender merchant, [+0xAC4] 3), the attackers lose with a ship fled, sunk and taken (the player's report with both sides' taken ships), with [+0xAC4] 3; then 0x602990 with the music's fraction 999 and the joined convoy | 1, 3, 5, 7 | all equal; 30 of 30 targets between them (29 in saves 3 and 7) |
| `nest_fire` | new events 0x25 at nests: towers 0x30 and 0x31 made of planned buildings, undamaged and at 240 (they burn out), a cell with no tower, an empty pirate slot, a town out of the world; one day | 1, 3, 5, 7 | 0x4D85C0 256 calls, 0x515C00 61–68: all equal; 8 of 8 targets in each |

Broken on purpose and caught: the plunder's fame (65 → 64), the report's taken lines of the other side, 0x515C00's
limit (250 → 249). A trap: `town_end_branches`'s first version sent the reports with taken ships only to the AI,
whose letters the mailbox throws away, so a broken report went unseen; the player's side gets it now. The world 7
days in the 12 saves: 0 «distintas».

The game hangs in the formation (0x600060, roadmap «Corregir los fallos del juego»): seen at tick 511 of
`town_raids` in save 7, where a new battle is set up once the earlier ones have ended (re/emu/sesion18/hang.sh:
0x6004C8/0x600622 from 0x600660, from 0x5FBFE0). p3vita never hangs there (the ship's own place, as with the fix).
Not yet checked here: the end at a nest (below, with the attack on the nest) and a human side (piece 7). Scripts in
re/emu/sesion19/ (README).

The attack on a nest (the fourth start; `town_tick/alderman.cpp` and `Sailing::nest_attack`, 0x4EBA71..0x4EBC5E): in
the Hanse task of type 3's phase 1, a merchant's ship at sea standing on the nest makes its convoy leave the sea
(0x50A4E0, which also says whether it was there: if not, the next ship) or, alone, leaves it with a convoy of its own
(0x505B60, 0x5062F0), state 0x14, nudged to the nest (0x50E280); it joins the nest's battle when the nest is destroyed
or its convoy out (0x515D00, 0x6130B0, 0x60234C), else the nest sets up its defence (0x514530: its map from the
template `iso/towns/stadtplatz<0xFE − ([+0xF] & 3)>.tow`, 251..254, which p3vita now loads too, `town_templates` by
number; its entries set on it, 0x4F9C80, 0x4FB9C0, 0x4FBDB0; its ships at home in its convoy with their upgrades,
0x51A4E0; with none, a new one, 0x516170) and a battle starts (0x611D80, 0x5FBFE0). The oracle: the alone ship's list
head is 0x4EAFE4's local [esp+0x14], written only by the convoy's path, so it holds what the stack held (or an
earlier ship's convoy in the same look: the first comparison showed it, a convoy whose next was itself); the oracle
sets it to 0xFFFF at the function's entry (`NEST_ATTACK_HEAD`, entry esp − 0x40), p3vita the same with the head
kept through the look. tick_probe has the probes of 0x514530, 0x50A4E0 and 0x542E40 (the last skipped: its record
is in the operations' queue; the executor 0x535760 compares it).

Two things of p3vita that only a town battle shows, fixed: 0x611649 and the boarding's music (0x60CCC5) turn the
levels 9, 11 and 12 into 14 with method +0x28 (a town battle: the defender's hits at a nest, [+0xAD2] 2, showed it
in `nest_attack_weak`); and the boarding's message names the taken ship's owner by the nest's captain in a town
battle at a nest when its side's guide doesn't (0x60C4EC).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `nest_attack` | a task of the candidacy made of type 3 in its phase 1 for the first AI merchant with three ships sailing alone, the nest moved to the first, the event queue (0x4D85C0) called directly: the first ship alone starts the battle; the second, with a free convoy in its [+0x8] (not at sea), is skipped and the third joins; the attackers armed, the nest's ships at hull 1 and the battle's towers at strength 1; then two days: the nest taken (0x5FE7E0, 0x5FB9F0 with the defenders' hull 0), its towers burning (0x515C00), destroyed (0x514920: operation 0xB4, a new pirate) and the task done (0x4EC354) | 3, 5 | 0x4D85C0 514 calls, 0x5FD510 33 and 21, the setup, the join, the end, the destructor, 0x514920, 0x515C00 100, the executor 0x535760 59 (with operation 0xB4): all equal; 14 of 14 targets |
| `nest_attack_weak` | the same without the attackers' guns and the nest's weakness: the nest holds | 3, 5 | all equal (after the music's fix); 3 of 3 targets |
| `nest_attack_branches` | each on a pirate of its own: an AI convoy at sea leaves it and attacks (0x50A4E0); a ship alone against a nest whose convoy is out with no battle there (its ships put in that convoy); one against a nest with no ship at home and no map (the new ship back at the nest, the convoy empty); and in the first battle a boarding called directly with side A's owner the player and the nest's guide sunk | 3, 5 | all equal; 8 of 8 targets |

Broken on purpose and caught: 0x50E280's x for a kind above 4, the boarding's owner at a nest. Not reached: a tower or
a planned building of the nest with no room on its map (0x514763, 0x5146D1). Equal as before: `nest_branches`,
`nest_reinforce` (3, 5) and every town battle scenario; the world 7 days in the 12 saves: 0 «distintas».

The town battles in the save (`battle/battle_save.cpp`): each battle's kind in the section (method +0x28: 1 for a
town battle; the reader 0x611AE0 makes a 0x2F24-byte battle, vtable 0x67AAA0, [+0x2F1C] and [+0x2F20] 0, and calls
its method +0x10 then +0x18 with 0, 0x600660), its record 0x5FBF30 / 0x5FBEA0 (the town and, for each of the 4 towers,
[+0x1EC4] u32 and [+0x1EAE], [+0x1EB2], [+0x1EBE]; the reader sets [+0x1E99] 0xA, [+0x2EF8], [+0x2F08] 0, [+0x2F18] 0
and [+0x2F1A] 1, so the first step makes the towers' places and items and the map of the water again) before a sea
battle's record (0x604600 makes 0x1168-byte scene ships for a town battle, vtable 0x67AAD0, [+0x1164], [+0x1166]
0xFFFF, [+0x127] 0, 0x61A4E0 with the place's low byte, and realloc's its arrays; 0x604220). (The writer sets [+0x5E]
1 first when [+0x2F18] runs: a human side, piece 7.)

The check: `scripts/write-scenario.sh` writes p3data's file with `p3save write`, which builds no Sailing: the battles
stay as read and their writer isn't exercised (broken on purpose, it stayed equal). So re/emu/sesion19/wb.sh: the
game writes the save after a scenario, loads it with the navigation and writes it again (town_oracle.py --write; its
load runs the routes' check 0x5048C0, which write_oracle.py's leaves out), p3vita loads it with its battles and
routes (`tick_probe --carga`, now with `--write OUT` in its non-continuous mode) and writes it, byte for byte. Two
things it needed: `tick_probe --carga` (not continuous) now gives the ships their routes as the game's load
(`assign_loaded_routes`: the matrix's, the battles, then 0x5048C0, where a ship off its route gets a new one; before,
only the battles: the ships back from a town battle showed as 8 and 18 differences); and p3vita's ship writer wrote
the own route's flag [+0x36] as it was, while the game writes 0 without a route, 1 when the ship's origin or
destination is no town (0x5163F2, with the points: a ship sent back to a point after its battle) and else the flag.

| Check | What | Saves | Result |
|-|-|-|-|
| wb.sh `town_attack` 1 | the save written with the town battle 22 steps in | 5 | the same bytes; the reload 0 differences |
| wb.sh `nest_attack` 0, `nest_attack_save` 0 | the nest's battle just started (the nest moved to the ship; the ship moved to the nest) | 3, 5 | the same bytes; 0 differences |
| wb.sh and ws.sh `town_raids` 1 | after the raids' battles (ships back at sea off their routes) | 3, 5, 7 | the same bytes; 0 differences |
| write_checks.sh check / reload | scripts/write-check.sh and write-reload.sh | the 12 | 0 different (save 7 its 12 known bytes); the reloads 0 differences |

Broken on purpose and caught: a tower's [+0x1EBE] written + 1 (4 bytes of the section), [+0x2F1A] read as 0 (the
reload). Then, with the final code, every scenario of the piece and the battle regressions again (all equal), the
world 7 days in the 12 saves (0 «distintas»), ctest and the Vita build.

## The battles' piece 6, part 5: the town battle's window texts, a town as the player knows it (2026-11-07)

The viewer's part of the town battle: nothing of it writes into the game's memory, but what it shows is the game's
and is checked against the game.

**The window's texts** (`Sailing::town_attack_message`, `town_end_message`, in `take_player_messages`): the start's
(0x5FD102..0x5FD3DD: the player attacks a town or a nest, or is attacked as a side D) and the end's (0x5FF5B6..
0x5FF76D, by whether the side's team won and [+0xAC4]: 0 fled, 1 sunk or fallen, 2 a capture, none, 3 no attacker
or no defence). The game writes them into [+0x1310] only on its window's path (a human side of the local player);
the oracle takes the busy path at the start (`BATTLE_WINDOW_JUMPS`, as p3vita), and the end's window has no busy
path: a battle over at its setup (the player's raider at a town with no tower nor guard ship) reaches it. So:
- at the start, scenario `town_battle_texts` runs the game's fragment on its own after each setup
  (`town_start_text`: [esp+0x14] the attacker ship's offset, [esp+0x20] the town, esi the battle, ecx the player,
  eax side A's owner; up to 0x5FD3E0) and puts back what it writes ([+0x1310], [+0x1E90], [+0x1E91]);
- at the end, the oracle (with --pirates) keeps [+0x1310] at 0x5FF5B6, prints the game's text at 0x5FF770 («town
  battle end window: ...»), puts [+0x1310] back and goes on at 0x5FF810, the next side (`TOWN_END_WINDOW`):
  p3vita writes none of the window ([+0x1310], [+0x12EC], [+0x12E9], [+0x12EA], [0x6E59CD]) until piece 7;
- tick_probe --messages prints p3vita's texts on one line, with each call's esp (an end inside a setup, a battle
  over at once, is recorded too), and re/emu/sesion20/texts_cmp.py puts both in order.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `town_battle_texts` | town battles set up directly (0x611D80, 0x5FBFE0) with the player on a side: his ship (a convoy of its own first: 0x50CC90 in port, or 0x505B60 and 0x5062F0 at sea, as a raider has; the game reads [+0x65E] unchecked) attacks a town with a guard ship or towers, a town with no tower ([0x768] emptied for the call) nor guard twice (the plunder paid, then «recently attacked»), the first pirate's nest, his convoy of two a town; and he defends as a town's guard ship against a pirate convoy's guide and an AI ship alone; then 0x5FE7E0 on the battles that go on with each [+0xAC4] won and lost, and once with the player's side the computer's | 1, 3, 5, 7 | 0x5FBFE0 and 0x5FE7E0 all equal; the game's texts and p3vita's equal: 22, 29, 29 and 29; 19 of 19 targets in saves 3 and 7 |

Broken on purpose and caught: the outrigger's two texts swapped (4 texts of 29). The Spanish exe's texts (their
addresses found by hand: 0x6A1D98.. is 0xD8 lower there, 0x6AA194.. 0x608 higher) printed with tick_probe --exe
(re/emu/sesion20/texts_spa.sh): the game's Spanish words. Two traps of the first version: an AI ship still in the
sea's list chains its next [+0x6] into its new convoy (the game's walk then counts another owner's ship: the
known hang of 0x5FCA7A, roadmap); and a convoyless attacker makes the game read convoy 0xFFFF's owner.

**A town as the player knows it** (0x535300 on the towns' history 0x6DE588, `town_situation_known` in
`player_actions.cpp`; a probe in tick_probe): the sea map's symbols of each town (0x44BFD0) and their tooltips
(0x452973) come from it: the town's [+0x2C8] | 0x7E0000 and the history's entry of the world's day, plus 16,
less the player's lag for the town (his slot's table), modulo 16, or the day after without a slot or table.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `town_symbols` | 0x535300 on every town as it is; town 1's [+0x2C8] and history retouched, the player's lag for it 0, 5, 15, 16, 0xFF; his table's pointer 0; his slot another merchant's (every town) | 1, 3, 5, 7 | 54 calls equal in each; 3 of 3 targets |

Broken on purpose and caught: the day after as the day itself (5 calls of 54 in save 3). With all this, every
scenario of piece 6 (`town_raids`, `pirate_town_attack`, `convoy_raid`, `town_attack`, `town_step_branches`,
`town_battle_setup`, `town_end_branches`, `nest_fire`, `nest_attack`, `nest_attack_weak`, `nest_attack_branches`),
the battle regressions and re/emu/sesion8/old_battle.sh as before; the world 7 days in the 12 saves, 0 «distintas».
Scripts in re/emu/sesion20/ (README).

## The battles' piece 7: the battle the player directs, the human side's engine at sea (2026-11-07/08)

What the game does in a battle the player directs, with its addresses, is in re/emu/sesion21/player_battle_notes.md.
The user's choices: the engine first; the sea map's icon as the game; the sounds' rand() reproduced in the engine; on
the Vita the question with two buttons and a time bar (the interface, part 3).

**The oracle's stand-in window** (`TownOracle.use_battle_window(sound_variants)`, only in the scenarios of the
window's path): an object at 0x05100000 put in *0x6CBB10, whose vtable traps every method but +0xC8 (whether open,
[+0x48], as 0x4B2200) and +0x118 (closed with the result 0); 0x41D9B0 opens it (the description copied to [+0x5B8],
its text printed) and `close_battle_window(result)` closes it (10, [0x66BDC0], is its button). With it the sea
battles' `BATTLE_WINDOW_JUMPS` are off; `HUMAN_UI_JUMPS` and `HUMAN_UI_SKIPS` jump over the views (0x608230's town
view, sea map and clouds; 0x611E50's; a ball's sprite; the cell under a landing ball; 0x6102A9's views; the town
view's animations of a ball landing, hitting a ship and its smoke, whose rand() still runs); `SOUND_LOOKUP` (0x443690
on *0x6CBDB8) answers the sounds' variants (0: the sound off). Region WN (u8 open, u32 result, u32 the variants) is
p3vita's `SaveGame::battle_window`, present only when given (the checks, later the viewer); without it p3vita takes
the busy path as before (0x606BAE: operation 0x96 with 1). The sea map's icon: `SEA_MAP_ICON` (the oracle records it
and goes on at the flag's clear), p3vita's `Sailing::tell_sea_map`. The scene ship's [+0x20] (its goal's x, y) is a
number for the comparison (`SCENE_SHIP_NUMBERS`), and tick_probe names a difference in region BT by its block
(`battle_place`).

What p3vita does now in a sea battle with a human side, each piece checked against the game:
- the question and its answer: the setup's window path (0x60659B..0x606BAE: the attack's text into [+0x1310], the
  description [+0x12EC], or [+0x12E9] when another window is open), the step's window branches (0x606E67..0x607011:
  the waiting question opened, the answer as operation 0x96 once the window is closed, [0x6E59CC] the slot with its
  button), the countdown and its close (0x607172), the over path (0x6071D6), 0x608230's human branch, 0x611E50 (a
  loaded battle put on the screen), 0x6102A9 (taking a battle), 0x6100D9 (giving it back), the boarding's window
  (0x60CA4E) and operation 0xC8 (`Sailing::set_time_mode`);
- the orders (battle/orders.cpp): the handlers 0x540F50 (0x92 fire), 0x541050 (0x93 a target), 0x541200 (0x95 a point,
  with 0x6270C7), 0x541380 (0x97 board or plunder), 0x5414E0 (0x98 the sails), 0x5415E0 (0x9A flee), 0x541700 (0x9B
  the white flag), 0x536D04 → 0x6116A9 (0xA0 leave); the interface's builders 0x6103E9, 0x610579, 0x610C09, 0x610FD9,
  0x608360, 0x608550; the step's re-send of a held move order (0x6078B8);
- the end's window (`Sailing::sea_end_message`, 0x60DDA7..0x60E8C3; 22 new text pairs in game_text_addresses.inc);
- the cannon balls (battle/balls.cpp): 0x61DD4F's human tail (0x61E628..0x61E8DC), 0x61E8EF, 0x6214CB, 0x6111B9 (a free
  slot), 0x602A90 (a ball, with the world's rand()), 0x603130 (its sub-step), 0x603470 (a hit, the smoke's rand()),
  0x60A73C (its way across a hull), 0x608850's kind 1; in the save, 0x602E20 and 0x602EF0 inside 0x604220/0x604600;
- the sounds (`Sailing::battle_sound`): with the battle on the screen each sound takes one of the world's rand() when
  it has variants: the broadsides (0x61EF71), a ball landing (0x60330C) and hitting (0x6036A6), the rock (0x608C98),
  the islet (0x608D71), the crash (0x60911F), the boarding (0x61F213).

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `battle_question` | sea battles against the player set up directly: the question opened and its countdown to the end (the step closes the window; 0x96 with 1), closed without its button (1) and with it (0: the battle on the screen, 0xC8 with 2, five steps of 5 sub-steps), a fourth battle while busy, 0x611E50 with and without a battle on the screen, windows waiting ([+0x12E9]), a battle given back (0x6100D9) and one taken (0x6102A9) | 1, 3, 5, 7 | 0x605420 4, 0x606CC0 23, 0x611E50 2, 0x6100D9 1, 0x6102A9 1 in each: all equal; 10 of 10 targets |
| `battle_question_saved` | tut4's saved battle (the player's human side with no question waiting: 0x611E50 puts it on the screen) | tut4 | 0x606CC0 8, 0x611E50 1: equal; 2 of 2 |
| `battle_orders` | `player_battle` (below); the builders called directly and their operations run: plunder, capture, neither; the sails 4 and 0; a target; a point, sent and held; the white flag up and down; flee; 0xA0 | 3, 5, 7 | 0x535760 17, 0x606CC0 10, 0x608550 8 and the builders: all equal; 9 of 9 |
| `battle_end_window` | 0x60D299 called directly on the player's battle with each way it can end (won beating or as he fled, a named or unknown pirate, lost fleeing or beaten, [+0xAC4] 3 and 2, a window open) and against an AI merchant's ship (also side 1 as the nest, 0xFE) | 3, 5, 7 | 0x60D299 15 in each: all equal; 12 of 12 in 3 and 7 (11 in 5) |
| `battle_balls` | the two ships abeam and still, 40 steps of 84 with the order to fire, the enemy moved away (the balls land), fire again, 20 steps | 3, 4, 5, 6, 7, tut1, tut3 | e.g. save 3: 0x603130 633, 0x60A73C 204, 0x603470 9, 0x6214CB 12: all equal; 6 of 6 in 3, 4, 6, tut1, tut3 (4 in 5 and 7) |
| `battle_balls_sound` | the same with the sound on | 3, 4, 5, 6, 7, tut1, tut3 | all equal; 3 of 3 in 4, 6, tut1, tut3 (the hit that costs a gun, 0x61F96F's 1, comes by the battle's generator) |
| `battle_sounds` | the sound on: a rock and an islet (0x619450) round the player's ship and 0x608850 on each, then the pirates' ship alongside and 20 steps (they crash and board) | 3, 4, 5, 6, 7, tut1, tut3 | all equal; 4 of 4 in 4, 5, tut1, tut3; save 5 to the battle's end and destruction (0x608850 22 086, 0x608F70 247, 0x61F1BF 78, 0x606CC0 21) |
| `battle_balls_save` (wb.sh, 0 days) | the balls in flight (9, 5, 5) written and read back | 3, 5, 7 | the same bytes; the reload 0 differences |

**`battle_sounds` hung** (save 5, under re/emu/sesion18/uc.sh's limit): the battle ends (the player's ship plundered)
and, when it is destroyed, the game's 0x504970 (the towns' wares on the way, from 0x50BFD0) never ends. The cause was
the scenarios' `player_battle`: it set the battle up directly (0x611CD0, 0x605420) with the pirate's convoy still in
the list of the convoys at sea, so at the end 0x50BFD0 put it at the list's head again and made a ring. Now it starts
the battle as the game's attack does: the convoy out of the list (0x50A4E0, as 0x507BAE), its guide's target set,
then 0x50BC40 (which also puts both convoys in state 0x14). Its `step` stops once the battle is gone. Two traps found
on the way: the oracle killed by the limit leaves its recording's last sample half written (Python's buffer), and
tick_probe then shows a false «distinta» (save 5's last step, its sub-steps' counter as before); and a target in the
middle of an instruction (`@61f205`, now `@61f213`) is never hit (re/emu/sesion21/trace_during.py and hang_during.py
found both). Since `player_battle` changed, every scenario that uses it was run again (the table).

For the network game: the sounds' rand() depends on the sound being on. And the boarding's sound (0x61F1BF) takes it
once per boarding on the PC but every sub-step here: the game keeps in [+0x14A] what the town view returns for it
(0x595B00 → 0x594AA0: 1 with the view open and one of its 4 sound slots free and not already playing that sound);
the emulator has the view closed (0), as p3vita. With the interface it should be 1 (roadmap, phase 4, point 7).

Broken on purpose and caught: the boarding's sound left out (save 5: 0x61F1BF 78 of 78 and 16 steps different). With
all this, every scenario of piece 6 (as listed in «The battles' piece 6, part 5»), the battle regressions
(`battle_rocks`, `chase_battle`, `hanse_fleet`, `raid_fleet`, `battle_join`, `battle_branches`, `pursue_branches`,
`raid_arrival`), re/emu/sesion8/old_battle.sh, `town_battle_texts`, `town_symbols` and the town battles' save checks
(wb.sh) as before; the world 7 days in the 12 saves, 0 «distintas»; write-check (save 7 its 12 known bytes) and
write-reload, 0; ctest and the Vita build. Scripts in re/emu/sesion21/ (README).

**The town battle's human side** (2026-11-08): with that, part 2 (the engine) is whole.
- The question at the setup (0x5FD0E7..0x5FD481, battle/town_battle.cpp): with no battle on the screen and no
  window open, [+0x1E90], [+0x1E91] (0xFF at a town the player attacks; the captain of convoy [+0x65E]'s guide when
  he is attacked, unchecked by the game), the text, the description (as the sea's) and the window; else the busy
  path as before. 0x600660 (method +0x18) puts the battle on the screen after the formation when the player's first
  side is human.
- The step (0x5FD510, battle/town_step.cpp): a waiting window opens (0x5FD6A1, 0x5FD82B, over 0x5FD9FA); the answer
  (0x5FD6CD: unlike the sea, with the side's count above 0, also 0xFFFE and 0xFFFF); with the count at 0 the
  countdown [+0x2F18] and at its end 0x6100D9 (0x5FD7C4); the count with the window's close (0x5FD992); at the first
  tower standing with the player's defending ships all out, the countdown 0xFA and once the end window «You fled
  with your outrigger...» (0x5FDE05..0x5FDF2E); each ball's sub-step (0x603130) after the towers; the held move
  order sent again (0x5FDFBB; the selection's count [+0xAD0], not its pointer as the sea's).
- The end window (0x5FF575..0x5FF809, battle/town_end.cpp): written only with SaveGame::battle_window present
  (without it the oracle still skips it, TOWN_END_WINDOW, and the text goes to the viewer's messages).
- The balls: a tower's (0x5FE6E0: from its place moved 0x11 toward the aim, no shooter, word 0x1C; its sound
  0xEE5C); the town ship's broadsides (0x62542E..0x625899, as the sea's 0x61E628: the aim's offsets kept for the
  ships and the towers; the order's search includes the towers, stored as k); a ball crossing a tower (0x60117B, the
  diamond ± 0x22) in 0x5FF8E0: the shooter's team's mode, 0x60130B with its damage, the music, on the screen the
  sound 0xEEA2 and damage / 2800 puffs with a rand() each; the sounds of a tower falling (0x601546) and of a ship
  on the land (0x6010D2).
- The tower target (0x6016CB, battle/orders.cpp): the cell the viewer gives (the oracle skips the town view's
  0x590960), less the map's ends at a town; operation 0x93 with 0xFFFE − k for every selected ship.
- The save (battle/battle_save.cpp, savegame_write.cpp): the town battle's writer sets [+0x5E] 1 in the battle when
  its countdown runs (0x5FBEA6), before its record.

The oracle: with the stand-in window TOWN_WINDOW_JUMPS (0x5FD0E7) and TOWN_END_WINDOW are off; HUMAN_UI_JUMPS has
0x600660's views (0x6006E9 → 0x600755), HUMAN_UI_SKIPS the town view's animations (0x5FFABC, 0x5FFBD1, 0x601536) and
0x590960 (0x60171E). tick_probe has a probe of 0x6016CB.

| Scenario | What it runs | Saves | Result |
|-|-|-|-|
| `town_battle_window` | town battles set up directly with the player on a side, their steps one step at a time with every gun and tower loading: the question and its count to the end, closed without and with its button (the battle on the screen), a third battle meanwhile (busy), 0x5FE7E0 with each kind and result and with another window open, the waiting end window; his defence against an AI ship without its captain and a pirate's guide, his ships all fled (the countdown, the end window), the countdown at 1 (0x6100D9); retouched waiting windows; an undefended town (over at its setup) | 3, 5, 7 | 0x5FBFE0 6, 0x5FD510 15, 0x5FE7E0 9, 0x6100D9 1, 0x535760 8: all equal; 22 of 22 targets |
| `town_battle_balls` | he attacks the first town with towers and directs it; his ship (with guns) 300 east of the first tower; 16 steps of 84 with his order to fire, his target the tower (0x93), the order again 600 east, 600 west and 300 west; the battle given back; his defence against a pirate's guide, four steps | 3, 5, 7 | e.g. save 3: 0x5FF8E0 32 347, 0x5FE080 2352, 0x624950 1576, 0x603130 1384, 0x60130B 7: all equal; 7 of 7 |
| `town_battle_balls_sound` | the same with the sound on and the first tower weak (it falls) | 3, 5, 7 | all equal; 5 of 5 |
| `town_battle_orders` | he directs a town battle; the selection his ships (and an enemy where there is one); 0x6016CB at the first tower's cell, a cell with no tower, no selection; 0x608550 held and a step (re-sent), let go; the sails | 3, 5, 7 | all equal; 4 of 4 |
| `town_battle_save` (wb.sh and re/emu/sesion21/wfirst.sh, 0 days) | his defence with his ships all fled and the countdown running (82 at the save) | 3, 5, 7 | the same bytes, the reload 0 differences; the first write's battles section equal (wfirst.sh; its header and events' size differ: the recording has no such parts) |

Broken on purpose and caught: [+0x2F18] 0xF9 (2 steps), the puffs one more (2 calls of 0x5FF8E0 and 2 steps), the
tower target 0xFFFD − k, the save without 0x5FBEA6's write (caught only by wfirst.sh: wb.sh compares the game's
second write, from a file that already has it). With the final code, everything listed above for piece 7 and the
regressions again, all as before; the world 7 days in the 12 saves, 0 «distintas»; write-check, write-reload, ctest
and the Vita build.

**The battle's screen at sea** (2026-11-08, part 3; the viewer's src/app/battle_view.cpp): what changed in the
engine is the viewer's and leaves the game's memory as it was. Sailing::fn_612db0 (0x612DB0, the battles'
real-time clock: operation 0x94 from the ms since [+0xC44]) runs only from the viewer, in time mode 2, and then
step_battles' rule of 84 steps a tick is off (Sailing::set_real_time_battles; tick_probe and the oracle never set
it); it reads the real clock, so it isn't checked against the game. Sailing::BattleEffect (a shot, a splash, a hit:
what the town view would show) is kept only with SaveGame::battle_window present and the battle on the screen.
Checked after it: the world 7 days in the 12 saves (0 «distintas»), `battle_balls` (3), `battle_sounds` (5) and
`battle_question` (3), all equal.

## The new game: 0x544E50 and its operations (2026-11-11)

What the new game window does when the player starts a game (0x499252..; roadmap, phase 2, «Partida nueva desde
cero»): the settings (*0x6CC3E8), the map into a setup object (0x549940 → 0x5448A0: `Maps/Standard24.gmf`, an LZ blob
also in the archive as `maps/Standard24.gmf`; p3vita: `GameMap`, `parse_game_map`, `load_game_map`), then 0x547F10:
srand(time) and **0x544E50**, which runs at once (one player) 0xB7, an 0xAF for each town from the last, 0xB0 for
the names that differ from the game's, 0xB1, 0xAC, 0x7E, fifteen 0xAD, the 0xB4 pirates and 0xB3, and queues 0xC4
(the world 70 days on). All in `src/p3data/new_game.cpp` (with the new game's branches of the founding in
`town_tick/new_town.cpp` and `town_tick/construction.cpp`); the notes in `re/emu/sesion24/new_game_notes.md`.

`tools/oracle/newgame_oracle.py` runs it in the emulator from the oracle's empty memory (no save loaded): the
startup's names object and towns' table (0x5121C0), the expeditions, the settings (by default `1.pat`'s, with
`--year` and `--home`), the setup object written from the .gmf (its CStrings built by hand), `--seed` as srand's,
and 0x544E50 through a trampoline. With `--probe` it records `--functions` as **wide samples** («T»: 24 u32 of the
stack instead of 8): 0x544E50 keeps each operation in its frame, beyond the 8 words of a normal sample, and
tick_probe's 0x535760 probe takes it from there (and prints the operation's code). tick_probe has a probe of
0x544E50 that reads the archive's Standard24. It writes the game's .pat after it (`re/emu/sesion24/ng.sh`;
`look.sh` reads it with p3save: 24 towns, 24 town merchants with 750 000 coins and four ships each, 12 AI merchants).

| Recording | Result |
|-|-|
| `ngp.sh --functions 544e50,535760` (seed 1, 1300, 1.pat's settings) | 0x535760 48 of 48 equal (0xB7, 24 × 0xAF, 3 × 0xB0, 0xB1, 0xAC, 0x7E, 15 × 0xAD, 0xB4, 0xB3); 0x544E50 equal, also its queued 0xC4 |

**The whole new game** (the same day, part 2): after 0x544E50 the window queues 0xA7 (the player; two rand() of its
own) and 0xC8, and the queue runs: the 0xC4 is one advance_time (0x530E80) to 70 days later, whose operations wait in
the queue (0x546870 runs a copy of it) behind the 0xA7; the money's cap of advance_time's end (0x53106F, which p3vita
didn't have: it now runs after each tick, `cap_merchant_money`); the 0xA7; then the window queues the player's names
(0xAA, 0xAB, 12 characters and then 11 at a time) and the next frame runs the held operations, the 0xA7's (0xC0,
0xC6, 0xC8) and the names. p3vita: `start_new_game` (new_game.cpp; `advance_game_tick` without running the queue);
the oracle: `newgame_oracle.py --stop advance|player` (`TownOracle.advance_tick(defer=True)`, the game object's
[+0] = 1 as 0x54B230 leaves it alone, the chronicle's letter of 0x530470 connected, `MAIL_CALLS`). Both write the
.pat (`p3save newgame`); `re/emu/sesion24/ngc.sh STOP [ARGS]` compares them with compare_written.py:

| Run | Result |
|-|-|
| `ngc.sh ops`, `advance`, `player` (seed 1, 1300, 1.pat's settings, home 9, two ships, «Johann Kaufmann») | the .pat equal byte for byte (929 455, 931 311 and 942 262 bytes; only the game's pointers differ, written 1 by p3vita) |
| `ngc.sh player --seed 12345 --year 1340 --home 3 --female --ships 1 --first "Margarethe Elisabeth" --family "von Brandenburg"` | equal (943 751 bytes): the year's productivity and the extra weeks, a woman, one ship, names longer than 12 characters |
| `ngc.sh player --seed 777 --settings-from 3.pat --home 10` | equal (939 919 bytes): another difficulty, three pirates, one ship each AI merchant |

Found by comparing the files (the game's writer, p3vita's fixed): a captain's [+0xE] is written as a bool (0x4FDE30:
a new game's free captains have 0xFF there); the save's size (0x549C60 → 0x5350F0) frees the human players' slots
of 0x6DE588 whose merchant doesn't exist or without their towns' bytes (0xFF); the home town's name of the settings
comes from the table 0x6DDA00 by the index (a game bug), which the founding (0x5127E0) and 0xB0 (0x512830) fill by
index: `SaveOpaque::town_name_table`, by number after a load as before (the letters' and the chronicle's game bug path
reads it). With all this: write-check (the 12 saves as the game writes them; 7's known 12 bytes), letters-check (the
12, all equal), the world 7 days in the 12 saves (0 «distintas») and the Vita build.

Caught on the way (real differences, fixed): the event queue's last two first events at tick + 0x5A00 (0x4D8B10
keeps that sum in its argument's place); a town founded when there are no sieges creates them all (0x532260;
p3vita only grew existing ones: no save starts without them); the queued 0xC4's last four bytes, which are the
0xB3's (0x544E50 uses one operation buffer for all, 0x535740). 0xB0 writes the names object (SaveOpaque::town_names),
which the oracle doesn't record. With it the world 7 days in the 12 saves (0 «distintas») and the Vita build.

### The new game window's settings (2026-11-11)

What the «Game settings» window writes when «Start» is pressed (0x499291..0x499505: the settings over what
*0x6CC3E8 held; 0x49958D..0x499842: the player's ships by the last detail, the sex, the names) is UI code the oracle
doesn't run; p3vita's `new_game_settings` and `new_game_player` (new_game.hpp) were read from it and checked two ways:
- `tests/new_game_test.cpp` (ctest `new_game`, no game data): with the choices that give missav/1.pat's settings
  (1300, the speed 5, no goal, level 0 with every detail 1, the map's productions, home 9) the whole 0x4C bytes come
  out as 1.pat's (its byte 8 as the game loads it, 14), the bytes the window writes spoiled first; another set of
  choices byte by byte; the goal's branches; the level from the details (0x498EFD), the Hanse towns round the map
  (0x544E00, 0x544E30), P2.CFG's limits (0x497C31..), every ball's rule and state (0x498760, 0x499AF0, 0x49A2D0), the
  wares of the home town's panel (0x49C410). Breaking [0xD] (3, a game of one player) on purpose fails it.
- `re/emu/sesion24/ngw.sh player "--seed 7 --year 1340 --home 18 --female --first Margarethe --family Hildebrandt
  --level 3 --start 1 --speed 2 --goal 3 --goal-time 5" "..."`: `p3save newgame --window` builds the settings and the
  player from those choices, writes the settings for the oracle (`--settings-from`), and both new games' .pat are equal
  (950 334 bytes, 0 different).
- The «Details» window's balls (0x49B5C0, 0x49B180) in the same test. And a map of the map editor (the window's map
  choice): `ngc.sh player --map Prueba2.gmf` (`re/emu/sesion24/mkmap.sh` makes it from Standard24: 23 towns, without
  Novgorod; Bergen a Hanse town; Luebeck's efficient and inefficient productions swapped), `p3save newgame --map` and
  the oracle's `--map`: equal (904 151 bytes, 0 different).

## The trade routes, part 1: the stops' pool and the six operations (2026-11-11)

The pool of the stops (*0x6DD728, records of 0xDC bytes) is live state now: `SaveGame::trade_routes` (it was in
`SaveOpaque`), and both the oracle and tick_probe have it as a region, **`AU`** (the stops, as many as the u16
[0x6DD72A]; `stop[i]+0x..` in the reports). The operations 0x68..0x6D are in `run_operation`
(`src/p3data/trade_routes.cpp`, with 0x4D4C90, 0x4D4DD0, 0x4D4E80, 0x4D4F60, 0x4D5AB0, 0x509030, 0x51A3C0,
0x51A450 and 0x5171E0) and in the oracle's `OPERATIONS`; the route window's redraw after 0x6B (0x48FD90 on
*0x6CE6D0) is silenced (`QUIET`).

| Scenario | What | Saves | Result |
|-|-|-|-|
| `trade_route_ops` | on the player's first ship in port (a captain): 0x6C three stops (the pool grows to 150), two at another town (the old route released with its ships), a town out, no stops, a ship out; 0x6A a stop inserted, a town out, the head's town changed with the ship on it (to a town with his office and without: the office transfers cleared), the same town, no ship, a stop out, under a ship at sea (0x5171E0), the head removed (the ship moved on, the bit passed), the only stop removed; 0x69 a ware to sell, to buy, to the office, an amount only, a ware out, the order without the ware (reset), the 25th place (the low byte of ware 0's price), wares twice; 0x6D action 1 at a town with and without [+0x76C] & 0x40 and at a town out, 5, 0, a stop out; 0x6B a stop made first, one already after the other, moved, the first stop moved, the ship's stop removed, another removed, one out of the route, a ship out, the head alone (the route gone); 0x68 nothing to do anywhere, a ware to take from the office, to sell, stopped, a town without a deep port and a closed one, no captain, [+0x15C], no route, sailing (0xF: 0x5172A0), the state 8 to another town and to its own (with the town's [+0x994]), the shipyard (6) alone and as a convoy's guide, a convoy started, stopped and with a big ship; 0x6C and 0x6B on the convoy; 0x6C with the pool running out in the middle | 1, 3, 5, 7 | 71–78 operations equal; 85 of 85 targets in 1 and 3, 83 in 5 and 7 (the player's ship is big there: not the small ship's branches) |

Breaking the bit 0x8 of 0x6D on purpose: that operation differs in `stop[2]+0x0`. Not made: 0x4D4E80 on a stop
whose next is out of the pool (the operations never leave one) and 0x69 for a merchant out (the game writes past
the merchants' array: in the oracle into ship 0, `P[0]+0xe4`; not reproducible). Three game bugs (roadmap,
«Corregir los fallos del juego»): 0x4D4E80 reads past the pool (harmless from 0x6A), 0x69 checks the stop with
`ja` and 0x6C loses a link when the pool grows (fixed behind `fix_game_bugs`, ctest `game_fixes`). The world 7 days
in the 12 saves: 0 different; `write-check`: as before (save 7's 12 bytes of the battles); `write-retouched` (two
stops): 0 different.

## The trade routes, part 2: the ships on their routes (2026-11-11)

Rewritten in `src/p3data/trade_routes.cpp`: a docked ship of a human on its route (0x518860, from the docked
state 0x5067D0, which now gets the `Sailing`), a docked convoy on its guide's route (0x503230, from the convoys'
update), the trading at a stop (0x4D5200, with 0x500EC0; the report 0x07), the next stop before a closed port
(0x4D5900, from 0x506EEF and 0x502831), and the route released (0x4D4DD0) where p3vita skipped it: 0x507FB0,
0x509250, 0x50BFD0 (both), 0x5017F0, 0x514D40. The oracle no longer silences 0x518860 and 0x4D5900
(`QUIET_SHIPS`), lets the two reports run (0x4D55F9, 0x5035CD in `MAIL_CALLS`) and tick_probe has probes for
0x518860, 0x503230, 0x4D5200 and 0x4D5900. A scenario's `during` may now return a function that runs after each
tick (`retouch_unchecked.py`: a change once the world has moved).

Each scenario of `retouch_unchecked.py` gives the player's first ship in port s (fit to guide) a route of two stops
made with the window's operations: at its town t buy the two wares t has most of, at the nearest town u sell them;
then 0x68. Recorded: 0x518860, 0x4D5200, 0x503230, 0x4D5900 and the executor.

| Scenario | What | Saves | Result |
|-|-|-|-|
| `trade_route_ships` | the ship alone on its route 8 days (cargo put into the office, office goods taken, the report at the first stop) | 1, 3, 5 (7) | 0x518860 15–16 calls, 0x4D5200 8, the operations: all equal; 15 of 15 targets (save 7: the ship doesn't sail) |
| `trade_route_closed`, `_home`, `_far` | u closed (0x200) once the ship sails to it: 0x4D5900 to the next stop; with nothing to do at t either: home; with home closed too and both closed towns without their shipyards: the nearest town with one | 1, 3 | all equal (0x4D5900 1 to 7 calls); 3, 2 and 3 targets |
| `trade_route_repair` | the second stop with the repair bit, the hull at a half: 0x52ACD0 | 1, 3 | equal; 2 of 2 |
| `trade_route_bad` | a stop at a town out of the world (dropped) and no sailors (the line 0x28) | 1, 3 | equal; 3 of 3 |
| `trade_route_stop` | the second stop with the bit 2 (the route ends there) | 1, 3 | equal; 1 of 1 |
| `trade_route_convoy`, `_away`, `_closed`, `_repair`, `_guide` | the ship guides a convoy with another of his ships: the members trading one after the other on a copy of the stop, the convoy's report, the captain lent; the guide's stop at u while docked (it sails at once); u closed at sea (0x502831 → 0x4D5900); a member at half its hull (the convoy's state 4, 0x52ACD0); the guide without sailors at sea and the other ship with a stop of its own (0x5017F0 at the docking: its stop released with its ships, the route inherited) | 3, 5 (7) | 0x503230 1 to 8 calls, 0x4D5200 up to 16, 0x5017F0 12–13: all equal; all targets |
| `trade_route_release` | each ship with a route first: operation 0x0A (0x507FB0), a ship sold to an AI merchant (0x509250), a pirate convoy after its battle (0x50BFD0, its guide with a stop), a nest's ship leaving (0x514D40) | 3, 5, 7 | equal; 5 of 5 |
| `trade_route_branches` | 0x4D5200 and 0x518860 called directly from retouched states: the stop at u, no captain, a town without [+0x76C] & 0x100 (its [+0x6F1] the owner and not), little money and none, selling down to five limits (the unit more), nothing to do anywhere (0x24), the repair bit without a shipyard, a twentieth of the hull (0x23), the port closed (0), a stop at a town out of the world (no route left) | 1, 3, 5, 7 | equal; 11 of 11 (save 7: 10) |

Not reached: the unit more sold after the town's limit (0x4D549E: 20 limits tried, those whose stock falls well
into a unit; its code is the main sale's), 0x50BFD0's other release (0x50C77C: a ship of no merchant in a
merchant's convoy broken up after its battle).

**The world with routes, continuous** (`re/emu/sesion25/world_routes.sh`): the scenario only prepares, the game
writes that save, and the whole world runs 7 days from it in the oracle while p3vita runs its own from its load:
`trade_route_ships` in saves 1, 3, 5 and `trade_route_convoy` in 3, 5, 7, **0 different**. Breaking the captain's
discount of 0x4D5200 on purpose: 47 663 different (the merchant's money, the ship's prices). The world 7 days in
the 12 saves: 0 different.

**A game bug that hangs the game** (fixed behind `fix_game_bugs`, ctest `game_fixes`): 0x4D5900's last resort, the
nearest town with a shipyard, doesn't look at a closed port, so a ship before its closed port with nothing to do on
its route and its home closed is sent to that same town (or to its closed home), arrives again in the same tick and
so on for ever: the oracle hangs in that tick (first seen with `trade_route_closed_far` before both closed towns
lost their shipyards).

## An AI ship before a closed port: 0x51A2C0 (2026-11-11)

Found while doing 0x4D5900, next to it, and done at the user's request. `Sailing::fn_51a2c0` (sailing.cpp, with
`closed_port_destination`, the choice): the open town nearest by the world's travel times (0x531B70 on
`SaveGame::town_travel`), without the closed ports (0x4000E00) and, for some ships, those without a deep port (bit 1).
Connected at its three sites: an AI ship alone at a closed port (0x506ECD, `Sailing::arrive`), a convoy of the AI (or
of a human not of all his ships) at one (0x502872) and an AI convoy at sea without its route (0x50241B). The oracle
no longer silences it (`QUIET_SHIPS`); tick_probe has its probe.

| Scenario | What | Saves | Result |
|-|-|-|-|
| `ai_closed_port` | the destinations of an AI ship alone (a small one and a big one) and of two AI convoys at sea closed ([+0x2C8] \| 0x200), and an AI convoy at sea whose guide loses its route ([+0x24] = 0); 4 days | 1, 3, 5, 7 | 0x51A2C0 11 to 21 calls, all equal; 6 of 6 targets in 1 and 5 (3 and 7: no small AI ship alone at sea) |

From the state the scenario leaves, written by the game, the whole world 4 days continuous
(`re/emu/sesion25/world_routes.sh ai_closed_port 4 1 3 5 7`): 0 different. The world 7 days in the 12 saves, now
with 0x51A2C0 for every AI ship: 0 different. Two game bugs, fixed behind `fix_game_bugs` (ctest `game_fixes`): the
ship alone is passed its town after it was cleared to 0xFF (every travel time 0xFF: the first open town by its
number), and the big ship's test is the wrong way round (a small ship avoids the towns without a deep port, a big one
alone doesn't).

## The trade routes, part 3: the viewer's windows and the route files (2026-11-11)

The viewer's route page, towns' list and wares window (`src/p3data/trade_route_window.cpp`, `src/app/main.cpp`) queue
the operations 0x68..0x6D of part 1, already checked: their rules (which operation each button sends, with which
bytes) were read from the game's windows (0x48B3E0, 0x492CA0, 0x492EE0, 0x405A20, 0x404B50, 0x406D50, 0x407CA0;
`re/emu/sesion25/trade_routes_notes.md`) and are tested by ctest `trade_route_window`, not run in the emulator.

The route files are engine (`trade_routes.cpp`): 0x4D5C50 writes the route of a stop (from its first, each stop's
+0x0 at 0, compressed with the savegames' LZ), 0x4D5EE0 reads one (whole stops, linked 0 → 1 → … → 0), and 0x5492D0,
at the end of the queue's loop (`run_queued_operations`), applies the stops the page's «Load» left in the queue
object (0x6DF2F0: [+0x930] the stops, [+0x934] the ship): alone, a new route (0x6C, run at once) and the stops copied
into it; in a network game ([+0x0] & 0xC), 0x68, 0x6C, 0x6A, 0x6D and 0x69 queued for what differs, over several
calls (it stops with the queue's count [+0x56] at 0x34; p3vita reads that count as the oracle has it, where nothing
adds to it, while in a network game 0x543F10 adds and the network's thread takes away: for phase 7). The oracle has a
region `AR` (the stops at [+0x930], up to the first whose +0x0 is 0; `SaveGame::loaded_route`)
and the queue object's fields are in `G` (its heap pointer skipped as any pointer). For the files, the scenario makes
a trampoline (`ROUTE_FILE`, 0x03000B80: the page's «Save» then «Load», 0x4D5C50 and 0x4D5EE0 with the stop and the
ship) and answers the file functions under them (CreateDirectory skipped, CFile's Open, Write keeping the bytes,
Close; the archive's read returning them).

| Scenario | What | Saves | Result |
|-|-|-|-|
| `trade_route_files` | 0x5492D0 alone (a ship without a route; the route on, a stop out of the world first, one without a deep port for a big ship; every stop out; the ship out; a convoy with a big ship) and in a network game (the route on and of another length: kept; the same length: towns, actions, wares, a stop out between them; everything the same; the queue full; a ship without a route; a longer route); and the files from each stop of the ship's route, of one stop and of a convoy | 1, 3, 5, 7 | 0x5492D0 11 to 13 calls, the round trip 3 or 4, 0x535760 6 to 8: all equal; 27 of 27 targets in 3 and 5 (1: no convoy; 7: no route of two stops to relink) |

Broken on purpose twice and caught: the 0x6D queued without the fields the 0x6A before it leaves in the operation
(the game reuses one), and a file started at the stop asked instead of the route's first. (The +0x0 written into a
file can't be seen: reading relinks the stops.) A detail seen there: copying a file's stops into the new route writes
their actions, so the first stop's bit 0x4 goes where the file had it. The world 7 days in the 12 saves: 0 different;
write-check as before (save 7's 12 known bytes); ctest; the Vita build. The viewer: a route saved, changed, loaded back
and its file deleted, with touch and the pad (`re/emu/sesion25/shots.sh`).

## The convoys' repair in the shipyard (2026-11-12)

The town tick's shipyard work, 0x508AA0, after the ships it repairs walks the convoys of the town's list [0x820]
(0x508C86..0x508E8B; `fn_508aa0`, `town_tick/facilities.cpp`): each ship gets the work and the state 6; the convoy
leaves the list when every ship is whole or its guide's orders are 1 (then every ship is whole too: a game bug,
fixed behind fix_game_bugs at the user's request: each ship keeps its hull; with it on, `convoy_repair` differs from
the game only in that hull), back to the convoys' list in the state 0, with the ticker line «Repairs completed» for a
human owner. Before, a convoy sent to repair (0x1D) never left the shipyard in p3vita; the list is empty in the 12
saves, which is why the whole world never caught it.

| Scenario | What | Saves | Result |
|-|-|-|-|
| `convoy_repair` | 0x508AA0 called directly with five convoys moved to town 0's repair list: the player's, all whole (the line); with orders 2 (they become 1, no line); an AI's with a ship not whole (stays); the same with orders 1 (leaves); one without ships; again with more work | 1, 3, 5, 7 | 2 calls equal, 9 of 9 targets |

Broken on purpose (the ships not made whole when the convoy leaves) and caught. The world 7 days in the 12 saves:
0 different.

## The player's actions: the letters' buttons (2026-11-12)

The letter window's buttons ([formats/mail.md](formats/mail.md) §4, «The buttons»; notes in
`re/emu/sesion26/letters_actions_notes.md`): which letters have buttons and their labels, and what each queues
(0x4D6C90), in `letter_window.cpp` (ctest `letter_window` for the buttons' rules; the bytes against the game's own
code in the emulator, below), and the operations they queue, in the engine:
- 0x72 (0x53EAC0, `operations.cpp`): the suitor paid; in time, the event 0x17 (0x4E8684, `events_big.cpp`: the
  proposal, the letter 0x22), too late the letter 0x2B.
- 0x8B (0x635B80, `sieges.cpp`; 0x633AF0 queues it): the prince's request, a node of the siege's list [+0x1020]
  (after the head, even when earlier: the head is never compared) and the letter 0x64; 0x8C (0x635CD0): accepted,
  the letter 0x65 and the letter 0x64 without its button.
- 0x77 (0x53EEC0, `operations.cpp`): a townsman's loan released (reputation) or impounded (a ship over 15000 of debt,
  two wares, the rest in money), with the letter 0x83 whose text the operation writes into its buffer (seven new
  text addresses in `game_text_addresses.inc`; texts cache 10).
- 0x60 was done; 0x75 (the offers' letters 0x1E, 0x1F) goes with the offers (0x5F, another merchant's office); 0x74
  with the mission interpreter.

| Scenario | What | Saves | Result |
|-|-|-|-|
| `suitor_answer` | 0x72 in time (home town: 2 days; the farthest; a town past the towns: 8), too late, an entry not a 0x21, one past the mailbox, a merchant past; three events 0x17 (the player as he is, his [+0x1A] the other way round, a merchant past) | 1, 3, 5, 7 | 7 operations and 3 calls of the queue equal, 10 of 10 targets |
| `prince_ops` | 0x8C on an empty list; 0x8B four times (empty, the head alone, earlier than the head, the latest) and with a town past; 0x8C not found (the 0x64 loses its button all the same), found (an entry past), a town past | 1, 3, 5, 7 | 9 operations equal, 12 of 12 targets |
| `impounding` | 0x77 on events 0x01 made here: released; impounded for 10000 with and without an office, for 24000 (a snaikka), for 3 000 000 (a crayer, the wares cut to its room), with other ranks (the first ware in barrels and in loads); a letter 0x79 losing its event; the composer's 0x77; the guards | 1, 3, 5, 7 | 12 operations equal (the letter 0x83's text too), 22 of 22 targets |
| `letter_answers` | the game's 0x4D6C90 run directly against the viewer's bytes (`player_ops letter-answer`) for the letters 0x21 (in time, late), 0x22, 0x64, 0x79 (both answers), 0x1E, 0x1F (both), a type below 0x1E and an entry past the mailbox: the same operation and rand() each time; then each runs | 1, 3, 5, 7 | 7 operations equal, 9 of 9 targets |

Broken on purpose and caught: the proposal's [+0xF], the list's order (the node before the head), the letter 0x83's
barrel and load letters. The world 7 days in the 12 saves: 0 different; write-check as before (save 7's 12 known
bytes); ctest; the Vita build. The older scenarios that touch these: `siege_ops`, `operation_guards`, `letter_ops`,
`debt_mail_branches`, `mail_branches`, `shipyard_repair`, all equal. In the viewer (`re/emu/sesion26/shots.sh` with
`--debug-state letters`): the buttons on the letter's parchment (X the first, Triangle the second, touch), gone once
pressed until another letter is shown; the impounding's letter arriving with its wares, the proposal's wedding, the
prince's meeting; in Spanish and English.

## The player's actions: the church and the bath house (2026-11-12)

The church's operations in `town_tick/core.cpp` (next to its daily tick 0x4FE877): 0x32 a donation (0x4FE2D0: the
church's [+0x0] up to 12000 · (factor + 1), then one less), 0x31 for its extension (0x4FE420: up to its cost; not at
the last level, with the money gathered or within 100 days of the last), 0x30 feeding the poor (0x4FE557: five wares
from the merchant's office, then his ships in the town, whole barrels or loads; reputation by their worth, 0x52E1D0,
with a kind of 10 or more, the town's bit 0x800000 with 50), all with 0x4F8AF0 (a donation's reputation). The bath
house's in `operations.cpp`: 0x39 (the merchant's [+0x4], his last bath's tick), 0x42 and 0x43 (a bribe that works or
fails: 0x4F8E30, 0x4F8E90, the town's councillor slots [0x6DC..0x6DF]). Their windows' rules in `building_windows.cpp`
(ctest `building_windows`): how well the poor are fed (0x4FE360), the extension's state (0x4FE390), the feeding
window's kind (0x5CAF71), the bath's reaction by the days since the last (0x5B1FC5) and the councillor's price
(0x529E20, rolling `rand()`), which decides between 0x42 and 0x43.

| Scenario | What | Saves | Result |
|-|-|-|-|
| `church_ops` | 0x32 as it is, past the cap, short of money, a town past; 0x31 at the levels 0, 1, 2, cut at the cost, short of money, within 100 days, the money gathered, the last level, a town past; 0x30 all from the office (kind 50), part from it in odd units and the rest from a ship (kind 10), a kind below 10, without an office (a ship elsewhere skipped), a merchant past, a town past | 1, 3, 5, 7 | 19 operations equal, 25 of 25 targets |
| `bath_ops` | 0x39 for the player and a merchant past; 0x42 on another's slot, on his own, past the gain's cap, a town and a merchant past; 0x43 on his slot, a free one, another's, a slot past 3, a town past | 1, 3, 5, 7 | 12 operations equal, 11 of 11 targets |
| `building_windows` | 0x4FE360 by the church's [+0x0]; 0x4FE390 at each level, gathered, within and past 100 days; 0x529E20 at each rank 0..7 and 9, on a free and a held slot, a merchant past, a slot past (with its `rand()`) | 1, 3, 5, 7 | 29 calls equal, 20 of 20 targets |

Broken on purpose (the church's cap without its − 1) and caught. Three game bugs noted in the roadmap: 0x42 never
limits the councillors and 0x43 gives the slot to the merchant 1 (both left as the original, the user's decision); the
feeding window prices wine as salt (fixed behind fix_game_bugs, ctest `game_fixes`). The world 7
days in the 12 saves: 0 different; write-check as before; ctest; the Vita build. In the viewer
(`re/emu/sesion26/shots.sh`, save 1, Lübeck: the church at cell 57:79, touched at 340:170; the bath house at 68:84):
the church's three pages and the bath house's two, with the game's bath reactions.

## The player's actions: the auctions and the guild (2026-11-12)

The guild's window (*0x6E5558, its update 0x5BFD60; `guild_window.hpp`) and the auctions' operations: 0x33 (a bid,
0x53A010), 0x34 (be told of an auction, 0x53A0B0), 0x35 (an automatic bid, 0x53A170, with 0x4D9000) and its event 0x2D
(0x4E2BC4), 0x36 (auction a ship, 0x4DA510: as 0x4DAB00 does the buildings, but the end day unsigned). Scenario
`auction_ops` of `retouch_unchecked.py` (saves 1, 3, 5, 7): 31 operations through the executor, the queue called once
for the events 0x2D, and the window's own functions: 0x4DA1A0 (the auctions to come, copied from the heap into the
scratch globals by the copier AUCTION_LIST, probe kAuctionList), 0x4DA480 (whether the player is told) and 0x504AC0's
mode 6 (WINDOW_SHIPS): all equal, 66 targets hit; the event 0x2D's «3 ticks» broken on purpose and caught. ctest
`guild_window`. The viewer: the guild (.let 0x07) with the pages joining, the auctions (tell me; register a ship) and
the town's auction (the bid), shots in `re/emu/sesion27/shots/` (debug state `auctions`). The town's [+0x2C8] & 0xC0 is
«the town has a guild» (the 16 towns with a guild building).

## The player's actions: the office, the arsenal, the tavern's trader, two ships (2026-11-12)

The office's windows (`office_window.hpp`): 0x5A (a business's share of jobs, 0x536200), 0x5B (the administrator's
order, 0x53D5C0), 0x5E (hire or dismiss him, 0x53D990), 0x62 (a house class's rent, 0x536331), 0x63 (the guards,
0x53639B), 0x66 (a ware's stock kept from the trade routes, 0x53644B), all in `operations.cpp`: scenario
`office_admin_ops` (saves 3, 5, 7; in 1 no office has two businesses): 31 operations, all equal, all targets; the
0xFFFC mask of 0x5B broken and caught. The arsenal: 0x50 (hand weapons with a ship, its convoy or the office,
0x53BC90) and 0x56 (artillery with the office, 0x53CAF0), scenario `arsenal_ops`; the tavern's trader: 0x4D
(0x53B5E0), scenario `tavern_trader` (both saves 1, 3, 5, 7, all equal, all targets). Two ships: 0x0E (a sailing
ship's target, 0x538800), 0x0F (swap captains, 0x5358F3), 0x10 (sailors, 0x538930), 0x11 (hand weapons, 0x5389C0) in
`ship_operations.cpp`, scenario `ship_pair_ops` (1, 3, 5, 7: all equal, all targets; 0x11's unsigned room broken and
caught). ctest `office_window`. The viewer: the office opens its window (the warehouse with «Trade» and the guards,
the administrator with his orders) and the player's own business and house windows have the workers' share and the
rent. A game bug, fixed behind `fix_game_bugs()` at the user's request: 0x4D's town stock goes down by what didn't
fit into the ship instead of what was sold (`tavern_trader` with `re/emu/sesion27/uc_fix.sh`: only the town's stock
differs, in the cases with a ship; without the fix all equal). The others the window prevents: 0x50 paying the whole
count per ship, 0x56 without the office's check, 0x33 and 0x11 comparing without sign. (0x4D paying the seller below
the towns' count is right: the merchants 0..towns − 1 are the towns'.)

## The player's actions: the offers between merchants and the sea map's route by points (2026-11-12)

The offers (`town_tick/offers.cpp`): 0x5F (a new offer, 0x53DA30 → 0x5338A0), 0x75 (its answer, 0x53ECB0) and the
event 0x13 (0x4E7A14), with the offers' list *0x6DE584 as the region OF (the nodes from the head, their pointer to
the next as 0; `SaveGame::offers`) and the letters 0x1E and 0x1F connected (MAIL_CALLS 0x533C9B, 0x533CB5). Scenario
`offer_ops` (saves 1, 3, 5, 7): money, a ship, wares in escrow, the answers and the events: all equal, all targets.
The window (another merchant's office, .let 0x2D, *0x6E5550; `offer_window.cpp`, ctest `offer_window`): its rules are
inside the window's update (0x5BDAFA), not functions of their own, so they are checked by the ctest and in the viewer
(the rival kontor of a town: the merchants' list, money, wares and a ship offered; shots f1, f4, f8, f9 in
`re/emu/sesion27/shots/`; the step `place:0x2D` of the viewer's script centres the camera on it). The letters' text
(0x480868 with 0x533F20), seen in the viewer (shot f7), was compared with the game's composer afterwards: below,
«the offers' letters against the game's composer» (`letters-check.sh` with `P3_OFFERS=1`).

The fix of the offers' amount (2026-11-12, at the user's word; `fn_53da30` and `offer_window.cpp` behind
fix_game_bugs: the node keeps the whole barrels or loads that can be held back, `holdable_units`, and the window
offers no more): `re/emu/sesion27/uc_fix.sh offer_ops:1,3` differs from the game only in the amount of the two offers
of wares that asked for more than A had (save 1: 7 loads of grain asked, 5 held back; and 1 asked in a town without
anything of his, 0; save 3: 19 and 18); off, all equal as before. The window's end with the fix: ctest `offer_window`.

The route by points (`town_tick/ship_operations.cpp` `fn_538de0`, 0x538DE0) with the multi-point route of 0x445010
(`NavData::route_through`, `Sailing::follow_points`): the owner's buffer [+0xEC] as the region MR (u16 merchant, u16
its size, u16 the u16s used and the points from the u16 4 on; the merchant's [+0xEC] itself a pointer, not compared).
Scenario `route_points_ops` (saves 1, 3, 5, 7): the points started, added, changed, one too far, more than 30 (the
buffer doubled); sailing from port with a town among the points, while leaving a port, at sea with three points or
more (stretches straight and through the navigation's points, a turn back, repeated points), to land (no route) and
from land; and the checks: 78 calls equal in each save, 23 targets hit (22 in save 5); the doubled size broken on
purpose and caught in MR. The corner cut 0x446F20's last argument is 1 in this route: A isn't added again (the
two-point route passes 0) — the first run had a point more at each turn back. The viewer: on the sea map a tap on the
sea (or on a town once a route is started) adds a point, X or the «Sail» button sails along them, Circle or «Clear»
clears them (`re/emu/sesion27/shots/` r5, r7, r8).

## The player's actions: the weaponsmith, two ships, a ship's target, the administrator's stock (2026-11-12)

The rest of the task's group 3 in the viewer (notes and scripts in `re/emu/sesion28/`):
- **The town's weaponsmith** (.let 0x08, «8bitkomplettstadtschmiede», building type 0x03; its window *0x6E55A8, update
  0x5ECFA0, pages set by 0x5EBD70, drawn by 0x5EC590 and 0x5ECAB0; `smithy_window.cpp`, ctest `smithy_window`). What
  the earlier notes called «the arsenal's window» is the weaponsmith's: the armoury (.let 0x0B, *0x6E552C) is the
  militia's (0x40, 0x41). Page 0 the artillery (7 rows: the six pieces and the cutlasses [+0x2BC]; buy 0x56 at
  0x5285B0's price, sell at half of it), page 1 the hand weapons (buy one into the office, 0x50, at a price inline in
  the window: ((tick >> 8) + town) · 3 % 5 − trunc(0x673A68[k] · −9.25)); the «Priority» checks (the town's mayor
  only) queue the new **0x57** (0x536186, inline in the executor: the town's [+0x6D0], the hand weapon its weaponsmith
  makes first). Scenario `smithy_window` (saves 1, 3, 5, 7): 0x5285B0 26 direct calls (the kinds 0..7 at three days
  of the year and in the first and last towns), 0x52E030 16 (on a town and an office: none, a part, whole, negative,
  the cutlasses) and 0x57 9 (each weapon, none, the wares beside, a town past): all equal, 8 of 8 targets; the price's
  `% 5` and 0x57's range broken on purpose and caught. The pieces' names are the weaponsmith's words (0x6A2B38..0x6A2B54),
  now also in the market's mode 5 (before: «Pieza N»).
- **Two ships in one place** (the window 0x40EEB0, update 0x40F210; `ship_pair_window.cpp`, ctest `ship_pair_window`):
  which of its six buttons are on (a guide of a convoy without its [+0x14] bit 1 gives neither captain nor sailors;
  sailors by 0x5185C0 and 0x5184F0 of the taker, asked of a copy of the ship: `fn_5184f0_on`; hand weapons with ten
  units of room) and the bytes of 0x0F, 0x10, 0x11. Its rules are inline in the window: checked by the ctest; the
  engine's operations by `ship_pair_ops` as before. The viewer opens it from the ship menu's crew page («Otro barco»).
- **A ship's target at sea** (the sea map's right button, 0x44FB40): only the chosen ship's [+0x50] and [+0x52] can be
  taken, each hit and checked as its convoy's guide (sailing with the chosen ship a pirate, fleeing, or a pirate), the
  operation naming the ship itself: 0x0E {chosen, it} (`sea_targets`, ctest `ship_pair_window`). In the viewer a tap on
  such a ship; not seen in the viewer yet (a pirate near the player's ship before the attack is hard to set up).
- **The administrator's stock to keep** (the control beside each order of 0x5DCDB0: in barrels or loads, one by one;
  each change sends 0x5B with the order's price and kind as they are): the office's third page in the viewer.
- **The offers' letters against the game's composer**: `scripts/letters-check.sh` with `P3_OFFERS=1` makes the same
  five offers on both sides first (`p3save … letters EXE offers`, `letter_oracle.py --offers`: from the docked list,
  the player's first ship and a merchant past the towns' own; money, wares and the ship to him, money and wares from
  him), so that the player's chain has three memos 0x1E and two offers 0x1F: saves 1, 3, 5, 7, English and Spanish,
  all equal (`re/emu/sesion28/letters_offers.sh`).

## The player's actions: the tavern, the land transport, the town hall's deliveries (2026-11-13)

The engine half of the task's group 4 (notes in `re/emu/sesion29/`). Each operation is queued by its scenario through
the executor 0x535760; those that make an event also run the queue (0x4D85C0) at its deadline. The scenarios (saves 1,
3, 5, 7) all equal, all targets, a detail broken on purpose in each and caught; `world.sh 7` still 0 different with
the three new event handlers in the dispatch:
- **0x52** (0x53C2C0, `operations.cpp` `fn_53c2c0`): the people in a town's tavern, taken by a merchant who talks to
  them (0xFF free) and left (a merchant past the merchants). Kinds 1 and 5 the town's [+0x83E] and [+0x83F] (left only
  when not 0), 6 and 7 [+0x83D] and [+0x83C] (left always), 3 and 8 a captain (the draw's low 16 bits; his [+0xF]),
  10 all of the merchant's places and the town's captain list [+0x82E], 9 nothing (its letters 0x71 write the mission
  scripts' variables: the mission interpreter's). 6, 7 and 8 may give a commission (the event 0x05 at
  (tick + 0x200) | 0x80) when the draw's low 10 bits are below 0x66 and the town's last one ([+0x9EC], [+0x9F4],
  [+0x9F0]) is older than tick + 0x200; 6 never for the Alderman, the mayor or a town with [+0x2C8] & 0xE10.
  Scenario `tavern_people` (37 targets).
- **0x53** (0x53C840) and its **event 0x10** (0x4E63E4), `town_tick/tavern.cpp`: the traveller on a ship ([+0x157]),
  letters 0x17 and 0x18. Scenario `traveller` (19 targets).
- **0x4F** (0x53BA40) and its **event 0x0F** (0x4E5664), `tavern.cpp`: the burglar hired against another merchant with
  an office there (fame +256 twice; the event in max(3, draw & 7) days). The event: n is 0x19A without an office, else
  (draw & 0x3FF) · (g − 1) / (guards + g) with g from the office's capacity (an AI's guards at least 2); up to 0x66
  caught (a commission, the event 0x05 with [+0x10] 3, and the letter 0x74 to the victim), up to 0x19A failed (0x16
  to the burglar's master), else the burglary: money, min(8, (n & 7) + 3) % of the victim's and at most 50000, half
  to the master; wares from the office drawn by the generator 0x46C350 seeded with the tick; letters 0x20 and 0x15.
  Scenario `burglar` (26 targets).
- **0x3A** (0x53A2C0) and its **event 0x0C** (0x4E38B4), `town_tick/land_transport.cpp`: the land transport (a cart
  convoy; the operation makes the event at the tick, even with nothing to carry, and runs the queue at once). Eight
  states: leaving the office, a day's wait, the road (the 7 roads of 0x672BF8, 16 ticks without one), an ambush taking
  the loss the window decided (the operation's [+0xC]), back from a besieged town (letter 0x67) or lost (0x69), unloading into the office with the
  average price, the letter 0x66 and the ticker line 0x29. Scenario `land_transport` (32 targets). The office short
  of the amount reproduces a game bug (`docs/roadmap.md`).
- **0x51** (0x53C050, `town_tick/town_hall.cpp`): the wares delivered for a town hall order taken (its event 0x11,
  made by 0x3D: group 5), from the merchant's ships in the town and then his office. Scenario `order_delivery` (19
  targets).
- **0x45** (0x535FA4, inline in the executor; `town_hall.cpp`): standing for mayor ([+0x118]; an AI merchant's always
  1), and **0x4A** (0x53B1F0, `events_rare.cpp`): the developers' tools of the Hanse tasks window on an event 0x30
  (the decision 6 drops it, with the leader's reputation; else the meeting's event 0x21 and the letter 0x78, its
  composing shared with the event 0x30). Scenario `hanse_dev_candidacy` (19 targets).
- **0xBF** (0x5436D0, `operations.cpp`): another player's ship groups (the network game; at most 7 ships, the others'
  filtered out). Their lists are `SaveGame::opaque.merchant_lists` (the region ML of `tick_probe`, whose pointers
  [+0x624..0x64B] are now pointer fields). Scenario `ship_groups` (9 targets); adding to a list with the flag is a
  game bug that reads past the list, left out.
- The 13 letter calls of these handlers are in `MAIL_CALLS` (132 of 154).
- The land transport's game bug (the office short of the amount: the convoy carries the count divided again by
  2000) is fixed behind fix_game_bugs at the user's word: `re/emu/sesion27/uc_fix.sh land_transport:1` differs from
  the game in one call only, the convoy's amount (3 loads instead of 0).

## The player's actions: the tavern's people, its trader, weapons dealer, traveller, burglar, pirate and informer (2026-11-13)

The viewer's half of group 4 (`tavern_window.cpp`, notes in `re/emu/sesion29/group4_notes.md`). Scenario
`tavern_window` (saves 1, 3, 5, 7; 69 targets, all equal; the trader's last-ship quirk broken on purpose and caught):
- Who is there (direct calls, thiscall on the town, al): 0x526880 the client of an order the player took, 0x5265E0
  the trader, 0x5261A0 the traveller, 0x526280 the weapons dealer, 0x526120 the burglar; with the places
  [+0x83C..0x83F] free, the player's, another's, past, the order places, the stocks around the trader's 40000 (a ware
  out of his mask too), the siege, [+0x874] and the hand weapons, the town's first office alone.
- The trader's offer (0x526650, through the copier TAVERN_OFFER: its 16 bytes into the scratch globals, the heap's byte
  [+0xF] at 0): no surplus, barrels and loads, the larger, a seller's ship in the middle of the docked list (its owner
  from another home town with [+0x8] & 4, the most its [+0x10]) and the last one (the game looks at the next ship's
  index: the town's own merchant and 30000), a tiny most (one at least), the seller without the flag.
- The trader's ships (0x5D7DE0, through TAVERN_SHIPS on a window of the oracle's): the units around a ship's room, a
  ship out of anchor or in another town, a convoy by its guide with a member of the player's (the room of both) or
  another's, not its guide.
- The weapons dealer's prices (0x526470: 40 calls with the town's units 0, 9, 10, 1234 and 5000, 499, 25, 100000, its
  people 300, 499, 500, 7000, the steps 0..3 and 7, the place's counts 0, 3, 70, −2) and 0x504AC0's kinds 4 (the
  traveller's small ships), 5 (the pirate's) and 8 (the dealer's; in a convoy the game looks at the guide's weapons
  and room for each member) with a captain or none, a quarter of the hull, the states, the mark, 11 swords, the types.
- The burglar's victims (0x531470 on the world, through the copier TAVERN_VICTIMS: the town's offices' owners
  without [+0x8] & 4, not the player, with their offices' [+0x2D4] + [+0x2D2]): 6 calls (as they are, an owner with
  the flag 4 and without it, the player's office, an owner past).
- The informer's news (0x526B40 on the town, through the copier TAVERN_INFORMER: the operation the window keeps, its
  [+0x14] and [+0x16], and the rumour's text, whose FNV-1a and length a hook puts where the CString was): no informer,
  as it is, the region's towns' changes known late (the player's lag table at 5), each change alone in the region's
  first town (the siege, the epidemic, the famine, the blockade, a ware short, the two plenties, the history's entry
  the player sees adjusted), the scarcest and the plentiful wares, the pirates seen (their [+0x16] cleared for the
  fallback's facts), the treasure map's piece (the operation 0x55 of the mission interpreter, the icons kept); the
  texts by the player's own exe (the Spanish one composes in another order: read in its code, `texts.spanish()`).
  Two real differences found on the way (the map piece's [+0x14], the scarce ware's field [+0x4F0]). The operation
  **0x4C** (0x53B4D0, `town_tick/tavern.cpp`) through the executor: the price paid, the region's towns known
  (0x535400), the informer gone. With the adjustment, the epidemic and the famine get their own texts (the game tells
  them as a siege) and the towns' names come by number (`tick_probe --fix-game-bugs`).
- The window's own rules (the trader's arrows and two presses, 0x52, 0x4D, the units) by the ctest `tavern_window`;
  the viewer seen in shots (`re/emu/sesion29/shots`: the trader, the dealer buying and selling a sword, the traveller
  boarding with his letter 0x17, the burglar, the pirate, the informer).

## The player's actions: the land trade's window (2026-11-13)

The barn's window (.let 0x33, building 0x27 «landhandel», the window *0x6E55A0; `land_trade_window.cpp`). Scenario
`land_trade_window` (saves 1, 3, 5, 7; 28 targets, all equal; the sort's index and the loss's index broken on purpose
and caught):
- The road's other end 0x525630 (each town with and without [+0x76C] & 0x8000: 48 calls), its days 0x533490 (each
  road both ways and a pair without one) and the side menu's check 0x5336B0 (the partner through a scratch byte: each
  town as it is; a town that can trade without its barn, without its partner's, besieged, its partner besieged, a
  partner given). In save 1 only Lübeck and Hamburg can trade: the other roads' barns aren't built yet.
- The send 0x5EB3C0 on a window of the oracle's whose fields [+0x2DA4..+0x2E2F] are the scratch globals (41 sends:
  the escort at the danger, below it by 1 and 2, nothing loaded, loads of barrels and loads, small ones that cut the
  loss, a cost above the danger's that wraps the loss, all the wares): the ambush's draw (rand() & 3), the loss spread
  over the wares sorted by value with the game's indices, and the 0x3A operations queued (the oracle notes them; the
  probe queues its own).
- The pages' rules the oracle can't call (their update runs the buttons: 0x5EAAE0, 0x5EB010) by the ctest
  `land_trade_window`: the step, the office's stock, the carts' room, the slots, the value, the danger and the cost.
- Found on the way: 0x5336B0 never checks the partner's barn (it looks in the town's own list twice: a game bug, the
  game says 0 without Hamburg's barn). Fixed behind fix_game_bugs at the user's word: `re/emu/sesion27/uc_fix.sh
  land_trade_window:1` differs from the game in two calls only (2 instead of 0: without the partner's barn, and with a
  partner given that has none).

## The player's actions: the town hall, the militia and the sieges in the engine (2026-11-13)

The engine half of the task's group 5 (notes in `re/emu/sesion30/group5_notes.md`). Each operation through the
executor 0x535760 (the events 0x11 through the queue 0x4D85C0 at their ticks); saves 1, 3, 5, 7, all equal, a detail
broken on purpose in each and caught; `world.sh 7` still 0 different:
- **0x40**, **0x41** (`simulation.cpp`): the militia's dismissal and recruit (0x51D410, 0x51D4C0, checked before).
  Scenario `militia_ops` (4 targets).
- **0x3D** and its **event 0x11** (`town_tick/town_hall.cpp`): an order taken (the town's free place, the event at the
  deadline, the letter 0x1A, the world's orders cleared) and, at its deadline, the merchant judged (the letters 0x5B
  and 0x5A, his standing [+0x22] by what he delivered) with the town's barrel or load a day after. Scenario
  `town_orders` (26 targets). The cases have to tell 61 and 60 apart (7 of 8 delivered: 53 and 52); days of the queue
  in the emulator can meet an event too slow to run, so the scenario's events stay a few ticks apart.
- **0x44** (`town_hall.cpp`): the town's guard ship (the state 8; the old one back to 3). Scenario `guard_ship` (9).
- **0x47** and **0x49** (`town_hall.cpp`, with 0x4DA060): the treasury's money both ways; a human merchant's vote in
  the council's event 0x2E of the day. Scenario `treasury_council` (17).
- **0x3E** (`town_hall.cpp`) with **0x635040** (`sieges.cpp`): the home town's move (the letter 0x0E, the mayor's
  place, the siege objects' first and last human at home, the Alderman's town). Scenario `home_move` (15).
- **0x88**, **0x89**, **0x8A**, **0x8D**, **0x8F**, **0x90** (`sieges.cpp`): on a siege made by 0x8E: the treasury pays
  (0x6348E0), wares sold to the town (0x635990, paying only the last batch: a game bug, fixed behind fix_game_bugs
  at the user's word; with it `re/emu/sesion27/uc_fix.sh siege_window:3` differs in the three sales' money only),
  deliveries promised
  (0x6356D0), the prince's request delivered (0x635DE0 on nodes made by 0x8B), the extra tax (0x540240: the news 0x38,
  0x37 and a debt to a human), the besiegers paid off and the army's orders (0x634660, 0x6347B0, 0x634820). Scenario
  `siege_window` (42 targets over the saves).
- The 7 letter calls in `MAIL_CALLS` (139 of 154). Reading the objdump keep its `ds:` (`mov eax,ds:0x6df270` loads
  the siege objects' pointer; stripping it confuses a load with an address).

## The missions' base: the list, the start 0xC0, the scripts loaded and saved (2026-11-19)

[formats/missions.md](formats/missions.md); scripts in `re/emu/sesion45/` (README).

- **Before**, the oracle skipped 0x511270 at a load: the scripts (events 0x1B, 49 to 75 in each of the 12 saves) got no
  program and the interpreter dropped them, as p3vita did; the comparisons agreed, but the game runs them. Now
  `TownOracle(missions=True)` (`town_oracle.py --misiones`, `retouch_unchecked.py --misiones` or a `Scenario(...,
  missions=True)`) runs 0x511270 and 0x511690 with the game's ini (the INI_STRING hook, kept for the whole run) and
  files (Archiver.dll through `_import`). Without it (the default until the interpreter is whole) the regions say so
  (MF 0) and tick_probe detaches p3vita's programs after its own load (`detach_mission_programs`).
- New regions: **MS** (u8 the list exists; each entry u16 number, u16 count, u32 its program's size: the heap's
  requested bytes), **MV** (each event 0x1B: u16 event, u32 its program's size, u8 variables or not, u16 their count
  and the u32), **MF** (the oracle's missions on). The events' [+0x8] and [+0xC] of the kind 0x1B stay out of E.
- The loads (`re/emu/sesion45/loadcheck.sh [--misiones] SAVES`): 0 differences in the 12 saves with and without the
  missions; the list's count broken on purpose: 66 differences in MS.
- The start, `retouch_unchecked.py mission_start` (0xC0 in the modes 3, 0, 1, 4 and 5 with the campaigns 0, 3 and 9, and
  6; 0, 2 and 5 competitors; an AI merchant with the bit 0x8000): saves 1, 3, 5, 7, 8 calls equal each, 18 of 18
  targets. The scripts already in the queue are put out of the way first: 0xC0 frees the old list's programs, and
  they would point into freed memory (the game reads it; a new game has none). 0x532420's merchant 0 (the game's bug)
  changed to the merchant it means: caught (M[0] and M[28] in save 3).
- The new game to its end (`re/emu/sesion24/ngc.sh player`): `newgame_oracle.py` with the missions and 0xC0 in the
  oracle's OPERATIONS: 0 differences (233 pointers: the programs' and variables' of the new scripts);
  `re/emu/sesion45/ngprobe.sh`, its 81 operations one by one (0xC0 among them): equal.
- The saves written (`scripts/write-check.sh`): `write_oracle.py` loads with the missions (`--no-missions` without);
  0 differences in the 12 saves. With the oracle's heap changed by them, the 3 bytes the game writes without setting
  in each entry of the battles' table (0x611950) came out other than 0xCD in save 7: `compare_written.py` counts them
  apart now (the same walk as `savegame_write.cpp` `battle_padding`). `scripts/write-reload.sh`: 0 differences.
- ctest `missions` (the list's rules, the start's sections, the waits, 0x532420).

## The mission interpreter's instructions (2026-11-20)

All the 138 handlers (`mission_script.cpp`; `re/emu/sesion47/README.md`, `re/emu/sesion48/README.md`).
- The oracle with the missions (`--misiones`): 0xF7's three calls of 0x4D6530 let through (`MAIL_CALLS`); 0xF7's
  ticker line to the player jumps over the messages window (0x4EDF27 → 0x4EDF31, `EVENT_JUMPS`: 0x47D1F0 on 0x6CC960,
  the interface's); a new region **MP** (each event 0x1B whose program no entry of the list has: u16 event, u32 size,
  the bytes; empty but in a scenario's own scripts), which tick_probe gives the script. tick_probe ignores a freed
  event's [+0x8] when it looks like a pointer (the game keeps an ended script's program there), marks the calls that
  met an instruction not rewritten, and copies the towns' guilds' and taverns' names from the archive.
- The saves: `re/emu/sesion47/opcount.sh` (the opcodes the game runs: 45 in 60 days, all rewritten);
  `re/emu/sesion48/worldmd.sh` (worldm.sh's calls in chunks of days): the whole world 30 days with the missions, call
  by call, 0 differences in the 12 saves; the events and operations 60 days, 0 but a battles' difference in save 4 at
  tick 126953125 that is there without the missions too (a game bug's unset stack byte: «A collision's unset side»,
  below); 7 days continuously from the load: 0.
- The branches the saves don't reach: `retouch_unchecked.py mission_branches` (scripts of their own, `p2m` and
  `mission_script`, each ending in a wait so that its variables stay and are compared; a second human merchant; the
  world's matrix retouched for the wandering pass): 0x07, 0x26 with every human (two merchants' ships in save 7) and
  with none found, 0x27 (a ship at sea), 0x29's wandering pass, 0x40's modes either side of the hull, 0x44 with
  several offices, 0x4F's four modes, 0xF7's copy to each human, b1 5, the ticker line to the player and a letter with
  every «%» code: saves 3, 5, 7, 256 calls equal each, 21 of 21 targets. Found and fixed: «%k» wrote its last piece
  twice and «%K» (the tavern) was empty in tick_probe; «%8» and «%9» read past the 16 words of 0x6C3040 (the game
  crashes; none of its letters uses them). Broken on purpose (0x533210's turn modulo 2, 0xF7's record [+0xA] + 2):
  caught.
- The free game's handlers on money, ships and letters, `retouch_unchecked.py mission_ships_money` (0xF8; 0xF9, 0xE9
  and 0xE7 queueing the operation 0x82; 0xE8's ticker line; 0xF1's extra loads in and out, with and without room;
  0xF2; 0xF3; 0xF4's cargo in, out, all out and past the room; 0xF6's letters 0x45 and 0x46, whose call of 0x4D6530,
  0x4EDFED, the oracle lets through now): saves 1, 3, 5, 7, 256 calls equal each, 19 of 19 targets. Broken on purpose
  (0xF8's accounts, 0x518640's sum with the new loads): caught once the loads went in twice in a script without
  taking more out than there are (that recalculates the hold).
- The ships', `retouch_unchecked.py mission_ships_state` (0x3A up, and down on a free ship put in the waiting list
  [+0xE6] with a hold of 1: back to the free list; 0x3B; 0x28; 0x2A in its town, another, past the count; 0x42 with a
  hull that rounds to 0; 0x51 on a pirate alone at sea; 0x6E with and without the town's bit 1 for the big ships):
  saves 3, 5, 7, 256 calls equal each, 13 of 13 targets (save 1: 12, one small ship). Broken on purpose (0x42's
  rounding, 0x50DF70's move to the free list): caught.
- `retouch_unchecked.py mission_misc` (0x22; 0x1F with the player's ship moved next to a treasure spot, a far spot,
  the mission 308's wider circle (`mission_script(..., mission=)`); 0x2C with −1, a captain sailing as a pirate, wrong
  check bytes and a letter 0x54 made from one of the player's; 0x41 docked, in a convoy, in another state; 0x46; 0x47
  and 0x48 on the player's home office; 0x49): saves 3, 5, 7, 256 calls equal each, 16 of 16 targets (save 1: no
  letter to make a 0x54). Broken on purpose (0x2C's 2, 0x46's [+0x10]): caught.
- `retouch_unchecked.py mission_last` (0x4C and 0xEE in, out, all out, without an office; 0x4D; 0x4E; 0x50 on two
  letters made 0x72, by each bit and at the first one's date and a day later; 0x54; 0x61 held at both ends, in two
  scripts; 0x69; 0x6A; 0x6C; 0x6D; 0x6F with the player's biggest ship): saves 3, 5, 7, 256 calls equal each, 26 of
  26 targets. Broken on purpose (0x531260's day, 0x61's top): caught (the date in save 7, whose letter isn't of the
  1st).
- The network game's, `retouch_unchecked.py mission_network` (a second human merchant; 0x08 as a game of one
  player, then with the settings' [+0xC] 2 from the second tick (the scenario's `after`); 0x2E; 0x36's modes; 0x3E;
  0x56; 0x57 and 0x5A; 0x58 and 0x59; 0xEB): saves 3, 5, 7, 256 calls equal each, 16 of 16 targets (save 7: 15,
  0x36's picks all the first). Broken on purpose (0x2E's factor, 0x36's mix): caught.
- The campaigns', `retouch_unchecked.py mission_campaign_a` (the reading ones: a merchant's, his ships', a town's,
  0x5B, 0x65, 0x66, 0x5C on two chronicle letters made 0x3A and 0x39, 0x5E, 0x31 held at both ends, 0x70 in a convoy;
  saves 3, 5, 7: 21 of 21 targets) and `mission_campaign_b` (0x5D, 0x5F with and without an office (made), 0x63, 0x64,
  0x67, the fires 0xE5 and 0xED (0x525B90), the plague 0xEC, 0xFB (its event 9 at a town past the count: it goes at
  its first tick); saves 5, 7: 12 of 12; save 3's home office has no business): 256 calls equal each. 0x63's
  operands first read the wrong way (b the type, d the town): caught by the scenario. Broken on purpose (0x525B90's
  modulo, 0xEC's factor): caught.
- The 19 no file uses, `retouch_unchecked.py mission_unused` (0x02, 0x0F, 0x10, 0x13, 0x14, 0x16, 0x25 after a
  0xF6, 0x71, 0x73 (an AI merchant's [+0x31] made a town), 0x52, 0x55; 0x3C's table renewed, active, put in a free
  pair, emptied; 0x32 with and without towns left out; 0x4A after a tavern's mission letter (0xF7 with b1 5) and 0x68's
  letters 0x22 (the player's class-2 letters kept: else not received, and not compared); 0x74; 0xE4; 0xEA; 0xF5, whose
  message window the oracle jumps over (0x4EE042 → 0x4EE085); 0x68's letter let through, `MAIL_CALLS` 0x4F2A67):
  saves 5, 7, 256 calls equal each, 24 of 24 targets (save 3: 23). Broken on purpose (0x3C's renewal, 0x68's
  [+0xA]): caught, the second once 0xF7 had its own answers' variable (it overwrote 0x68's y).
- The operation 0x82 (0x53FB00, `missions_detail::fn_53fb00`; now in the oracle's OPERATIONS),
  `retouch_unchecked.py mission_attack` (0xF9 on ships at sea of the kinds 0, 1, 2 and on a docked one, 0xE9 with a
  town; the executor 0x535760 recorded): saves 3, 5, 7, the events and the executor's calls equal, 5 of 5 targets.
  Broken on purpose (the captain's key, the pirate's [+0x136]): caught. world.sh 7 days: 0.
- The event 0x09 (0x4E2824, `events_towns_detail::fn_4e2824`: a harvest's letters, made by 0xFB; the oracle lets its
  letters through, `MAIL_CALLS` 0x4E2941, 0x4E299D, 0x4E2A9E, 0x4E2B04), `retouch_unchecked.py harvest_event`: every
  event 9 moved to the next tick after each tick, so one stage a tick; one made by 0xFB (a bad harvest in the player's
  home town, its stage 2's end inside the days 0x8E..0x109: put off), one good with [+0x12] −1 (a second round turned
  over; its end at 0x8E00), one with [+0x12] 1 in another town (its end past 0x10900), a town past the count, the
  stage 6; the home town's offices producing only honey (the player's) or by turns grain, wine, hemp or none, set again
  after each tick; the player keeps his class-2 letters. Saves 3, 5, 7: 256 calls equal each, 21 of 21 targets (save 5:
  19, three offices in its home town). Broken on purpose (the letter 0x08's [+0xA], the put-off's 15483): caught. The
  mission scenarios, world.sh 7 days and the world 7 days with the missions: 0.
- The player's operations on the mission letters (`missions_detail::fn_53ec30` 0x74, `fn_53ca30` 0x54, `fn_536129`
  0x55, `fn_53edf0` 0x76; the mailbox's 0x4D7340, 0x4D74C0, 0x4D7870 as `remove_letter_44`, `pay_map_letter`,
  `remove_letter_71`), `retouch_unchecked.py mission_letter_ops`: a script of its own sends the player a letter 0x3C
  with two answers, five tavern letters 0x71 and the map's 0x45 and 0x46, the dead 0x4D7140 a letter 0x44; after the
  tick 2 the operations through the executor on each branch (its docstring). Saves 3, 5, 7: the events' and the
  executor's calls equal (36, 31, 55), 31 of 31 targets. Broken on purpose (0x74's record [+0x4], 0x54's variable,
  0x55's bits, 0x76's merchant): caught, each. The mission scenarios and the world 7 days with the missions: 0.
- Since 2026-11-21 the oracle (`town_oracle.py` with `--cpr`; `world.sh` with it) runs the missions by default
  (`--sin-misiones` without them; `re/emu/sesion48/worldmd.sh` MISSIONS=0 and `re/emu/sesion45/loadcheck.sh` without
  `--misiones` pass it): `world.sh` 7 days, 0 differences in the 12 saves.
- The operation 0x52's kinds 9 and 10 (the tavern's side room: the mission letters 0x71; `fn_53c2c0`, 0x4D7900 as
  `find_tavern_letter`), `retouch_unchecked.py tavern_side_room`: two scripts of their own send the player five tavern
  letters for his home town, three of them into entries below the merchants' count (freed for them); kind 9 taken,
  held, left, on an event not 0x1B, past the events, a variable past the count; kind 10 elsewhere, by a merchant past
  the count, by the player (a letter skipped, one let go, one held by an AI, the loop ended by a letter past the
  merchants' count: the game bug). Saves 3, 5, 7: equal, 12 of 12 targets. Broken on purpose (the loop's bound, kind
  9's −1): caught. `tavern_people` (saves 1, 3, 5, 7): equal.

## The campaigns' start (2026-11-21)

`campaigns.cpp` (`after_game_load`, `start_campaign`, `fn_5421e0`, `campaigns_detail::fn_54a480`) and
`events_detail::fn_4d8e70`; the scripts in `re/emu/sesion52/` (README).

- `retouch_unchecked.py campaign_start` (saves 1..7, each the start of its campaign n): after the load, what 0x5476E0
  and 0x4335B0 do in the mode 4 (the marks 0x8001, the mode, three display bytes, the operation 0xA8), then 0x4D64B0,
  0x4D8E70 with 0x1B, the mode 5, the campaign and the speed, 0x511270 with 1 and 0x54A480; then 0x54A480 again with
  the pirates' level retouched to 2 and 0 (a missing pirate made, the others' [+0x15]). tick_probe's new probes:
  0x4D64B0, 0x4D8E70, 0x511270, 0x54A480 (probes_unchecked.cpp). Equal in the 7, 9 of 9 targets; broken on purpose
  (a new pirate's two rand() swapped): caught. The events' region compares a freed event's stale [+0xC] (the
  variables 0x4D8E70 frees) as p3vita's 1, as it did [+0x8].
- The whole start: the game's save written after the scenario (`--write`, without the retouched calls) against
  p3vita's (`p3save CPR missav/<n>.pat campaign OUT.pat OUT.raw`), byte for byte with compare_written.py: 0 different in
  the 7 (`cw.sh`).
- The world with a campaign running: `world.sh` 7 days from each start as the game wrote it (`cworld.sh`): 0 different
  in the 7. It needed p3vita's reader to skip a false separator (an empty mailbox's section: its u32 version | 0xAFFE
  << 16 and its count 0) and the oracle to read 0 where the mission instruction 0x34 reads past the towns
  (`TOWN_RESIDENTS_READ`, 0x4F0A45: the town −1 of 0x65's game bug in the campaign 3; the real game reads memory its
  heap decides, the emulator 0x16CF492; p3vita 0). `world.sh 7` on the 12 saves after both changes: 0.

## A collision's unset side: the battles' difference in save 4 (2026-11-21)

The difference the missions' 60 days found (save 4, tick 126953125: the position and heading +0x8, +0xC, +0x10 of a
sea battle's scene ship, a 0x164-byte block of vtable 0x67B0D4) narrowed with the scripts of `re/emu/sesion53/`
(`tickrec.py`: town_oracle.py's recording of only some ticks; `sidehook.py`): of the operation 0x94, the step
0x606CC0; in it, the first different call is 0x608F70 on the places 2 and 3 (0x608850 and 0x6197F0 only carry it).
There the first 0x60ADBF's segment (from ship 3's centre to the hulls' crossing) meets no side of ship 2's hull and
leaves its side [esp+0x2C] unset: the game reads 0xBF, the low byte of a pointer 0x60BCDA left in that slot (0x60C19E:
its ship's block + 0x27 + the direction it marks), and indexes 0x67AB98 with it; p3vita has 0. The byte follows the
heap's addresses, so not even two runs of the game agree: the oracle now zeroes 0x608F70's 0x44 bytes of locals at its
entry (`ZEROED_FRAMES`), as p3vita takes it (the game bug in the roadmap and `cloud/battles-2.md`).

Checked: days 40..60 of save 4 with the events and operations (without the missions, as it was found): 0; save 4's
whole world 60 days, call by call, with the missions (`worldmd.sh 60 10`): 0; the 12 saves' events and operations 60
days (`FUNCS=4d85c0,535760 worldmd.sh 60 60`): 0; the battle scenarios (`battle_branches`, `chase_battle`,
`battle_rocks`, `battle_question`, `battle_orders`, `battle_end_window`, `battle_balls`, `battle_balls_sound`,
`battle_sounds`, `town_battle_setup`, `town_battle_window`, `town_battle_balls`, `town_battle_orders`): as before;
`world.sh 7`: 0. Without the new entry, the difference comes back (the break on purpose).

## The diet's pirate hunt's list and its final letter 0x3D (2026-11-21)

`town_tick/diet.cpp` (`add_hunt_notice`, `free_hunt_notices`, `fn_4f3ce0`, `fn_4f3af0`, phase 10), the notices' four
places (`battle_end.cpp` fn_50bfd0, `capture.cpp` fn_540520 twice, `convoys_sea.cpp` fn_502110), `SaveGame::hunt_notices`
read and written with the events (savegame.cpp, savegame_write.cpp); the scripts in `re/emu/sesion53/` (README).

- The oracle: a new region **HN**, each event 0x34 from its phase 7 with a list in [+0x8] (u16 event, u16 count, each
  node's kind, merchant and name), which tick_probe loads into `hunt_notices` (the events' [+0x8] p3vita's 1 or 0) and
  compares; the events' [+0x8] of a 0x34 is skipped as a pointer only from its phase 7 (before, its merchants' bytes
  are compared now). The letter's call 0x4F3C99 is let through (`MAIL_CALLS`); its record and buffer are compared as
  the other mission letters' (regions L and LB). Its 16 texts paired with the Spanish exe's (`fn_texts.py`; texts
  cache 51).
- `retouch_unchecked.py hunt_notices` (saves 4 and 5, the others lack an AI convoy of 4 ships at sea or a pirate
  convoy's ship): an AI convoy at sea as the fleet of a new 0x34 in phase 9; 0x502110 with a ship without hull (sunk in
  a storm), 0x50BFD0 with another sunk (the result 2), the operation 0x91 of a pirate taking one of the fleet's ships
  (seized), then of the fleet's guide taking a pirate's ship whose captain is the hunted one (taken, the result 1),
  0x50BFD0 broken up (the result 3): equal, 7 of 7 targets. `hunt_letter` (saves 1, 3, 5, 7): four hunts at their
  phase 10 with the fleet back (an AI merchant made human beside the player): every branch of 0x4F3CE0 (the heading,
  the suffixes, the sentences, a notice of no kind and one past 3, a name past the lists) and the result's four texts,
  the list of one notice of no merchant made when there is none: equal, 10 of 10 targets. Broken on purpose (the
  suffix « (Seized)» for the kind 1; a seized notice as sunk): caught (the letter's size; HN).
- The save written after `hunt_notices` (`ws.sh`: a hunt in phase 10 with 4 notices) and read again: 0 bytes
  different, its reload 0 (saves 4 and 5); the fix of the nodes' names (`fixsave.sh`, p3save --fix-game-bugs): the
  names kept through two writes, without the fix 0 or 0xFFFF as the game.
- `retouch.py dieta` days 1..12 and 36..52 (the hunt's whole run to its letter), saves 1, 3, 5, 7: equal; the other
  scenarios through those places (`diet_branches`, `battle_branches`, `convoy_ship_branches`, `trade_route_release`):
  as before; `world.sh 7`: 0; the 12 saves' events and operations 60 days: 0; the letters' check in both languages.

## The game's end, part 1: the end screen's ranking (2026-11-28)

`game_end.cpp` (`fn_4220d0`, `fn_4220b0`): the ranking the end screen (*0x6CBB30) draws and whose first merchant the
event 0x0E takes as the winner; only reads the save. Checked by `scripts/ranking-check.sh` (with
`tools/oracle/ranking_oracle.py` and `p3save ... ranking`; this session's runner `re/emu/sesion56/rank.sh`): the
game's 0x4220D0 and 0x4220B0 run on an end screen object of 0x350 bytes made by the script, on each save's loaded world,
for each case of `tools/oracle/ranking_cases.txt` (writes to the merchants), with the byte [+0x34C] at 0 and 1 and
0x4220D0's argument at 0 and 1 (the 1 has no caller in the game), and every record of [+0x348] compared field by field
(its pointer [+0x20] checked to be the merchant's; the padding bytes [+0x13], [+0x1E], [+0x1F] left out).

- The cases: the loaded world; debts and small fortunes (the root taken away, the quotients 0 of both signs, the
  extremes of the s32); the titles past 7 (the fame [+0x1B]); nine humans (one with only the bit 15 of [+0x8]: not an
  AI's); the same with four of them in debt (equal points, the first of equals). The saves give rows with offices,
  buildings and employees (2100 of them), and with reputation.
- The 12 saves: equal (290 lines in save 2, 350 in the others). Broken on purpose (the first of equal points as the
  last): caught in saves 1 and 4.
- Not reachable: with fewer than 8 merchants past 0x14 the game writes and reads before its array (0x4223FD with no AI
  left, 0x422461 with no shown row left); no save has so few, and p3vita leaves those swaps out.

## The game's end, part 2: the event videos' windows the world opens (2026-11-28)

The world's 25 calls of the event videos' window (0x469AF0 on *0x6CC7E8; the table in
[formats/mail.md](formats/mail.md), «The event videos' window») now reach the viewer: `open_event_window` (mail.hpp)
where the game calls it, with its code, its two u16 and its two strings (`merchants.cpp` the promotion,
`events_mayor.cpp` the mayor, the Alderman and the Hanse day, `alderman.cpp` the tasks, `events_rare.cpp` the end,
the plague, the world objects and the new world, `events_towns.cpp` the feast, the wedding and the fire, `core.cpp`
the famine, `facilities.cpp` a ship launched, `diet.cpp` the blockade, `battle_end.cpp` a pirate's victory,
`sieges.cpp` a new army). The promotion's ticker line 0x10 is sent always (`send_ticker_interface` gone).

- The oracle: `town_oracle.py` makes the window (0x480 bytes) and the end screen (*0x6CBB30, 0x350 bytes) as zeroed
  blocks, as a game always has them, lets 0x469AF0 run (it queues, WINDOW_JUMPS) and records each call of the world
  (not the window's own, 0x469793) in a new region **EW** (u32 code, u16 a, u16 b, the two strings; the last 32),
  which tick_probe loads into `SaveGame::event_windows` and compares. The jumps that skipped windows are gone
  (EVENT_JUMPS 0x4DC326, 0x4E0DB9, 0x629CEA; PIRATE_JUMPS 0x60EB55; retouch_player.py's 0x4DC041); 0x5499F0
  (LastWon.eld) is skipped (QUIET_EVENTS), as p3vita does (`@skip`, events_mayor.cpp).
- Scenarios, each window reached (checked by breaking the codes on purpose: caught in each): `game_end_branches`
  (saves 1, 3, 5, 7: every end, 0x0F/0x10), `alderman_hanse_votes` (1, 3, 5, 7: 0x1E), `road_expired` (3, 5: 0x24
  with 0), the new `task_windows` (3, 5, 7: 0x21, 0x22, 0x23 and 0x24 with 1 twice; save 1's candidacy gives 4 tasks),
  retouch_mail's `promotion` (1, 3, 5: the window in saves 1 and 5, where the player goes up below rank 6; its local
  [esp+0x18] is the merchant, written at 0x4F7D77 with the company's value), the new `mayor_player` (1, 3, 5: 5),
  retouch_player's `election_level4` (1, 3: 0x25), `wedding_feast_branches` (1, 3, 5, 7: 9), `fire_branches` (3, 5,
  7: 0x13), `mission_campaign_b` (5, 7: the fires 0x13), the new `event_windows_player` (3, 5, 7: the player's
  wedding 0xE, the plague in his home town 0x12, the famine 0x11, a snaikka launched 0xA, a world object found 8),
  the new `siege_army_window` (3, 5: 0x15, the player the town's mayor), the new `battle_news_window` (3, 5: 0x14, a
  pirate beating an AI merchant's side), retouch_mail's `ticker_lines` (1, 3, 5: the blockade 0x17) and
  `expedition_new_world` (tut0..tut4: 7). All equal.
- Also equal: `task_branches`, `nest_branches`, `nest_attack`, `hanse_ops`, `mayor_election`, `siege_fire_branches`,
  `siege_branches`, `siege_window`, `siege_gates`, `siege_ops`, `battle_end_window`, `battle_question`,
  `council_task_branches`, `pirate_event_branches`, every `mission_*` (3, 5, 7; the targets missing in
  `battle_end_window` save 5 and `mission_unused` save 3 are missing on `main` too); `world.sh 7`: 0 in the 12
  saves; ctest; the VPK.

## The game's end, part 3, batch 1: the event videos' window's news lines (2026-11-28)

With the videos off the window's codes but the end's (0x0F, 0x10, 0x19, 0x1A) and the Alderman's video (0x25) are a
news line of the game screen (0x469AF0's jump table 0x46AB50, then 0x42B4C0). `compose_event_news` (letters.cpp) makes
it from the window's code, a, b and its first string; the viewer shows it as the game screen's events' lines. Its 43
new texts paired with the Spanish exe by `re/emu/sesion53/fn_texts.py 469af0 46ab26` (the Spanish function 0x469BC0,
the same code 0xD0 further; texts cache 52).

- `scripts/event-news-check.sh` (`tools/oracle/event_news_oracle.py`, `p3save ... event-news`; this session's runner
  `re/emu/sesion56/evcheck.sh`): the game's 0x469AF0 on a window object of its own with the videos off, for every code
  with arguments from each save's world (merchants, the player, towns, names by b, a history title; the merchant a
  made a woman for some, [+0x1A] 0), the line taken where it goes to 0x42B4C0 (0x46A211, or 0x46A863 the Alderman's
  after his video, its Bink's files reported missing). The 12 saves, English and Spanish (the Spanish exe's code):
  122 lines each, equal. Broken on purpose (a woman councillor's text): caught in both languages.
- What it showed: the Alderman elected (6) reads the names the merchant keeps ([+0xE8], [+0xE4]: the first one by the
  mark [+0x1C], not again by the sex), the wedding (0xE) and the treasure (0x1D) of another merchant take them again
  with 0x4F6420 and 0x4F6450.
- The engine (`open_event_window`): with the videos off (the settings' [+0x26] not 1; 1 in every save) the news line
  is written at once during the event, so 0x4F6420's mark on another merchant of a wedding or a treasure (bit 0x80 of
  [+0x1C]) and, in a game of one player ([+0xD] >= 3), the operation 0xC8 {−1, −1, 0, −1} (0x46A23B) are the world's:
  the new scenario `videos_off_wedding` (saves 1, 3, 5, 7: an AI merchant made a woman without the mark, her wedding in
  the player's home town with the videos off): equal; the mark and the operation, each left out on purpose, caught.
  The oracle: `town_oracle.py` skips the window's 0x42B4C0 (EVENT_WINDOW_NEWS) and gives its window object a table
  of methods that answer 0.
- Also equal after it: `world.sh 7` (0 in the 12 saves), the part 2's window scenarios, `wedding_feast_branches`, the
  mission scenarios; ctest; the VPK.

## The game's end, part 3, batch 2: the end's and the missions' window (2026-11-28)

The viewer's event videos' window for the codes it shows with the videos off (0x0F, 0x10, 0x19, 0x1A): its texts
(`compose_event_window`, `goal_line`: 0x4674E0's jump table 0x4692E4 and 0x49A0F0; 32 new texts paired with the Spanish
exe by `re/emu/sesion53/fn_texts.py 4674e0 4692e1 49a0f0 49a27c`, texts cache 53; 0x49A0F0's line for a time limit 15 or
past 18 is the string 0x6D1C84, a wide string's first byte: «d», «e» in Spanish), its layout from the emulator's trace
(`re/emu/sesion56/evtrace.sh`), its queue, buttons and close (0x469380, 0x469700, 0x469510, 0x46ADC7..0x46AE72, the game
screen's 0x423CF9). Opened and closed in a game of one player it queues 0xC8 and 0xCA (`event_window_shown`, mail.hpp)
and sets [0x6DFC04], the real-time loop's [+0x914] the oracle never runs (it isn't in the save: the viewer sets it at a
game's start, as the game's 0xC8 after a load). Nothing of the world's ticks changed: `world.sh 7` 0 in the 12 saves;
`scripts/event-news-check.sh` and `letters-check.sh` equal in both languages; ctest; the VPK; the viewer's shots with
the debug state `end-windows` (both languages; the time stopped while it is open and going on after; the touches).
Batches 3 and 4 after it: the Alderman's 0x25 through the window's queue as the game without its Bink
(`alderman_video_skipped`: the window closed at once, 0xC8 {−1, −1, 0, −1}, the news line), and the viewer's own end
window and election notices removed; ctest, the VPK, the shots (`end-windows` starts with the 0x25).

## The game's end, part 4: the end screen (2026-11-28)

The end screen (*0x6CBB30): its load 0x421770 (from scripts/screengame.ini, the game screen's own, index 0: its
picture ANIM48 and button BUTTON3 there, which are the top bar's: a game bug noted in the roadmap), its preparation
0x421F30 and its drawing 0x4218F0, traced in the emulator with `re/emu/sesion56/endtrace.sh` (drawtrace with the CRT's
floating point table 0x6C8748..0x6C875C filled as its initializer 0x639BBE does: the load stopped at the R6002 trap
without it). Its texts (`compose_end_screen`, letters.cpp; 14 new, paired with the Spanish exe by
`re/emu/sesion53/fn_texts.py 4218f0 421f27` and «OK» by hand: Spanish 0x69AA90) over the ranking of part 1
(`fn_4220d0`, its rows unchanged). Nothing of the world changed; ctest, letters-check and event-news-check equal in
both languages, the VPK, the viewer's shots (`end-windows`, `goal-alderman`).

## The event videos' window's texts of every code (2026-11-28)

With the videos on every code opens the window (the game's end session hooked the sound's .sks videos into it). Its
texts (`compose_event_window`, letters.cpp; 70 new texts, its drawing paired with the Spanish exe by
`re/emu/sesion53/fn_texts.py 4674e0 4692e1`): `scripts/event-window-check.sh` (`tools/oracle/event_window_oracle.py`,
`p3save ... event-window`) runs the drawing 0x4674E0 in the emulator for event_news_oracle.py's cases with the
graphics' calls answered without drawing (the picture's size 400 × 300) and takes each text box (0x420A10: its text,
x, y, width; it answers y + 1000 so that the next box tells the gap), stopping at the texts' end 0x468E5F: the 12
saves × 2 languages, 117 cases each, equal; a gap broken on purpose (the pirate's 0x14): caught in both. The wedding's
and the treasure's texts of another merchant mark his first name with 0x4F6420 when drawn (`event_window_drawn`, as
open_event_window with the videos off); `videos_off_wedding` (1, 3, 5, 7) still equal after that refactor.

## The ships in sight of the players' ships (2026-11-28)

0x50DC50 → 0x50D2B0 (`ships_in_sight.cpp`): the two ships each human ship at sea keeps ([+0x50], [+0x52]: the sea
map's targets for the operation 0x0E, and what makes the ship menu's «Pirate» off) and the storm slots' sea map
countdown. Not part of advance_time: the real-time loop's code 0xC4 runs it twice after its advance_time, which
`advance_game_tick` does now before the queue. The oracle does the same by default (town_oracle.py `SIGHT`,
`--no-sight`): during the call its sea map's pointers (*0x6CBDD8, *0x6CC940) point at a stand-in and the sea map's
notices (0x452F60, 0x46F340, 0x459790) are silenced, but 0x459790's first rand() of the world is taken (`SEA_SOUND`,
28-11-2026: the alarm the local player's [+0x3B] asks for, which p3vita's `fn_50d2b0` takes too; checked by taking it
out, 10 calls of `ships_in_sight` different); `main` records 0x50DC50 as it does the statistics, so
`tick_probe --continuo` repeats it. Probes 0x50DC50 and 0x50D2B0 (`probes_unchecked.cpp`).

- Each call from the game's state, 2 days in the 12 saves: 1024 calls each, equal (trivial: no human ship sails in
  the saves).
- `retouch_unchecked.py ships_in_sight` (saves 1, 3): the player's ships sent to sea, then 0x50DC50 on the first one's
  neighbours in the list by x retouched into every case (fleeing ships with and without a wait on both sides, into
  the first place, the second or neither; sailing ones scored; storms of a slot and past the slots; the places kept,
  dropped for another state, a wait, the distance or the list, the second moved up; a pirate's; the sea map told; the
  ship as its convoy's guide sailing or docked, in another merchant's convoy, in its own; docked; a network game), all
  put back, then a day: 38 of 38 targets, 0x50D2B0 524 and 2595 calls equal, 0x50DC50 527.
- The whole world 7 days in the 12 saves (`re/emu/sesion55/sight.sh 7 <world.sh's functions> continuo`): 0x50DC50
  3584 calls each, nothing different.
- Left (roadmap, section 2): the extra calls at a game's start (0xC1), at a load's end (0x549040) and on the first
  ticker line after a load (0x548860).

## The developers' debug window's cheats (2026-11-28)

The game's CDebugWnd (never opened by the game: roadmap, section 3), its menu's handlers that queue an operation
(`debug_cheats.cpp`): `retouch_unchecked.py debug_cheats` calls each through DEBUG_CHEAT (SENTINEL + 0x1D0, stdcall
town, ship, convoy, handler: a stand-in window with those [+0xC0], [+0xC2], [+0xC4]) on the loaded world, the
operations queued (0x54AA70) recorded with each sample: the mayor (the player's home town, a town past the towns, a
network game, the local player past the merchants), the fire in every town and past them, the plague (rand()), the
pirate attack with and without a ship, the siege (modulo the towns), the new town (as loaded and with the numbers
retouched), the beer convoy (rand()); then the ones that write directly: the quality of life up and down (the town's
four values retouched to both sides), the new weapons, the treasure map's letter 0x45 (eight times, rand()), the
captain, the suitor's letter 0x21, the Alderman candidate (its 0x46 run inside), the Alderman, the gift, the frozen
port and the fog (on and off), each also past the towns or without a local player (their two letters let through:
`MAIL_CALLS` 0x41B16D, 0x41B4D3). Saves 1 and 3: 41 of 41 targets, 70 calls equal each (the queued operations and the
letters too). Then the ones that build or start again: the five missions (with the missions loaded), the land trade
in every town (its unset local zeroed: `ZEROED_FRAMES` 0x41BCE0), the wall in every town, the automatic building
(the home town wanting two businesses, and a town without an office) with the queued operations run at once
(`TownOracle.enqueue_runs`: 0x54AA70 sent to the executor, 0x546870 silenced, as the handler runs its queue right
after each): save 1, 57 of 57 targets, 125 calls equal; save 3, 125 equal (55 of 57: no town without its wall begun).

## The ships' states without a handler, the operation 0x00 in the yard and on guard, a ship sold (2026-11-27/28)

`sailing.cpp` (`update_docked`, `slow_down`, `update_sailing`, `sink`, `set_sail`, `fn_50ab50`) and
`convoys_members.cpp` (`fn_50a3d0`); the scripts in `re/emu/sesion54/` (README).

- 0x506720's two lists by every state of their switches: in port (0x507CB0, the states by the bytes 0x507CDC), the 8
  (a town's guard ship, the operation 0x44) and the 9 (0x506B8E: [+0x138] up to 0x20, the speed shown half, then 0),
  the 0xA (0x5067C7: the 0 and its handler), the 0xC (0x5069E2, an auctioned ship: nothing) and those without a
  handler (6, 7, 0xB, 0xD..0x10 and past 0x11 by the switch's bound: 0x506BE5, the ship deleted with 0x507FB0); at sea
  (0x507CF0, the state − 0xA by the bytes 0x507D04), the 0xA, 0xB and 0x16 (0x5070CF: sunk, the state 0x11, and the
  game goes through it again in the same tick: lost, 0x507022) and those without a handler (0x5070E5: deleted). An AI
  merchant's ship that sinks at sea is deleted (0x506D82 → 0x507FB0), and the ships left in a convoy deleted with it
  (0x50A3D0 → 0x507FB0). The oracle lets those states through with the AI (`_docked`, `_sailing`; before, only 0..5
  and 0x0F; the 0x11 and 0x12 still only with the pirates).
- The operation 0x00 (0x537670) in the state 6: a ship waiting its turn in its town's yard ([+0x81E]) docks (the
  state 0) and goes on as a docked ship; one under repair ([+0x81C]) stays; a convoy in the town's yard list
  ([+0x820]) back to the convoys' list in the state 0 (0x50AB50) and on. In the state 8: to its own town, back in (the
  state 3) and no longer the town's guard; to another, no longer the guard if it was, and out (the state 2) as a
  docked ship.
- `retouch_unchecked.py ship_states` (saves 1, 3, 5, 7): AI ships in port put in the states 8 ([+0x138] 0, 0x1F and
  0x20), 9, 0xA, 0xC, 6 and 0x13; at sea in 0xA, 0x16, 5 and 0x14, and one without hull; a tick, then 0x50A3D0 on an
  AI convoy with its ships: equal, 13 of 13 targets. Broken on purpose (the half speed a quarter): caught.
  `ship_order_states` (saves 1, 3, 5, 7): an AI ship sent to its yard (the state 4 and a tick), another put under
  repair, an AI convoy sent to its yard, two ships made their towns' guards by the operation 0x44 and one put in the
  state 8 alone; a tick, then the operation 0x00 on each (to its own town for one guard) and a tick: equal, 9 of 9
  targets.
- `world.sh 7` (the 12 saves): 0 different; the world 20 days call by call (`worldmd.sh`, saves 1 and 5): 0.
- A ship sold (0x509250, `events_mayor.cpp`, 2026-11-28), its two branches left: in a convoy, its guide (0x50946D:
  the convoy the buyer's; with no town to go to, [+0x1F], the home again without the towns with [0x2C8] & 1 when the
  convoy's [+0x14] has 4, and the order to sail there run at once, 0x535760 → `Sailing::set_sail`; then the convoy's
  [+0x14] loses 2) and another of its ships sold to someone not the convoy's owner (the order: it leaves the convoy);
  alone at sea with no town (the order). `retouch_unchecked.py ship_sale_branches` (saves 1, 3, 5, 7): the guide (a
  small ship) of an AI convoy at sea with no town, [+0x14] & 4 and its buyer's home with [0x2C8] & 1; in another, a
  ship sold to the convoy's owner, another to someone else, then the guide; two ships alone at sea, one with no town;
  then a tick: equal, 10 of 10 targets; broken on purpose (no order for the ship alone): caught. The scenarios
  through 0x509250 as before (`player_pirate`, `ship_making_branches`, `auction_phases`, `auction_ops`,
  `battle_branches`, `trade_route_release` in their saves); `world.sh 7`: 0.

## The raiding convoy's lookup: the ship 0x506720 went through last (2026-11-28)

A raiding convoy at its town (0x50797E, `convoys.cpp`) gives 0x6130B0 (0x507995) b[esi+0x39] and b[esi], and on
that way of the convoys' handler esi isn't set: it points at the ship 0x506720 went through last. Every write of esi
in 0x506720..0x507CB0 read: each ship of the docked and the sea's walks (0x5067A4, 0x506C2D), in the convoys' walk the
guide (state 0, 0x5071A4; state 0xF/0x16 when 0x502110 is true and there is a guide, 0x5078C5) and each member the
handlers go through (states 0, 1, 2 leaving for the sea, 3 at 0x40 and at 0, 4 with a town); the other handlers, 9,
0xA, 0xB, 0x12, 0x13 and the default, don't touch it; the docked list empty at the start leaves the tick in it
(0x506BFF, not reproduced). p3vita: `Sailing::last_ship_`, `town_attack`'s `looked`.

- `retouch_unchecked.py convoy_raid_join`: a copy of the world (`--raid-lookups`, a hook at 0x507995) runs
  convoy_raid 3 days and tells each lookup's ship; the ship is nearly always at sea (town 0xFF; in saves 1, 3 and 7
  every one), so the scenario runs only in save 5, where one has a town (3, its owner 17): a battle made there by
  another ship of that owner 32 ticks before, the raider (another owner's) joins it: equal, 2 of 2 targets (0x60234C
  run); the battle's next step stops the emulator (0x5FDDDC, an entry without a vtable: the roadmap's game bug).
  Broken on purpose (the guide's town and owner): caught (a new battle in p3vita). The game bug fixed behind
  fix_game_bugs() (the guide's town and owner): with `PROBE_ARGS=--fix-game-bugs` the arrival's tick differs as
  expected (p3vita's new battle), the 370 others equal.
- `convoy_raid`, `pirate_town_attack`, `town_end_branches` (0x506F33's raider, its own ship), the ships' scenarios of
  2026-11-27/28, `convoy_states`: as before; `world.sh 7`: 0.

## The offers between merchants in the save (2026-11-28)

The «optional world object» the loader reads after the 15 world objects (0x5301C4 → 0x533DA0, written by 0x52FB21 →
0x533D10, its size 0x533CF0) is the world's [+0xE4] = *0x6DE584, the list of the offers between merchants
(`SaveGame::offers`, the operation 0x5F): a byte, then each node's [+0x4], [+0x8], [+0xC..+0xF] and [+0x10], a u16
(written 0; read, the length of bytes skipped after it) and a byte, 1 when another follows. p3vita refused a save with
it and wrote none: now `savegame.cpp` and `savegame_write.cpp` read and write it.

- `retouch_unchecked.py offer_saved` (three offers pending: money, beer, a ship, from the player to an AI merchant)
  through `scripts/write-scenario.sh offer_saved 0` (FUNCS=535760), saves 1, 3, 5, 7: the calls equal, the game's
  save and p3vita's written again 0 bytes different, the game's reload of p3vita's 0 different. `offer_ops` the same
  (one offer left, saves 3 and 5). Broken on purpose (the nodes written backwards): caught (12 bytes).
- `scripts/write-check.sh`, the 12 saves: 0 bytes different, as before.

## The catches with no battle slot (2026-11-28)

`retouch_unchecked.py chase_no_slot` (saves 1, 3, 5, 7): the 255 battle slots filled with town battles first
(0x611D80 called until it gives 0xFF), then the chase 0x50B030 of an AI raider catching an AI merchant's ship (its sea
battle 0x50B250 finds no slot: nothing more, 0x50B26E → 0x50BA77) and 0x50BA80 on a ship at a town the Hanse fleet
guards (an event 0x24, an AI convoy in the state 9 there: no slot, the fleet back at the head of the convoys' list,
0x50BB78): equal, 2 of 2 targets. Broken on purpose (the fleet not put back): caught.

## The game's static initializers (2026-11-03)

At start the CRT runs about 550 initializers (`_initterm`, 0x63E292, on the tables 0x692890..0x6928A4 and 0x692000..0x69288C); the oracle runs none of them but the 4 CString allocators (0x64F005...). Checked by running them all in the emulator before the load (scratchpad `init_oracle.py`, with a few more Windows functions; 16 of them, the interface's, stop half done) and comparing the whole world with p3vita (`world_init.sh`). The simulation reads only two values they set differently:
- the session's network state ([0x6DF2F0 + 0x2C], 0x6DF31C, SchnellTransfer.dll: 0xFFFFFFFF from the constructor 0x54A67E, 0 when a game runs; the simulation skips the towns' building, the AI's orders and more while it isn't 0), which the oracle and p3vita already have at 0;
- the town of the AI's next feast ([+0x88] of the world, 0xFF from the world's constructor 0x52F520; neither the save nor the reader nor the reset 0x530230 sets it, so the AI's feasts never happen in the game). The oracle (`SaveOracle.__init__`) and p3vita (`load_world_header`) now leave it as the constructor does; before, both had 0 and held a feast in town 0 soon after the load.

With both, the oracle with every initializer and the session at 0 gives the whole world 7 days in the 12 saves with 0 differences against p3vita. The other values the initializers change and the simulation reads are heap addresses (the allocations come before the load's). A table of battle texts filled at start (0x46BFC0) is only read by the battle window's path, which the oracle jumps over.

## The fixes to the game's bugs (2026-10-31)

`p3::data::fix_game_bugs()` (`src/p3data/game_fixes.hpp`) is **off in the library**, so the oracle's comparisons (tick_probe, the scenarios, the writer's checks, the tests) see the original behaviour, bugs included, as always. The viewer turns it on by default (its Options screen). `tick_probe --fix-game-bugs` runs p3vita with the fixes: the differences then show exactly where a fix acts (for example, in tut0 an AI merchant in debt puts a building on sale, operation 0x28, which the game doesn't because of an uninitialized variable in 0x4F5A20). The list of bugs and which are fixed: roadmap, «Corregir los fallos del juego».
