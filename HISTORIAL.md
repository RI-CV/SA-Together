# Historial de SA:Together

Registro de versiones del mod y reglas para publicarlas. SA:Together es un fork de SA:COOP (0.3.6 desde la 2.0.0, 0.3.5 antes) para GTA San Andreas 1.0 US, con un máximo de 8 jugadores (4 hasta la 2.0.4).

## Reglamento de Versionado y Releases (Merge a main)

Norma obligatoria: **cada merge hacia `main` en GitHub publica una versión nueva** con número `MAJOR.MINOR.PATCH`, y queda documentada aquí antes de cerrar el merge.

### Qué número sube

| Parte | Cuándo | Ejemplos |
|---|---|---|
| `MAJOR` (`X.0.0`) | Cambio incompatible en el protocolo de red (sube `kProtocolVersion`: el servidor rechaza a quien tenga otro), cambio de la arquitectura base o salto de generación del mod. | Mensajes que una versión anterior no puede ignorar; reestructurar las capas de `src/`. |
| `MINOR` (`1.X.0`) | Cambios que afectan directamente a la jugabilidad: funciones jugables nuevas o mejoras sustanciales de cómo se juega, compatibles con la versión mayor actual. | Un sistema cooperativo nuevo, ampliar la vida ambiental, más densidad de peatones y tráfico. |
| `PATCH` (`1.0.X`) | Corrección de errores, ajustes de balance o coordenadas, estabilidad, rendimiento y detalles de los menús de ajustes del mod (F9 y lanzador), aunque añadan pestañas u opciones, mientras no cambien cómo se juega. | Arreglar un crash, mover un marcador, una pestaña nueva de F9, un mod recomendado más. |

En la serie 1.x.x, la prioridad para subir `MINOR` es la jugabilidad. Mientras la versión sea 1.5.x, los `PATCH` agrupan los detalles del menú de ajustes del mod, gráficos incluidos; la próxima función jugable abre la 1.6.0.

Si un merge reúne cambios de varios tipos, manda el más alto. Al subir una parte, las de la derecha vuelven a 0 (1.2.3 → 1.3.0).

### Procedimiento en cada merge a `main`

1. **Número:** subir `COOP_VERSION_STR` en `src/common/config/version/Version.h`. Es el único lugar: de ahí lo toman F9, la capa de pantalla, los registros, `crash.log` y los datos de versión de `coop.asi`, `coop-server.exe` y `vorbisFile.dll` (`tools/build.py`). Si el cambio es `MAJOR` por el protocolo, subir también `kProtocolVersion` en el mismo archivo.
2. **Comprobar:** `py -3 tools/fsd_check.py`, `py -3 tools/spanish_check.py` y `py -3 tools/build.py dist`, sin avisos.
3. **Documentar en este archivo:** pasar la sección "Sin publicar" a la versión nueva, con su fecha y tipo, y con las dos secciones fijas:
   - **Novedades y cambios** (respecto a la versión anterior).
   - **Problemas conocidos resueltos** (errores corregidos y limitaciones superadas).
   Los problemas que siguen abiertos van aparte, en "Problemas conocidos".
4. **Actualizar `README.md`:** antes de etiquetar `vX.Y.Z`, actualizar `README.md` para reflejar las nuevas características, controles, archivos del paquete de distribución o requisitos cambiados en esa versión (también el número del título). Es obligatorio: sin este paso no se crea la etiqueta.
5. **Etiqueta:** después del merge, en `main`: `git tag -a vX.Y.Z -m "SA:Together vX.Y.Z"` y `git push origin vX.Y.Z`. La versión 1.0.0 es la única con etiqueta corta (`v1.0`), de antes de esta norma.
6. **Release en GitHub:** la etiqueta crea la release sola (`.github/workflows/build.yml`) como **borrador**: "SA:Together vX.Y.Z", con `SA-Together-vX.Y.Z.zip`, `sa_together.exe` suelto (el instalador) y la sección de esa versión de este archivo como texto (`tools/release_notes.py`). Sin esa sección, la release no se crea. El paquete sale limpio: solo archivos para el jugador, sin `.pdb`, documentación interna ni configuraciones de desarrollo. Revisar la release cuando termine.
7. **Firma (desde 2.0.3):** en el PC del mantenedor, `py -3 tools/sign_release.py vX.Y.Z` descarga el zip del borrador, firma la lista de sus archivos (Ed25519) con la clave privada de `%USERPROFILE%\SA-Together-firma\release-signing.key`, sube `SA-Together-vX.Y.Z.sig` y, si se confirma, publica la release. Sin `.sig` el lanzador no instala la versión. La clave privada nunca se sube a GitHub, ni a un secreto de la CI, ni se comparte; guardar una copia fuera del PC (memoria USB o gestor de contraseñas). Las releases anteriores a 2.0.3 se pueden firmar igual para que sigan instalándose desde el lanzador.
8. **Versiones de prueba (`preX.Y.Z`):** para probar un cambio antes de publicarlo, `git tag -a pre2.1.0 -m "Prueba de la 2.1.0"` y `git push origin pre2.1.0` (si hace falta repetir: `pre2.1.0-2`, `pre2.1.0-3`). La CI las publica solas como **pre-release** (no borrador), "SA:Together prueba pre2.1.0", con el zip y `sa_together.exe`; el juego dice `2.1.0-pre` (`2.1.0-pre2` para `pre2.1.0-2`) en F9, los registros y `crash.log`. No cuentan como versión: no se firman, el lanzador las lista con una etiqueta morada «pre» pero no las instala (ni como última versión ni como actualización) y se instalan a mano (extraer el zip sobre el juego). Sus notas son las de la sección `## X.Y.Z` de este archivo, que debe existir. Al publicar la definitiva (`vX.Y.Z`), las pruebas se conservan.

## 2.2.0 — 2026-12-24 (MINOR; etiqueta `v2.2.0`)

Sube `MINOR`: el Taller del Mod Menú permite ajustar cada pieza, quitar los vinilos y elegir la limpieza del auto. Cambia el cliente (`coop.asi`); el servidor y el lanzador solo cambian de número. El protocolo sigue en 68: se juega con la 2.1.x y con las 2.0.x (estas, en partidas de hasta 4 jugadores).

### Novedades y cambios
- **Ajustar una pieza** (Mod Menú › Taller, al final): todas las piezas del Taller que se ven en el auto (alerones, faldones, techos, capós, faros, tomas de aire, defensas, ruedas, escapes y parachoques) se pueden mover (±250 cm en tres ejes), girar (tres ejes) y estirar por separado a lo ancho, a lo largo y a lo alto (20-500 %); «Tamaño completo» cambia las tres medidas a la vez. Las flechas cambian cada valor, con paso pequeño (1 cm, 1°, 1 %) o grande (5 cm, 15°, 10 %); Enter repone esa fila y «Restablecer todo», la pieza entera. En las parejas, la otra mitad se ajusta en espejo; las cuatro ruedas cambian a la vez y mantienen su sitio, inclinación y forma al rodar.
- El ajuste se conserva al reparar el auto y se olvida al quitar la pieza o cambiarla por otra.
- **Los demás jugadores ven el ajuste**, en vivo y al entrar a la partida, y sigue al auto cuando lo conduce otro. Viaja al final de `G_VEH_STATUS` (el aspecto del auto), donde una versión anterior deja de leer: quien tenga la 2.1.x o la 2.0.x juega igual y ve la pieza en su sitio normal. Si conduce el auto, el ajuste se conserva para los demás.
- **Los vehículos personales guardan el ajuste** en `coop\vehicles.ini` (clave `adjusted`): vuelve al sacar el vehículo, en otra sesión y al recuperarlo tras destruirse.
- No se ajustan el nitro, la hidráulica ni los altavoces: no tienen dibujo en el auto.
- **Quitar el vinilo** (Taller, «Vinilo»): antes de los tres vinilos está «sin vinilo», que deja la pintura normal. La fila empieza en el que lleva el auto. Los demás jugadores también lo ven quitado.
- **Limpieza** (Taller): del 100 % (limpio) al 0 % (cubierto de suciedad), en los 16 niveles del juego; Enter lava el auto. Al andar por tierra se vuelve a ensuciar y la lluvia lo limpia. Todos los jugadores ven el mismo nivel (viaja al final de `G_VEH_STATUS`) y los vehículos personales lo guardan (clave `dirt`).

### Problemas conocidos resueltos
- **Escapes:** desde la 2.1.0 no se podía poner ninguno, ni en el Mod Menú ni en los talleres del juego: la comprobación de si el auto tiene sitio para una pieza rechazaba todos los escapes. Vuelven a ponerse en los autos que lo tienen.
- **La suciedad de los autos se ve:** el juego lleva la cuenta de lo sucio que está cada auto, pero no la dibujaba: todos se veían igual, con la mancha completa. Ahora cada uno muestra la suya, también los del tráfico, así que muchos se verán más limpios que antes.
- **Mod Menú:** la ayuda del pie se salía del panel cuando era larga. Ahora ocupa hasta dos líneas dentro de él.

