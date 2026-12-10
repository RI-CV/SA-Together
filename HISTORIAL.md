# Historial de SA:Together

Registro de versiones del mod y reglas para publicarlas. SA:Together es un fork de SA:COOP 0.3.5 para GTA San Andreas 1.0 US, con un máximo de 4 jugadores.

## Reglamento de Versionado y Releases (Merge a main)

Norma obligatoria: **cada merge hacia `main` en GitHub publica una versión nueva** con número `MAJOR.MINOR.PATCH`, y queda documentada aquí antes de cerrar el merge.

### Qué número sube

| Parte | Cuándo | Ejemplos |
|---|---|---|
| `MAJOR` (`X.0.0`) | Cambio incompatible en el protocolo de red (sube `kProtocolVersion`: el servidor rechaza a quien tenga otro), cambio de la arquitectura base o salto de generación del mod. | Mensajes que una versión anterior no puede ignorar; reestructurar las capas de `src/`. |
| `MINOR` (`1.X.0`) | Funciones jugables nuevas, módulos FSD nuevos o mejoras sustanciales que siguen siendo compatibles con la versión mayor actual. | Un sistema cooperativo nuevo, ampliar la vida ambiental, una ventana nueva o una mejora grande de F9. |
| `PATCH` (`1.0.X`) | Corrección de errores, ajustes de balance o coordenadas, estabilidad y mejoras menores sin funciones completas nuevas. | Arreglar un crash, mover un marcador, igualar una velocidad. |

Si un merge reúne cambios de varios tipos, manda el más alto. Al subir una parte, las de la derecha vuelven a 0 (1.2.3 → 1.3.0).

### Procedimiento en cada merge a `main`

1. **Número:** subir `COOP_VERSION_STR` en `src/common/config/version/Version.h`. Es el único lugar: de ahí lo toman F9, la capa de pantalla, los registros, `crash.log` y los datos de versión de `coop.asi`, `coop-server.exe` y `vorbisFile.dll` (`tools/build.py`). Si el cambio es `MAJOR` por el protocolo, subir también `kProtocolVersion` en el mismo archivo.
2. **Comprobar:** `py -3 tools/fsd_check.py`, `py -3 tools/spanish_check.py` y `py -3 tools/build.py dist`, sin avisos.
3. **Documentar en este archivo:** pasar la sección "Sin publicar" a la versión nueva, con su fecha y tipo, y con las dos secciones fijas:
   - **Novedades y cambios** (respecto a la versión anterior).
   - **Problemas conocidos resueltos** (errores corregidos y limitaciones superadas).
   Los problemas que siguen abiertos van aparte, en "Problemas conocidos".
4. **Etiqueta:** después del merge, en `main`: `git tag -a vX.Y.Z -m "SA:Together vX.Y.Z"` y `git push origin vX.Y.Z`. La versión 1.0.0 es la única con etiqueta corta (`v1.0`), de antes de esta norma.
5. **Release en GitHub:** la etiqueta la publica sola (`.github/workflows/build.yml`): "SA:Together vX.Y.Z", con `SA-Together-vX.Y.Z.zip` y la sección de esa versión de este archivo como texto (`tools/release_notes.py`). Sin esa sección, la release no se publica. El paquete sale limpio: solo archivos para el jugador, sin `.pdb`, documentación interna ni configuraciones de desarrollo. Revisar la release cuando termine.

## Sin publicar

### Novedades y cambios
- Las releases de GitHub se publican solas con cada etiqueta, con el nombre de SA:Together, el paquete `SA-Together-vX.Y.Z.zip` y el texto de su sección en este archivo. GitHub también revisa los textos en español.

### Problemas conocidos resueltos
- Cada etiqueta publicaba una release "SA:COOP" con las notas de SA:COOP 0.3.5 en ruso e inglés (pasó con `v1.0` y `v1.0.1`, corregidas a mano).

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