### Problemas conocidos
- Solo se guarda en los vehículos personales: un auto dejado en el garaje de un escondite vuelve con sus piezas en el sitio normal, porque el registro del juego no tiene lugar para el ajuste.
- Es solo visual: no cambia las colisiones ni la altura del auto (unas ruedas más grandes se hunden en el suelo y en la carrocería), y el humo del escape sale de donde salía. Sin probar con autos de mods.
- La suciedad no se nota en los autos que admiten vinilos (Sultan, Elegy y otros) ni en vehículos sin la textura de suciedad del juego: ahí la fila «Limpieza» aparece desactivada.
- Un jugador con la 2.1.x o la 2.0.x sigue viendo el vinilo que se quitó.

## 2.1.1 — 2026-12-24 (PATCH; etiqueta `v2.1.1`)

Sube `PATCH`: corrige un cierre del juego y un límite que no se aplicaba. **Conviene actualizar desde la 2.1.0.** Cambia el cliente (`coop.asi`); el servidor y el lanzador solo cambian de número. El protocolo sigue en 68: se juega con la 2.1.0 y con las 2.0.x (estas, en partidas de hasta 4 jugadores).

### Problemas conocidos resueltos
- **Cierre del juego con más de 140 peatones:** la 2.1.0 subió el límite de peatones a 350, pero no el de su inteligencia, que seguía en 140. El peatón 141 cerraba el juego (`gta_sa+0x281B6D`). Ahora los dos llegan a 350.
- **Límite de vehículos:** la 2.1.0 anunciaba 275, pero seguía en 110: el juego guarda ese número de otra forma y el cambio no se aplicaba (`coop.log`: «Vehicle pool left as it is»). Ahora son **255**. No se sube más porque el juego guarda en 16 bits el vehículo de cada plaza de estacionamiento.
- Los autos estacionados del mapa se reconocen también en los huecos del 128 en adelante, que el juego perdía de vista.
- Las listas de sectores del mapa, donde ocupa sitio todo lo que se mueve, crecen a la par (500 a 2000 y 3200 a 8000): al llenarse cerraban el juego.

### Problemas conocidos
- Una partida guardada con más peatones o vehículos de los que admite el juego original podría no cargar sin el mod; no se ha probado.
- Falta una partida real con 5-8 `gta_sa.exe`; probado en el juego con un jugador.

## 2.1.0 — 2026-12-24 (MINOR; etiqueta `v2.1.0`)

Sube `MINOR`: cambia la jugabilidad (hasta 8 jugadores, modo Freeroam con Mod Menú) sin romper el protocolo, que **sigue en 68**. Lo nuevo viaja en campos finales que una 2.0.x no lee (`Hello::slots`) o en bytes que ya existían: el interruptor del host usa `C_FREEROAM`/`S_FREEROAM` (14/38, los del «cualquier vehículo» de la 2.0.4, con el mismo byte), el estado de los trucos globales va en `G_CHEAT` (108) con una forma que la 2.0.4 descarta, y rampas, curas y estrellas en el `G_` nuevo `G_FREEROAM` (198), que el servidor reenvía sin conocerlo. Los IDs 15 y 40 no existen en el protocolo y el 196 es `G_PED_PROP` del mundo vivo: no se reutiliza ninguno. Una 2.0.x juega con la 2.1.0 en partidas de hasta 4; en una de más, el servidor la rechaza con el motivo. Cambian `coop.asi`, `coop-server.exe` y `sa_together.exe`.

### Novedades y cambios
- **Hasta 8 jugadores:** el host elige de 2 a 8 en el lanzador (Crear partida) y en F9. El servidor numera a los jugadores por debajo del máximo del host y rechaza a un juego de 4 plazas (2.0.4 o anterior) cuando el máximo pasa de 4: «esta partida es para más de 4 jugadores: actualiza SA:Together a la 2.1.0 o posterior». Públicos y Favoritos muestran `X/8` (o `X/<máximo>`); un lanzador anterior no muestra partidas de más de 4, a las que no podría entrar. F9 › Jugadores entra con 8 filas (más compactas desde 5) y la lista de compañeros de la izquierda se compacta con más de 3.
- **Modo Freeroam en lugar de «Se puede pedir cualquier vehículo»:** interruptor del host en el lanzador (Crear partida), en F9 y en `server.ini` (`freeroam`, con `vehicle_spawner` y `--vehicle-spawner` aún aceptados). En `coop.ini` la clave antigua `[connect] vehicle_spawner` pasa sola a `freeroam` y se borra (mod y lanzador).
- **Mod Menú** (F6 por defecto), a la izquierda entre el chat y el radar, con flechas, Enter y Retroceso; funciona en juego libre y en misiones de la historia. Con Freeroam apagado no se abre y avisa de que el host debe activarlo. Dos teclas nuevas en F9 › Teclas y en el lanzador (Opciones › Teclas): el menú (`keys/mod_menu`) y la **rampa rápida** delante del vehículo (`keys/ramp`, J).
  - **Vehículos:** pedir cualquier vehículo por categoría (coches, motos y bicis, aviones, helicópteros, barcos), sincronizado como el resto; hasta 3 a la vez por jugador y 4 s entre uno y otro: al pasar del límite se borra el más antiguo sin nadie dentro. También dentro de los cinco estadios (Dirt Track, 8-Track, Kickstart, Blood Bowl y sumo), donde el vehículo sale junto al jugador. Reparar y voltear.
  - **Taller:** las 194 piezas del juego en cualquier coche, también las que no son de ese modelo (marcadas con `*`), colores 1 y 2 y vinilos; nitro e hidráulica incluidos. Las copias de los demás muestran las piezas. Cada pieza aparece con el nombre que le da el taller del juego, en el idioma del juego (p. ej. «Tubo de escape Alien»), y la ayuda dice para qué coche se hizo. Las mitades derechas de los pares (faldones, embellecedores, tomas de capó) no salen sueltas: el juego las pone con la izquierda. Tras poner o quitar una pieza, el selector se queda en ella.
  - **Rampas:** delante del vehículo según posición, rumbo y velocidad, con su tecla o desde el menú; todos los juegos crean el objeto (con colisión). Hasta 5 por jugador, espera configurable (1-30 s, 3 por defecto) y duración configurable (10-300 s, 30). Se van al acabar su tiempo, al salir su dueño, al terminar la sesión o con «Quitar mis rampas». La página de rampas permite apagar la tecla rápida (`[freeroam] ramp_key_enabled`) y asignar otra.
  - **Teletransporte:** 69 lugares en cuatro grupos (mapa, interiores, interiores de misiones y escenarios sin usar), entre ellos los cinco estadios, las casas de las novias, las bóvedas de Caligula e interiores que el juego no usa (burdeles, 24/7, Rusty Brown's, el piso franco grande), con el interior comprobado, la colisión cargada y el rumbo de llegada; si no hay suelo seguro en 3 s, vuelve a la última posición segura. Ir hasta un jugador (`/tp`) y traerlo (`/tphere`, solo el host).
  - **Cámara:** modo espectador con la cámara de otro jugador cercano (hasta 250 m, mismo interior) y salida limpia; cámara libre (WASD, Q/E, flechas, Shift) a menos de 200 m del jugador, con opción de ocultar el HUD como F7; ninguna de las dos pisa una escena.
  - **Jugador:** curar y chaleco (el propio; el de otro, solo el host), nivel de búsqueda de 0 a 6 (el propio; el de otro, solo el host), estadísticas de CJ (cuerpo, conducción, armas, otras) y armas por tipo: dar con 100, 500 o 9999 balas, quitar, recargar y quitar todas.
  - **Mundo y ambiente:** clima, hora exacta y reloj detenido, solo el host y para todos; los compañeros los ven sin poder cambiarlos. Tráfico y peatones de cada jugador en su propio juego (0-200 % de lo que pone el juego o su misión).
  - **Trucos:** personales (cada uno para sí: salud infinita, munición infinita, megasalto, jetpack, etc.) y globales (tráfico agresivo, peatones armados, coches voladores, gravedad, etc.), que solo cambia el host y se replican a todos; el compañero los ve encendidos o apagados y, si intenta tocarlos, un aviso. Un compañero que escribe un truco global vuelve al estado del host.
- **Pestaña «Experimental» en F9 › Ajustes**, con un aviso de que puede causar errores o inestabilidad. Cada jugador tiene los suyos y no necesitan el modo Freeroam:
  - **Project2DFX** (interruptor, distancia de visión y alcance de las luces) pasa aquí desde Gráficos y **viene apagado**. Quien ya tenía su valor guardado en `coop.ini` lo conserva.
  - **Densidad de peatones y de autos**, del 25 al 200 % (`ped_density`, `car_density`), sobre la del juego, la misión o el Mod Menú. Con los jugadores juntos, la gente y el tráfico los crea el juego del host y todos ven los mismos: ahí manda la densidad del host. La de un compañero cuenta cuando está lejos de él.
  - **Distancia de vehículos (aparición y dibujo)**, de ×0,75 a ×1,5 (`spawn_distance`). También escala la distancia a la que aparecen los peatones, aunque apenas se nota.
- **Más sitio para gente y vehículos:** el juego admite 350 peatones y 275 vehículos a la vez (antes 140 y 110). *No llegó a funcionar en esta versión: lo corrige la 2.1.1.* El mundo vivo deja de añadir gente a partir de 212 peatones (antes 85).
- Lanzador, Versiones: las versiones de prueba salen con una etiqueta morada «pre». No se instalan desde el lanzador ni cuentan como la más nueva.
- Pruebas nuevas en `tools/tests/run_freeroam_tests.py`: reglas del Mod Menú y de Freeroam, `coop.ini` (teclas y migración), 8 jugadores (mensajes, lista pública, propiedad) y carga con 8 clientes simulados contra un `coop-server` local.

### Problemas conocidos resueltos
- Los arrays y listas pensados para 4 jugadores (puertas de garaje, posiciones de los compañeros al lado del jugador, lista de compañeros) ya cuentan hasta 8.
- Taller (probado el 22.12 en un ZR-350): una pieza sin anclaje en el coche se quedaba en la lista de 15 piezas del juego aunque no se viera. La lista se llenaba y las siguientes (llantas, nitro, escapes del propio coche) salían como «no cabe»; el selector volvía a una de esas piezas fantasma. Además, una pieza que sustituye una del coche (llantas, escapes, parachoques) sin su anclaje cerraba el juego (`0x7F120E`, en `CVehicle::GetReplacementUpgrade`). Ahora el juego comprueba el anclaje de la pieza y de su mitad enlazada antes de ponerla (`CVehicle::AddVehicleUpgrade`), y si no lo hay no la pone ni la apunta; también vale para la tienda, los coches guardados y las copias de los demás.

### Problemas conocidos
- Probado con 8 clientes simulados (protocolo real) y en las pruebas automáticas; falta una partida real con 5-8 `gta_sa.exe`.
- Las piezas de otro modelo solo van en coches: motos, barcos, aeronaves, trenes y juguetes RC no tienen marcos de piezas. Si el modelo del coche no tiene el marco de una pieza, no se pone (aviso en el menú) para que el juego no se cierre.
- Pedir vehículos sigue sin funcionar en misiones peligrosas, con el jugador impedido o en interiores que no sean los estadios; los vehículos personales no salen en ningún interior. Los juguetes RC no se pueden pedir. El teletransporte a lugares no se hace desde dentro de un vehículo.
- Con la distancia de vehículos o la densidad por encima de lo normal, el juego pide más al PC. Los autos que aparezcan más allá de la zona cargada podrían caer bajo el mapa; no se ha visto en las pruebas.
- Una partida guardada con los límites ampliados podría no cargar en el juego sin el mod si había más peatones o vehículos de los que admite el original; no se ha probado.

## 2.0.4 — 2026-12-22 (PATCH; etiqueta `v2.0.4`)

Cambia el cliente (`coop.asi`); el servidor y el lanzador solo cambian de número. El protocolo sigue en 68: los dos mensajes nuevos son `G_` que el servidor reenvía sin conocerlos, y una 2.0.3 los ignora, así que se juega con las 2.0.x anteriores.

### Novedades y cambios
- **Mundo vivo, accesorios y rutinas sincronizados:** todos ven lo mismo en un peatón que se comparte. El juego dueño del peatón decide qué lleva en la mano (modelo exacto incluido) y qué rutina hace (mirar el reloj, fumar, beber), y lo avisa con el mensaje nuevo `G_PED_PROP` (196) en cuanto Peds lo anuncia, en cada cambio y cada 5 s. Las copias solo dibujan lo que reciben, aunque ese jugador tenga el mundo vivo apagado. Los peatones lejanos, que no se anuncian, siguen siendo de cada juego.
- Si el peatón pasa a otro juego (su dueño lo entrega o se va), el nuevo dueño hereda el accesorio cuando su mundo vivo está activo; si no, lo retira. El accesorio que vino con una rutina se va con ella. Si el peatón desaparece, todos retiran el accesorio a la vez. Ratas y pájaros siguen siendo locales.
- **Vida en los bares compartida:** cada escena de bar (la calle o el salón) la lleva un solo juego, el del primer jugador que llega; si dos llegan a la vez, el anfitrión, y si no está entre ellos, el número de jugador más bajo. Ese juego crea la gente y los coches y los anuncia como cualquier otro; los demás no crean nada (salvo el radiocasete donde está el del dueño) y los ven como copias, con sus accesorios, su huida y su forma de agacharse. Se coordina con el mensaje nuevo `G_BAR_SCENE` (197).
- Las reacciones son de todos: si otro jugador apunta o dispara cerca, su juego avisa al dueño y la gente huye o se agacha; si se lleva un coche aparcado, la represalia (Grove Street o las armas del bar) va contra ese jugador.
- Traspaso y limpieza a 80 m: cuando el dueño se aleja más de 80 m (o sale del salón), la escena pasa al jugador más cercano que siga dentro de ese radio, que la vuelve a crear igual (misma hora y nivel) en cuanto desaparecen las copias del dueño anterior; si la gente ya había huido o atacado, no se repite. Si no queda nadie cerca, la escena se acaba para todos. Si el dueño se desconecta, se borra lo que quedó de sus copias y otro jugador cercano la reclama.
- Compatibilidad: si en la sesión hay alguien con la 2.0.3 (no anuncia que comparte escenas), todos siguen creando sus escenas por separado, como antes.
- Pruebas: `py -3 tools/tests/run_living_sync_tests.py` comprueba el formato de los dos mensajes, que un juego sin el manejador los ignora, la migración de accesorios sin duplicados ni colgados, la elección determinista del dueño, el traspaso y la limpieza a 80 m.
- README: la vida ambiental explica qué se comparte desde esta versión.

### Problemas conocidos resueltos
- Un mismo peatón ya no lleva cosas distintas en cada pantalla: antes cada juego elegía por su cuenta sus accesorios y rutinas.
- Con dos jugadores en un bar ya no hay dos escenas superpuestas ni gente que solo ve uno: antes cada juego creaba la suya, local, con sus propias reacciones.

### Problemas conocidos
- Al traspasar una escena de bar, la gente del dueño anterior se cambia por la del nuevo en los mismos sitios unos 1,5 s después (en la prueba local, casi imperceptible).
- El golpe de otro jugador a un coche aparcado no cuenta como robo; solo subirse o llevárselo.
- Probado en local con dos copias del juego (accesorios iguales en ambas, un solo grupo en el bar, traspasos, limpieza a 80 m y la represalia de Grove Street contra el otro jugador); falta una prueba con dos PC.

## 2.0.3 — 2026-12-22 (PATCH; etiqueta `v2.0.3`)

Cambian el cliente y el lanzador. El protocolo sigue en 68 y el servidor solo se recompila con las banderas de seguridad, así que se conecta con las 2.0.x anteriores.

### Novedades y cambios
- Lanzador, Unirse: tres pestañas, **Con código**, **Públicos** y **Favoritos**. La lista de partidas abiertas, que antes solo estaba en F9, ya se ve también aquí, y al crear una partida se puede elegir si aparece en ella (viene en «No»).
- Favoritos: los hosts guardados son los mismos en el lanzador y en F9 (`%LOCALAPPDATA%\SA-Together\favorites.ini`). Cada uno sale «En línea · Pública», «En línea · Privada» (solo amigos con tu pase), «No visible» (partida privada o sin jugar) o «Estado desconocido» (la lista no cargó). En el lanzador se pueden agregar escribiendo el ID o el apodo.
- **ID de host** (`SAT-XXXX-XXXX-XXXX-XXXX`): cada PC tiene uno propio y permanente, que se crea solo la primera vez. Se ve y se copia con un clic en el lanzador (Crear partida) y en F9 (Jugadores y Crear partida). Un favorito guardado con su ID sale como «ID verificado», aunque el host cambie de apodo; el apodo guardado se actualiza solo.
- Los hosts con la 2.0.2 o anterior no tienen ID. Ellos, y los favoritos guardados solo por apodo, se siguen reconociendo por el apodo exacto, que otra persona también puede usar: por eso dice «posible coincidencia». Si ese host tiene ID, «Guardar su ID» lo añade al favorito.
- Al pedir entrar, el host demuestra que el ID es suyo dentro de la respuesta cifrada. Si no lo demuestra, no se entra en la partida.
- La clave que respalda el ID está en `%LOCALAPPDATA%\SA-Together\host_identity.ini` y no sale del PC. Ese archivo no se comparte: quien lo tenga puede hacerse pasar por ti. Si se pierde, se crea otro ID. Uno dañado se aparta como `host_identity.damaged.ini`.
- El ID se anuncia aparte de la partida: al publicarla, al cambiar de apodo y una vez por hora. Las versiones 2.0.0 a 2.0.2 siguen viendo las partidas nuevas, y al revés.
- Públicos: buscador por host o misión, filtro por idioma y «Solo disponibles», que viene activado y oculta las partidas llenas o de otra versión. Filtrar no vuelve a consultar la lista.
- Un clic en una partida solo la elige. Debajo aparecen «Pedir entrar», que envía la solicitud al host, y «Guardar en favoritos» o «Quitar». Antes el primer clic ya enviaba la solicitud.
- F9, Partidas abiertas: las mismas pestañas Públicos y Favoritos, con los mismos filtros y botones.

### Seguridad
- **Actualizaciones firmadas:** cada release lleva `SA-Together-vX.Y.Z.sig`, la lista de sus archivos con tamaño y SHA-256 firmada con Ed25519 (la misma criptografía de ZeroTier que ya usa el mod). El lanzador trae la clave pública y comprueba la firma antes de escribir nada; luego comprueba cada archivo antes de ponerlo en su sitio. Si falta la firma o no es válida, cancela con «Se canceló la actualización: sus archivos no tienen una firma válida de SA:Together. Descárgala solo desde la página Releases del proyecto.». Las releases se crean como borrador y se publican al firmarlas (`tools/sign_release.py`, Reglamento paso 7).
- **Pantalla principal del lanzador:** la versión del mod instalado («v2.0.3») se ve en la esquina inferior derecha. La lista de Versiones muestra solo las publicadas, así que antes no se veía la instalada si aún no estaba publicada.
- **Lista de versiones:** la más reciente lleva siempre la etiqueta verde «Última versión»; las demás, desde 2.0.3, la amarilla con candado «Más segura», y las anteriores, la roja «Menos segura». La fecha pasa a letra pequeña para que quepan.
- **Skins de otros en partidas públicas:** en una partida de la lista (como host o al entrar desde ella) las skins de otros no se descargan hasta activarlo en F9, Juego, «Skins de otros en partidas públicas». Al activarlo sale un aviso con «Aceptar y continuar» y «Cancelar y mantener desactivado». Con código o enlace de un amigo, todo sigue como antes.
- **Revisión de `.dff` y `.txd`:** antes de guardar la skin de otro jugador se recorre su estructura RenderWare: cada cantidad contra los bytes que hay, cada índice contra lo que señala, nombres que caben en el búfer del juego (comprobado en `gta_sa.exe`: el nombre de un frame se copia a 24 bytes) y niveles de textura que no superan su formato. Si algo no cuadra, la skin se descarta y queda en el registro. Pasan los 19 317 modelos y texturas originales del juego y las skins de la copia de pruebas, salvo una `.txd` realmente truncada. Siguen los límites de tamaño y el CRC-32.
- **DPAPI:** la clave privada del ID de host, la nueva clave de confianza, la contraseña de `coop.ini` (también `last_password`) y los pases de amigos guardados se cifran para tu usuario de Windows (`dpapi:` en el archivo). Los archivos en texto plano se cifran solos la primera vez, sin cambiar el ID. Un `host_identity.ini` copiado de otro PC no se puede abrir: se aparta como `host_identity.otro-pc.ini` y se crea un ID nuevo; una contraseña de otro PC se vacía. Nada se queda esperando.
- **Pase de amigo:** «Copiar mi pase de amigo» (lanzador, Crear partida; F9, Jugadores, «Tu pase de amigo») copia tu ID, tu clave de confianza y tu apodo. Quien lo pega en Favoritos (lanzador) o con «Pegar pase de amigo» (F9) te guarda como amigo de confianza con el ID verificado. «Regenerar clave de confianza» invalida todos los pases dados. Tu propio pase también se acepta: tu favorito sale como «Tú (este PC)», toma siempre tu clave actual y te muestra tus partidas privadas, para comprobar que aparecen.
- **Partidas privadas para amigos:** una partida que no está en la lista no se publica en el tema de partidas. Si diste tu pase alguna vez, se anuncia cifrada con tu clave de confianza en un tema aparte (`satogether-private-1`), cada 5 minutos, con tu firma dentro (también al crear la partida y, si ningún servidor lo recibe, otra vez al minuto; `coop.log` anota el primero y cada fallo). Tus amigos la ven en Favoritos como «En línea · Privada» y pueden pedir entrar; los demás no ven nada.
- **Confianza y bloqueo:** los amigos de confianza salen primero, con «Confiar» / «Quitar confianza» y «Bloquear» en un clic (Favoritos del lanzador y F9; en F9, Jugadores, para el host y para quienes entraron con ID verificado). Los bloqueados se guardan en `%LOCALAPPDATA%\SA-Together\bloqueados.ini`: sus partidas no se muestran y sus solicitudes se descartan sin preguntarte. «Quitar» y «Bloquear» piden confirmación (en el lanzador, un aviso; en F9, un segundo clic), porque borran también el pase guardado. Un bloqueado no aparece en Favoritos; guardarlo de nuevo por su ID lo desbloquea. En el lanzador, «Bloqueados: N» desbloquea a uno o a todos.
- **Solicitud firmada:** al pedir entrar, el jugador firma la solicitud con su propio ID (solo a hosts con ID, para no romper la 2.0.2). Así el host sabe quién es: lo ve como «(ID verificado)» o «(amigo de confianza, ID verificado)».
- **Entrada directa a amigos de confianza** (F9, Juego; lanzador, Crear partida): viene desactivada. Activada, el host deja entrar sin preguntar a quien tenga marcado como de confianza y lo demuestre con su firma.
- **Aviso de IP:** al pedir entrar a una partida pública de alguien que no es amigo de confianza, un aviso explica que la conexión es directa y que el host (y a veces otros jugadores) verá tu IP, con «Continuar con conexión directa» o «Cancelar».
- **Compilación endurecida:** protector de pila (`-fstack-protector-strong`, el `/GS` de MSVC) en el mod, el servidor y el lanzador; ASLR y DEP explícitos; Control Flow Guard en el lanzador y el servidor (en `coop.asi` no sirve: el juego no es un proceso CFG). El cargador `vorbisFile.dll` queda igual.
- **Pruebas:** `py -3 tools/tests/run_security_tests.py --game <carpeta del juego>` comprueba la firma (también una hecha con el script de Python), DPAPI y su migración, el pase, el anuncio privado, la revocación, la confianza y el bloqueo, y hace fuzzing de los mensajes de la lista, los INI y los `.dff`/`.txd`.
- **Lanzador, Unirse:** abrir un aviso (Bloqueados, el de IP, una confirmación) ya no cambia la pestaña de abajo a «Con código»: antes se perdía la partida elegida y, tras el aviso de IP, el estado de la solicitud. Los enlaces pequeños y las líneas de estado suben de contraste (de 3,0:1 a 6,4:1). El campo de Favoritos se llama «ID, pase o apodo exacto», con el ejemplo «SAT-XXXX-... o un pase».
- **README revisado:** índice, "Inicio rápido", "Actualizar" (firma), "Seguridad", "Preguntas frecuentes y solución de problemas"; Públicos y Favoritos, `server_id`, pase de amigo, partidas privadas, confianza y bloqueo, aviso de IP, permiso de skins y etiquetas de versión. El enlace a Issues era relativo y ahora apunta a RI-CV/SA-Together. `docs/ARCHITECTURE.md` suma `secret`, `release-sign`, `rw-check` y los anuncios privados.

### Problemas conocidos resueltos
- Las actualizaciones del lanzador ya no dependen solo del HTTPS de GitHub: un zip cambiado en la release, en el camino o dañado no se instala.
- La clave privada del ID de host y la contraseña de `coop.ini` ya no quedan en texto plano.
- Las skins de desconocidos en partidas públicas ya no se descargan sin tu permiso, y un `.dff` o `.txd` mal formado se descarta antes de llegar al motor del juego.
- Abrir un aviso en Unirse del lanzador ya no cambia la pestaña ni pierde la partida elegida.
- Las releases 2.0.0, 2.0.1 y 2.0.2 recibieron su `.sig`, así que el lanzador 2.0.3 también puede volver a ellas.

### Problemas conocidos
- No hay modo «solo relé» que oculte la IP: el mod conecta directo (con ayuda de STUN, ZeroTier o un TURN propio si se configura), y en todos esos caminos el host llega a ver la IP del jugador. Por eso hay aviso y no interruptor.
- Los lanzadores 2.0.2 y anteriores no comprueban firmas: al pasar de ellos a la 2.0.3 la descarga no se verifica. Desde la 2.0.3, sí.

## 2.0.2 — 2026-12-21 (PATCH; etiqueta `v2.0.2`)

Cambian el cliente, el lanzador y los textos de `/help` del servidor. El protocolo sigue en 68, así que se conecta con la 2.0.0 y la 2.0.1.

### Novedades y cambios
- F9 reúne las ventanas del mod. Con conexión se abre en **Jugadores**; sin conexión, en Unirse o Crear partida, como antes. Dentro del juego tiene también las pestañas Skins, Animaciones y Vehículos.
- Solo F9 abre el menú: F2, F4, U y F5 quedan sin definir, también en las instalaciones que ya las tenían (una sola vez; si habías elegido otra tecla, se respeta). Quien quiera atajos a las pestañas puede asignarlos en F9, Teclas; pulsados otra vez, cierran F9.
- F9, Teclas: Supr deja cualquier acción sin tecla, y «Quitar estos atajos y dejar solo F9» borra los cuatro de las pestañas de una vez. El lanzador también admite Supr.
- Jugadores incluye lo que mostraba «Partida»: el código para tu amigo, la invitación por Steam, la dirección local y la regla de los vehículos. Al ver las estadísticas, ocupan ese lugar.
- Al pasar el ratón por un botón de la lista de jugadores, abajo se lee qué hace.
- Los avisos de otros jugadores (teletransporte, gestos, desafíos, solicitudes para entrar) se ven encima de F9 y se responden con Y y N, con la cruceta del mando o con el ratón. Si estás escribiendo en un cuadro de texto, Y y N son letras.
- Jugadores, Skins, Animaciones, Vehículos y la pregunta del garaje usan el mismo estilo que F9. Las letras grises son más claras y las notas de ayuda solo salen en la fila que señala el ratón.
- Crear partida: a la vista quedan el nombre, la partida, el número de jugadores y si aparece en la lista. Contraseña, puerto, mods y reglas pasan a «Opciones avanzadas»; si hay contraseña, se indica en esa fila.
- La pregunta al guardar un vehículo en un garaje sigue siendo una ventana aparte. Al aterrizar en un hangar, F9 se abre solo en Vehículos.

### Problemas conocidos resueltos
- Los botones de `/tp` y `/tphere` de la lista de jugadores ya aparecen también con un solo compañero.
- Con F9 abierto ya se ven y se pueden responder las preguntas de los demás jugadores.
- Las tablas de ayuda, los avisos y las guías ya no mencionan teclas que no abren nada.

### Problemas conocidos
- En la partida de un host con la 2.0.1 o la 2.0.0, tres líneas de `/help` salen en inglés para quien juega en español.
- Project2DFX: con la distancia de visión alta, el mapa puede parpadear un momento al bajar muy rápido del cielo al suelo, y a veces algunos árboles y otros objetos.

## 2.0.1 — 2026-12-21 (PATCH; etiqueta `v2.0.1`)

Se conecta con la 2.0.0, pero conviene que todos actualicen: varios arreglos solo se notan del todo cuando ambos jugadores los tienen.

### Novedades y cambios
- Project2DFX: las listas de objetos visibles del juego pasan de 1000 a 4000, para que los objetos cercanos no parpadeen con distancias de visión largas. Si otro mod ya las movió, se dejan como están y se anota en `coop.log`.
- Project2DFX: si las vistas siguen demasiado cargadas (por ejemplo, con otro mod que alarga la distancia), el freno baja también la distancia total, nunca por debajo del máximo del menú del juego.

### Problemas conocidos resueltos
- Las partidas con más de 560 artículos de tienda, algo que pasa con algunos mods, vuelven a cargarse en cooperativo.
- El mundo del host ya no se rechaza por el resto de un objeto recogible antiguo en su partida guardada.
- Con GInput y `ControlsSet=2`, los demás ya ven y oyen los disparos a pie. También se ven bien los disparos de los otros cuando eres tú quien juega con el mando, y apuntar desde el asiento del pasajero usa el gatillo correcto.
- La barra de vida de un compañero usa su vida máxima real (hasta 176), sobre su cabeza y en el panel de grupo. Lo mismo con el chaleco.
- Lanzador: con una carpeta propia en `[game] user_dir` de `coop.ini`, se vuelven a ver las partidas guardadas, y las copias de seguridad las incluyen. Antes salían vacías.
- El repositorio pasó a `RI-CV/SA-Together`, y el lanzador, los enlaces y las guías usan ya esa dirección. Los lanzadores anteriores ven las versiones nuevas, pero no pueden descargarlas: para pasar a esta hay que bajar `sa_together.exe` o el `.zip` de la página de GitHub.

### Problemas conocidos
- Project2DFX: con la distancia de visión alta, el mapa puede parpadear un momento al bajar muy rápido del cielo al suelo, y a veces algunos árboles y otros objetos.

## 2.0.0 — 2026-12-20 (MAJOR; etiqueta `v2.0.0`)

La base pasa de SA:COOP 0.3.5 a la 0.3.6, con todo lo propio de SA:Together encima. El protocolo sube de 67 a 68: **las versiones 1.x no se conectan con la 2.0.0**, así que todos los jugadores deben actualizar.

### Novedades y cambios
- Conexión cifrada: cada conexión acuerda sus claves, y la contraseña, los mods del host y las skins compartidas viajan cifrados.
- Más caminos hasta el host: directo, TCP y, si nada más funciona, ZeroTier integrado, sin instalar nada.
- Invitaciones por Steam desde F9. Steam muestra "Spacewar" mientras se juega. Se apaga en F9, Ajustes, Juego.
- F9: "Volver con <host>" vuelve a la última partida sin el código, y "Partidas abiertas" muestra las partidas abiertas. La lista es propia de SA:Together, y aparecer en ella es opcional.
- F9 y el panel que se abre en el menú principal tienen un diseño nuevo, con los colores y la disposición de los menús de San Andreas:
  - todo está en una columna a la izquierda (Unirse, Crear partida, Partidas abiertas y los ajustes), sin pasar por un botón "Ajustes" ni uno "Volver";
  - cada opción es una fila que se ilumina entera y se cambia con un clic en cualquier parte, sin recuadros;
  - "Crear partida" separa las reglas de quién puede entrar, y los trucos y los teletransportes se leen como permitidos o prohibidos;
  - página nueva "Gráficos" con Project2DFX, la distancia de visión, el alcance de las luces y la opacidad de las ventanas;
  - el color de tu marca en el mapa pasó a "Juego", junto a lo demás de los compañeros.
- F2: el volumen de cada jugador se mueve también con la rueda y las flechas, tiene una marca en el 100 % y se ve junto al altavoz cuando no es 100 %.
- Lanzador nuevo, con el estilo de los menús de San Andreas: crear partidas o unirse, skins en 3D, mods, versiones, opciones, prueba de conexión y arte propio para el menú.
- `/tp` combinado: con el auto en la calle, a pie hacia un interior y a la superficie si el compañero está nadando.
- "Prohibir trucos" afecta también al host.
- El lanzador ya no tiene la sección "Mods recomendados".
- Estado en Discord: con Discord abierto en el mismo PC, tus amigos ven que juegas a SA:Together, la misión o dónde estás, y cuántos juegan. A quien se une se le ve también el nick del host. Se apaga en el lanzador, Opciones, Lanzador, "Estado en Discord".
- La conexión usa etiquetas propias: SA:Together se conecta solo con SA:Together, no con el mod original.
- El nombre del mod original queda solo donde se lo cita como origen: menús, archivos, registros y propiedades de los binarios dicen SA:Together.
- Con el juego en una carpeta sin permiso de escritura (Archivos de programa), los datos del servidor pasan a `%LOCALAPPDATA%\SA-Together\server-data`; lo que había en la carpeta anterior se copia solo la primera vez.

### Problemas conocidos resueltos
- Los volúmenes por jugador guardados con la 1.x (`[voice] players`) se convierten solos al formato nuevo.
- Con el volumen de un jugador por encima del 100 %, la voz ya no se distorsiona.
- Los registros del servidor están completos en inglés.
- El juego ya no se cierra al arrancar si se elige "En ventana" o "Sin bordes" junto con el mod `III.VC.SA.WindowedMode.asi`: se usa la ventana de ese mod. Queda anotado en `coop.log`, y el lanzador lo avisa en Opciones.
- F9: "Volver con <host>" ya no se monta sobre "Partidas abiertas" con un nombre largo, y la lista de partidas muestra enteros los nombres y las misiones.

### Problemas conocidos
- Las partidas con más de 560 artículos de tienda (pasa con algunos mods) no se cargan en cooperativo.
- Con GInput y `ControlsSet=2`, los demás jugadores no ven ni oyen los disparos a pie.
- La barra de vida de un compañero se ve llena a partir de 100, aunque su vida máxima sea mayor.

## 1.5.2 — 2026-12-14 (PATCH; etiqueta `v1.5.2`)

### Novedades y cambios
- `coop\crash.log` ya no crece sin límite: al iniciar el juego, si pasa de 128 KB (unos diez reportes), pasa a `coop\crash.old.log` (reemplazando el anterior) y empieza uno nuevo. Se rota por tamaño y no en cada arranque como `coop.log`, para que el reporte de un crash siga ahí aunque el juego se abra varias veces después.
- Reglamento de versiones: `MINOR` queda para lo que afecta directamente a la jugabilidad; los detalles de los menús de ajustes del mod (F9 y lanzador), gráficos incluidos, van como `PATCH`.

### Problemas conocidos resueltos
- `crash.log` acumulaba todos los reportes desde la instalación (en una carpeta de pruebas, 333 KB en cinco días), y lo reciente quedaba enterrado al final.

## 1.5.1 — 2026-12-13 (PATCH; etiqueta `v1.5.1`)

### Novedades y cambios
- Lanzador, "Mods recomendados": se suman Real Traffic Fix v2.2 Beta (tráfico más realista; un `.asi` con su `.ini`, se instala con "Añadir mod…") y Project Props - Map Revival v2.2 (objetos del juego en las zonas vacías del mapa; una carpeta para `modloader`, con la contraseña del `.zip` en su descripción). Se suma también Baxotic Limit Adjuster (límites del motor, memoria, distancia de LOD y densidad del tráfico, con un menú en el juego; una carpeta para `modloader`). Los tres enlazan a su página de libertycity.net.
- Los recomendados se muestran en dos columnas, cada uno con su nombre, "Descargar" a su lado y su descripción debajo, para que la lista de mods conserve su altura con cuatro o más. El motivo del mod con aviso elegido ocupa el lugar de los recomendados mientras se ve.

### Problemas conocidos resueltos
- Sin problemas nuevos: se revisó "Activar / Desactivar" de la pestaña Mods en la carpeta del juego, `cleo` y subcarpetas de `modloader`, y renombra a `.disabled` y de vuelta como debe.

## 1.5.0 — 2026-12-13 (MINOR; etiqueta `v1.5.0`)

### Novedades y cambios
- Lanzador, pestaña Mods: nueva sub-sección "Mods recomendados" (ES, EN, RU) con el nombre de cada mod, qué mejora y un botón "Descargar" que abre su página oficial. Los mods se definen en una lista (`mods::RecommendedMods`): añadir otro es una línea más y su descripción. El primero es SA - SkyGfx Extended (https://www.mixmods.com.br/2024/03/sa-skygfx/).
- "Añadir mod…" copia también el `.ini` con el mismo nombre que el `.asi` elegido, si está a su lado (SkyGfx y la mayoría de los plugins leen el suyo de su misma carpeta).
- El detector de conflictos trata a SkyGfx (`skygfx*.asi`) como compatible de forma explícita: nunca lo marca ni lo apaga con "Desactivar conflictos".
- `coop.log` deja constancia cuando SkyGfx corre junto al Project2DFX integrado, y avisa si algún plugin le quitara la llamada de las luces lejanas (0x53E18E).
- Los botones de la pestaña Mods son algo más bajos, para dejar sitio a la sub-sección.

### Problemas conocidos resueltos
- Al añadir un `.asi` desde el lanzador, su `.ini` se quedaba fuera y el plugin arrancaba con la configuración por defecto.

## 1.4.2 — 2026-12-13 (PATCH; etiqueta `v1.4.2`)

### Novedades y cambios
- La distancia de visión de Project2DFX ya no alarga el horizonte ni la niebla (antes, hasta +500 m): solo sube la distancia de los objetos, hasta ×1,5. El horizonte y la niebla quedan los del juego.
- Con Project2DFX activo, la memoria de streaming del juego sube de 50 a 256 MB (el valor de SilentPatch y Open Limit Adjuster). Si otro mod ya puso más, no se toca.
- La distancia de visión de Project2DFX se frena sola cuando las listas de objetos o LOD visibles del motor (1000 cada una, que el juego no comprueba) pasan de 900, y se recupera en unos segundos al bajar de 800. Nunca queda por debajo de la vista normal del juego ni por encima del valor de F9.
- `coop\licenses\Project2DFX.txt` indica la versión copiada de los datos de Project2DFX (commit `c789384`, licencia MIT): el proyecto original pasó a GPL-3.0 después.
- `coop.log` anota cada 30 s los picos de memoria de streaming, de objetos visibles, LOD e invisibles, y cuánto bajó el freno, para diagnosticar problemas de dibujado.

### Problemas conocidos resueltos
- Con la distancia de visión de F9 por encima de unos x3,5, el mapa parpadeaba al mirar hacia abajo sobre la ciudad: los 50 MB del juego no alcanzaban y descargaba modelos que aún se veían.
- Volando o cayendo en paracaídas con la distancia de visión por encima de x1,0, los modelos lejanos de baja calidad (LOD) parpadeaban: el horizonte alargado superaba la precisión de profundidad del juego.
- Mirando al suroeste sobre Los Santos con la distancia en x4, la lista de objetos visibles llegaba a 974 de 1000: al pasar de 1000, el juego escribiría fuera de ella.

## 1.4.1 — 2026-12-12 (PATCH; etiqueta `v1.4.1`)

### Novedades y cambios
- El cargador de SA:Together (`vorbisFile.dll`) deja escribible el código de `gta_sa.exe` antes de cargar los `.asi`, como Ultimate ASI Loader. Los plugins antiguos que parchean el juego sin pedir permiso funcionan sin otro cargador.
- Cada instalación o actualización desde el lanzador reemplaza también el `vorbisFile.dll` de la carpeta del juego, si es el de SA:Together. Antes solo se actualizaba la copia de `coop\loader\`. No toca el `vorbisFile.dll` original del juego ni el de otros cargadores.

### Problemas conocidos resueltos
- Con solo el cargador de SA:Together, el juego se cerraba al arrancar si había un Widescreen Fix antiguo en `modloader` (`gtasa.widescreenfix.asi +0x843e`: escritura en `0x719C0F` del código del juego).

## 1.4.0 — 2026-12-12 (MINOR; etiqueta `v1.4.0`)

### Novedades y cambios
- **Project2DFX integrado** (`src/client/features/project2dfx/`), sin `SALodLights.asi` ni Open Limit Adjuster:
  - de noche se ven a lo lejos las farolas, las luces de los edificios, los puentes y las pistas. Aparecen a partir de 60 m, donde terminan las del juego, y se apagan con un fundido al final de su alcance. No usan las 64 coronas del juego.
  - los datos de cada modelo vienen de `coop\data\lodlights.dat` (el `SALodLights.dat` original, licencia MIT en `coop\licenses\Project2DFX.txt`). Los semáforos no se dibujan.
  - la distancia de los objetos y el horizonte son más largos. Con el máximo, los objetos se ven ×1,5 más lejos y el horizonte y la niebla llegan 500 m más allá, solo en exteriores y fuera de las escenas.
  - F9 → Ajustes → Juego tiene un interruptor y dos deslizadores (distancia de visión y alcance de las luces, de 1,0 a 4,0). Se aplican al momento y se guardan en `coop.ini` [game]: `project2dfx_enabled = 1`, `project2dfx_draw_distance = 2.0`, `project2dfx_corona_distance = 2.5`.
  - Si está activo `SALodLights.asi`, `SA.Project2DFX.asi`, `Project2DFX.asi` o `2dfx.asi`, el módulo propio se desactiva para no duplicar el efecto, y `coop.log` lo anota.
- **Detector de conflictos en el lanzador:**
  - la pestaña Mods revisa también `modloader\` con sus subcarpetas, y `samp.dll`. Una columna "Aviso" marca los mods que chocan con SA:Together:
    - `Reemplazado por SA:Together`: Project2DFX y SALodLights;
    - `Conflicto`: SA-MP, otra copia de `coop.asi`, Open Limit Adjuster, fastman92 Limit Adjuster;
    - `Riesgo al cerrar`: `FramerateVigilante.SA.asi`.
  - debajo de la lista se ve el motivo del mod seleccionado. El botón "Desactivar conflictos" los renombra todos a `.disabled`.
  - Inicio muestra un aviso con los mods en conflicto. "Jugar" ofrece desactivarlos antes de abrir el juego, o jugar igual.
  - textos en ES, EN y RU.
- **Visor 3D de skins en el lanzador:** al elegir una skin en la pestaña Skins se ve el modelo con sus texturas. Se gira arrastrando con el ratón y se acerca con la rueda.
- **Lanzador con el aspecto de San Andreas:**
  - fondo casi negro en degradado (#121215 a #0A0A0C), texto #F2F2F2 y dorado #E5A93B / #F5B942;
  - el logo y "Jugar SA:Together" en letra de título con contorno negro y sombra;
  - pestañas y botones en mayúsculas condensadas y espaciadas, con el marcador dorado del juego al pasar el ratón y un brillo bajo la pestaña elegida;
  - tarjetas cuadradas con micro-bisel y la barra de descarga como las barras de estadísticas del juego.
  - Las fuentes son de Windows y cubren tildes, ñ y cirílico:
    - Impact para los títulos; si falta, Arial Black o Segoe UI Black;
    - Bahnschrift SemiBold Condensed para menús y botones; si falta, Bahnschrift SemiBold o Franklin Gothic Medium Cond;
    - Segoe UI para los textos.
  - Al arrancar se comprueba que cada fuente tenga esas letras; si no, se usa la siguiente. Pricedown y Bank Gothic, las del juego, no se incluyen porque su licencia no lo permite y Pricedown no tiene cirílico.
- **El lanzador instala siempre el paquete `.zip` de cada versión**:
  - elige el `.zip` en este orden: `SA-Together-vX.Y.Z.zip`, otro `SA-Together-*.zip`, `SA-COOP*.zip` y luego cualquier otro `.zip`;
  - descarta los archivos que no terminaron de subirse;
  - nunca toma el `sa_together.exe` que se publica al lado, ni el código fuente de GitHub;
  - antes de descomprimir comprueba que el archivo sea un zip;
  - una versión sin `.zip` aparece en Versiones como "Sin paquete .zip" y no se puede instalar, con un aviso en ES, EN y RU;
  - la instalación inicial y el aviso de nueva versión usan la versión más nueva que tenga paquete.
- README: descarga en un clic desde la cabecera y desde Instalación (`releases/latest/download/sa_together.exe`), con la instalación a mano del `.zip` como alternativa.

### Problemas conocidos resueltos
- El juego fallaba al cerrarse (`exception C0000005 at 004D42AB`, en `CAnimManager::RemoveFromUncompressedCache`). Los bloques de animación propios de SA:Together no se cerraban junto con los del juego. Ahora se cierran en `CModelInfo::ShutDown`, antes que `CAnimManager::Shutdown`.
- El aviso con borde ámbar del lanzador no se volvía a dibujar al cambiar su texto, y podía quedar vacío.

## 1.3.1 — 2026-12-12 (PATCH; etiqueta `v1.3.1`)

### Novedades y cambios
- El juego arranca mucho más rápido. SA:Together activa sus ~130 hooks de una sola vez al cargar, en vez de uno por uno. `coop.log` anota cuántos activó y cuánto tardó (`Hooks: N enabled at once in X ms`).
- Si el juego falla al cerrarse, `coop.log` anota dónde falló: código de excepción, dirección, módulo (DLL o ASI) con su offset y, en un acceso inválido, si leía, escribía o ejecutaba, y en qué dirección. Así se sabe qué plugin causa el fallo.

### Problemas conocidos resueltos
- La carga de SA:Together demoraba unos 18 s antes de que apareciera el juego. Cada hook se activaba por separado, y MinHook detiene todos los hilos del proceso para cada uno (unos 140 ms por hook).
- El aviso "The game crashed while closing (exception C0000005)" no decía dónde ocurría el fallo.

## 1.3.0 — 2026-12-12 (MINOR; etiqueta `v1.3.0`)

### Novedades y cambios
- `sa_together.exe` instala SA:Together desde cero. Se puede abrir desde cualquier carpeta, por ejemplo Descargas. Si no está junto a `gta_sa.exe`, ofrece "Seleccionar carpeta de GTA San Andreas" y recuerda la carpeta elegida (en `%LOCALAPPDATA%\SA-Together\launcher.ini`, sin crear nada junto al lanzador).
- Si la carpeta del juego no tiene SA:Together (`coop.asi` o `coop.asi.disabled` y la carpeta `coop`), se abre la pantalla "Instalación inicial de SA:Together" en el idioma elegido. Ofrece "Instalar última versión (vX.Y.Z) — Recomendado" en un clic, con sus notas a la vista, o "Elegir otra versión…" con la lista de releases. Elegir una versión más antigua que la última pide la misma confirmación que bajar de versión.
- La instalación inicial descarga el paquete con su barra de progreso y crea `coop.ini` con el idioma elegido en el lanzador. Si el lanzador se abrió desde otra carpeta, también queda una copia de `sa_together.exe` en la carpeta del juego.
- El lanzador comprueba si el juego tiene cargador ASI, con la misma regla que `install.bat`. Si falta, ofrece instalar el de SA:Together (el `vorbisFile.dll` original queda como `vorbisHooked.dll`); la pestaña Inicio también avisa y tiene el botón "Instalar cargador ASI". Al terminar, pasa sola a la pantalla principal, lista para "Jugar SA:Together".
- Cada release de GitHub adjunta también `sa_together.exe` suelto, el instalador que se descarga primero.
- `README.md` actualizado hasta esta versión: lanzador e instalador, pestaña "Historia" de F4, voz del personaje, filtros de F5, botones laterales del mouse, `/tpm` y `/tpq`, DPI y `coop.ini` entre PCs. El Reglamento suma el paso obligatorio de actualizar `README.md` antes de cada etiqueta.

### Problemas conocidos resueltos
- Antes, instalar SA:Together exigía extraer el `.zip` a mano en la carpeta correcta y, en un juego limpio, ejecutar `install.bat`. Ahora el instalador hace las dos cosas.
- El reemplazo del propio lanzador al actualizarse usa siempre la ruta real del `.exe` en ejecución. Abierto desde otra carpeta, el `sa_together.exe` del paquete se escribe directo en la carpeta del juego, sin reiniciar el lanzador.

## 1.2.0 — 2026-12-12 (MINOR; etiqueta `v1.2.0`)

### Novedades y cambios
- Nuevo lanzador `sa_together.exe`, junto a `gta_sa.exe` y `coop.asi`. Tiene el aspecto oscuro con acentos ámbar de SA:Together, muestra la versión instalada y comprueba que `gta_sa.exe` esté en la carpeta. Está completo en español, inglés y ruso. El idioma se elige arriba (ES, EN, RU) y se guarda en `coop.ini` como el idioma del mod. La primera vez, sin idioma configurado, toma el de Windows.
- Pestaña Inicio del lanzador: "Jugar SA:Together" inicia el juego. Un interruptor activa o desactiva el mod al instante sin perder `coop.ini` ni las partidas (cambia `coop.asi` por `coop.asi.disabled`). Otro decide si el lanzador se cierra o se minimiza al jugar (`close_on_play` en `[launcher]` de `coop.ini`).
- Pestaña Skins del lanzador: añade skins propias (pares `.dff` y `.txd`, sueltos o en una carpeta) a `coop\skins`, la carpeta que lee la ventana de skins del juego (F4) y que se envía a los compañeros. También las activa o desactiva (las desactivadas pasan a `coop\skins-disabled`) y las borra.
- Pestaña Mods del lanzador: lista los mods `.asi`, `.cs` y `.cleo` de la carpeta del juego, `scripts` y `cleo`. Permite añadirlos (los `.asi` van a la carpeta del juego y los `.cs` y `.cleo` a `cleo`), activarlos o desactivarlos (con la extensión `.disabled`) y borrarlos. `coop.asi` nunca aparece en la lista.
- Pestaña Versiones del lanzador: lista todas las versiones publicadas en GitHub y permite actualizar o volver a una anterior. Cada versión tiene su vista con las notas de la release, la versión instalada al lado y un aviso si cambia el número principal. Volver a una versión anterior pide confirmación antes de descargar nada. La instalación descarga el paquete con barra de progreso, lo comprueba (CRC) y lo pone sobre el juego. Conserva el `coop.ini` y el `server.ini` del jugador, a los que solo añade las opciones nuevas, y deja el mod desactivado si lo estaba. Si el paquete trae otro `sa_together.exe`, el lanzador se cierra, un script lo reemplaza y lo vuelve a abrir.
- Al abrirse, el lanzador consulta GitHub en segundo plano y muestra "¡Nueva versión disponible! (vX.Y.Z)" si hay una más reciente. Pulsar el aviso abre esa versión. Sin internet, el lanzador funciona igual.
- El paquete de la release incluye `sa_together.exe` en su raíz.
- El juego tiene más espacio para las tareas de los personajes (de 500 a 4000) y para los eventos (de 200 a 1000). Hace falta porque en cooperativo hay más gente y más vehículos activos a la vez. Si otro mod ya cambió esos límites, se respetan los suyos y queda anotado en `coop.log`.
- La línea periódica `Peds:` de `coop.log` muestra ahora cuántas tareas y eventos se usan (`Tasks: X/Y, Events: X/Y`).
- El mod hace que Windows trate el juego como «DPI aware» (que gestiona por su cuenta la escala de pantalla) al cargarse, antes de que se abra la ventana. Así, con la escala de Windows por encima del 100 %, el juego y WidescreenFix ven la resolución real sin marcar nada a mano en las propiedades de compatibilidad.
- Todos los registros están en inglés. En `coop.log`, los mensajes de red y conexión (código de invitación, conexión al host, UPnP, canal de señalización). En `coop-server.exe`, todos sus mensajes y el código de invitación de la consola. Los textos que el servidor envía al chat de los jugadores siguen en su idioma.

### Problemas conocidos resueltos
- El juego se cerraba con muchos personajes y vehículos en pantalla, sobre todo justo después de que un compañero tomara el control de la gente del host: se acababan las tareas del juego y un comando de misión escribía en una tarea que no existía (`gta_sa+0x650311` y `0x601482`).
- Un `coop.ini` copiado de otro PC con `user_dir` apuntando a una carpeta que no existe ya no desvía las partidas a esa ruta: se ignora con un aviso en `coop.log` y se usa la carpeta normal, `Documentos\GTA San Andreas User Files`. Las rutas relativas (dentro de la carpeta `coop`) se siguen creando como antes.

## 1.1.0 — 2026-12-12 (MINOR; etiqueta `v1.1.0`)

### Novedades y cambios
- Las releases de GitHub se publican solas con cada etiqueta, con el nombre de SA:Together, el paquete `SA-Together-vX.Y.Z.zip` y el texto de su sección en este archivo. GitHub también revisa los textos en español.
- La tecla de la ventana de animaciones (U) se puede cambiar en F9, Ajustes, Teclas ("Animaciones"; `anims` en `[keys]` de `coop.ini`).
- Se puede elegir la voz del personaje en F9, Ajustes, Juego: la de la skin (como antes), la de CJ en cualquier skin, o una de las 23 voces del juego con más frases (Sweet, Big Smoke, Ryder, Cesar, pandilleros de Grove Street, Ballas, Vagos, Aztecas, Rifa y Da Nang, y las novias de CJ). Donde la voz elegida no tiene frase para una situación, habla CJ, así el personaje nunca se queda callado. El cambio se aplica al momento (`voice` en `[game]` de `coop.ini`). Las cinemáticas y los diálogos de las misiones no cambian.
- Nueva pestaña "Historia" en la ventana de skins (F4) con los personajes de la historia: Sweet, Big Smoke, Ryder, Cesar, OG Loc, Woozie, Tenpenny, Toreno, The Truth, las novias de CJ y más (36 en total), con vista previa. Los demás jugadores los ven igual. El juego los carga en sus diez ranuras especiales, que comparte con sus misiones y cinemáticas: si una misión necesita la ranura que usa tu personaje, vuelves a ser CJ un momento y el personaje se vuelve a poner en otra (`story:nombre` en `skin` de `[player]`).
- Los botones laterales del ratón (atrás y adelante) se pueden asignar a cualquier acción de F9, Ajustes, Teclas, también al micrófono. Funcionan aunque el juego tenga el ratón en modo exclusivo.
- `coop.log` registra al arrancar la tarjeta de video, los modos y la memoria de video que ve el juego, y la lista completa de modos si no puede arrancar con ninguno.
- En la pestaña "Todos los vehículos" de la ventana de vehículos (F5) se puede filtrar por tipo: Todos, Autos, Motos (también bicicletas), Aéreos (aviones y helicópteros) y Barcos, junto con el buscador. Flecha arriba y abajo y RePág/AvPág eligen un vehículo de la lista, también mientras se escribe en el buscador, y Enter lo saca.
- El host puede activar o desactivar "Permitir sacar cualquier vehículo" durante la partida, con la casilla de F9 junto a la lista de jugadores. Todos lo ven al instante en F5 y con un aviso en el chat, y quien entra después ya lo recibe así; la elección queda guardada en `coop.ini` para la próxima partida. Mensajes nuevos `C_VEHICLE_SPAWNER` y `S_VEHICLE_SPAWNER`, que ignoran las versiones anteriores: un compañero con la 1.0.x mantiene lo que había al entrar.

### Problemas conocidos resueltos
- Cada etiqueta publicaba una release "SA:COOP" con las notas de SA:COOP 0.3.5 en ruso e inglés (pasó con `v1.0` y `v1.0.1`, corregidas a mano).
- Con una ventana del mod abierta (F9, F4, F5, la lista de jugadores) el personaje seguía caminando, disparando o manejando con el teclado o el mando. Ahora se queda quieto; la cruceta sigue respondiendo las llamadas donde ya lo hacía.
- Con el menú de pausa abierto y `no_pause_menu`, el personaje se movía detrás del menú. Ahora se queda quieto y el menú se sigue manejando con teclado y mando (también con GInput). Los bloqueos de misiones y cinemáticas no cambian.
- A veces el juego se congelaba al abrir el menú de pausa (desde la 1.0.1). El arreglo de la 1.0.1 para WidescreenFix sin bordes soltaba el ratón de DirectInput cada vez que el juego creaba uno nuevo, al abrir y cerrar el menú, aunque no hiciera falta, y DirectInput a veces se quedaba esperando para siempre al soltarlo. Ahora el mod solo lo suelta si el juego no lee el ratón mientras el cursor de Windows se mueve, y el juego lo vuelve a tomar solo, como tras un Alt+Tab. El detector de cuelgues escribe la pila a los 8 segundos (antes 15, cuando Windows ya ofrecía cerrar el juego).
- La barra de desplazamiento de "Todos los vehículos" (F5) solo bajaba con la rueda. Ahora se arrastra con el ratón aunque el cursor se salga de ella hacia un lado, y un clic en su carril la lleva a ese punto.
- Con WidescreenFix (`ResX` y `ResY` en 0) y la escala de Windows distinta de 100 % (125 % en muchos portátiles), el juego se cerraba al iniciar con "Cannot find 800x600x32 video mode", con el mod y sin él. WidescreenFix hace que el juego busque siempre la resolución del escritorio, pero la mide con la escala aplicada (1536×864 para 1920×1080 al 125 %), y ningún modo tiene esa medida. Ahora, si ningún modo tiene la medida buscada, el mod usa la real del escritorio, o 800×600 si tampoco existe, y `width` y `height` de `[game]` en `coop.ini` también funcionan con WidescreenFix, que antes los ignoraba. Con eso el juego pasa la elección del modo, pero con la escala distinta de 100 % igual se cerraba un momento después: hace falta marcar en las propiedades de `gta_sa.exe`, Compatibilidad, «Invalidar el comportamiento de escalado de PPP alto» con «Aplicación». Con ese ajuste el juego ve la pantalla como al 100 % y arranca.

## 1.0.1 — 2026-12-10 (PATCH; etiqueta `v1.0.1`)

Protocolo 67, compatible con 1.0.0.

### Novedades y cambios
- Los jugadores caminan, corren y esprintan con las animaciones de CJ (`player`) en cualquier skin, a su misma velocidad, también al cambiar de skin, reaparecer o cargar la partida. La voz de la skin se mantiene. Los peatones no cambian.
- `docs/ARCHITECTURE.md` reescrito en español según el código actual.

### Problemas conocidos resueltos
- Con WidescreenFix sin bordes y el plugin Windowed Mode, la cámara no se movía con el mouse, el menú de pausa no tomaba clics y el cursor de los menús del mod quedaba fijo en el centro hasta hacer Alt+Tab. Ahora funciona sin Alt+Tab.
- Las skins que no son CJ caminaban y corrían más lento que CJ, con el grupo de animación de su modelo (`MAN`, `WOMAN`, `FATMAN`…).

### Problemas conocidos
- A veces el juego se queda colgado al cerrarse (también en pruebas del 2026-12-07, antes de estos cambios), entre la limpieza de modelos y el cierre de los gráficos. El detector de hilo principal bloqueado no vigila el cierre, así que no queda registro de dónde se detiene.

## 1.0.0 — 2026-12-09 (MINOR sobre SA:COOP 0.3.5; etiqueta `v1.0`)

Primera entrega oficial del fork, con nombre e interfaz propios. Protocolo 67, el mismo de SA:COOP 0.3.5: los mensajes nuevos los ignora un juego que no los conoce, pero todas las funciones nuevas necesitan esta versión en todos los jugadores. Detalle y capturas en `docs/FORK.md`.

### Novedades y cambios
- **Nombre e interfaz:** el mod pasa a llamarse SA:Together, con colores propios (gris oscuro con acento ámbar) y la interfaz completa en español, elegible en F9 junto a ruso e inglés.
- **Skins y animaciones:** skins propias con nombre y retrato, hasta 512 (antes 64), con buscador, favoritos y categorías (F4); rueda de gestos (F10) con 8 animaciones; opacidad del menú ajustable.
- **Archivos entre jugadores:** la skin propia de cada jugador se descarga sola en los demás juegos, sin reiniciar; se puede guardar o bajar el paquete del host. Al entrar se revisan los mods de modloader y se dice cuáles faltan.
- **Conexión:** reconexión automática durante 3 minutos al mismo lugar y con la misma vida, dinero y armas; panel de grupo; volumen y silencio de voz por jugador y ajustes generales de voz.
- **Vehículos personales (F5):** hasta 4 por jugador, con placa propia, tuneo y daños guardados, icono con el color del jugador y recuperación por $1000. Se guardan con gente adentro; el de quien sale queda abierto para todos (icono gris). Spawner libre si el host lo permite.
- **Aeronaves personales:** 2 espacios, hangares en Las Venturas y Verdant Meadows, zonas frente a los de Los Santos y San Fierro, y cualquier H para helicópteros; taller con los 128 colores y reparación; marcadores en las H de techo; paracaídas para quien sube a una aeronave.
- **Teletransportes:** `/goto x y [z]`, `/tpm` (punto marcado en el mapa) y `/tpq` (viajes rápidos); `/tp` y `/tphere` también hacia y desde interiores.
- **Desafíos `Contest`:** hasta 4 jugadores en baloncesto, casino, baile, lowriders, estadios, carreras y triatlones (el billar sigue siendo de dos).
- **Búsqueda compartida (`SharedWanted`):** el grupo sube al nivel de estrellas más alto de quien va en el mismo vehículo o está cerca.
- **Vida ambiental (`living-world`, 100 % local):** peatones con objetos y rutinas según la hora y el clima, ratas junto a la basura, bandadas de palomas y escenas en 7 bares (`BarLife`) con coches robables y represalias. Se ajusta en F9 (apagada, baja, media o alta).
- **Más:** locales con horario abiertos a cualquier hora durante la partida; estadísticas de la sesión de cada jugador en F2.
- **Distribución:** paquete para extraer en la carpeta del juego (GTA SA 1.0 US) con el cliente, el servidor, los recursos y las configuraciones predeterminadas, sin símbolos de depuración ni documentación interna.

### Problemas conocidos resueltos
- Crash de SA:COOP al cerrar el juego con una skin propia puesta (`0040F703` y `005D95CE`): ahora se liberan antes, en `CModelInfo::ShutDown`.
- Los modelos "bloqueados" (Tio Emilio, Jesse, Kobayashi y Tohru) se rechazaban; ahora se admiten sin modificar el archivo.
- `/tp` y `/tphere` se rechazaban cuando alguien estaba dentro de un edificio.
- El vehículo personal de quien salía se borraba con su dueño; ahora lo conserva la partida.
- Un coche borrado a propósito seguía en otros juegos si había un jugador al lado; ahora se borra en todos.

### Problemas conocidos
- Si el juego del host crashea y vuelve a crear la partida, el código de invitación cambia.
- La revisión de mods solo mira modloader, no lo instalado directamente en `gta3.img` o en las carpetas del juego.
- Las ratas y palomas no se pueden matar y cada juego tiene las suyas.
- No es compatible con servidores de SA:United.
- Siguen sin español los comentarios de `coop.ini` y `server.ini` y la consola del servidor.

## Base: SA:COOP 0.3.5 — 2026-12-04

Versión del proyecto original de la que parte el fork. Sus entregas anteriores (0.1.0 a 0.3.5) conservan sus etiquetas (`v0.1.0` … `v0.3.5`) y sus notas en el repositorio original.
