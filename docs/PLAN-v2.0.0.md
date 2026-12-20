# Plan de la v2.0.0: SA:Together sobre SA:COOP 0.3.6

Redactado el 19-12-2026. Estado: **en curso, solo el lanzador (paso 2)**. Los demás pasos no se escriben hasta la orden explícita del autor de SA:Together.

## 1. Objetivo

Usar SA:COOP 0.3.6 como base nueva y poner encima todo lo que distingue a SA:Together 1.5.2. De la 0.3.6 se ganan la red, el cifrado, las misiones corregidas y la estabilidad. De SA:Together se conservan el contenido, el mundo vivo, el español y las funciones de su lanzador. El aspecto del lanzador pasa a ser el de la 0.3.6.

Es una versión `MAJOR` según el Reglamento de `HISTORIAL.md`: el protocolo de red pasa de 67 a 68, y las versiones 1.x no podrán conectarse con la 2.0.0.

### Punto de partida

| | |
|---|---|
| Origen común de los dos proyectos | `da08189`, justo después de SA:COOP 0.3.5 |
| SA:Together | 1.5.2, rama `merge-clean-main` (`4bd1d61`) |
| SA:COOP | `upstream/main` (`020fce8`): la 0.3.6 y un arreglo posterior de su lanzador |
| Conflictos en la fusión simulada | 34 archivos: 19 de código, 7 de los lanzadores y 8 de documentación y empaquetado |

La fusión se simuló sin compilar. Los conflictos son los que detecta git; los que no detecta están en el paso 5.

## 2. Decisiones

### Confirmadas

- La base es SA:COOP 0.3.6.
- Se conserva todo lo que hace el mundo más vivo.
- Se quita "Mods recomendados" del lanzador.
- Project2DFX pasa a ser experimental: fuera del menú normal, apagado en instalaciones nuevas y con una advertencia.
- El lanzador nuevo parte del de SA:COOP 0.3.6, por su estilo fiel al juego, y recibe las funciones del de SA:Together. Es lo primero que se programa (paso 2).
- El lanzador usa las fuentes y el arte del juego original, y permite agregar arte propio al menú.
- El lanzador detecta el problema de la pantalla ampliada y lo corrige con un clic.
- No hay soporte para Android: no se prueba ni se anuncia, y no limita los cambios de red. Los pocos avisos que trae la 0.3.6 para un anfitrión en el teléfono se dejan como están.
- El botón del mapa de pausa para ir a la marca queda para la 2.1.0 (paso 14).
- Las funciones con fallos o incompletas van a la subsección "Experimental", no a la pestaña Juego.

### Propuestas sin objeción (se aplican salvo aviso)

- Se mantiene el protocolo 68, pero con etiquetas de red propias: SA:Together no se conecta con SA:COOP (decidido el 20-12-2026).
- La lista de partidas abiertas es propia, separada de la de SA:COOP.
- El estado en Discord entra en la 2.0.0 con una aplicación propia (decidido el 20-12-2026). El enlace de invitación queda fuera: necesita una página web propia.
- Quien actualiza conserva lo que ya tenga en `coop.ini`, también Project2DFX encendido.

### Por decidir

Nada pendiente por ahora.

## 3. Reglas de trabajo

1. Todo se hace en una rama nueva. `main` y `merge-clean-main` no se tocan hasta que la versión esté probada.
2. No se publica nada (push, etiqueta o release) sin autorización.
3. Cada paso termina compilando y con un commit propio, para poder aislar un fallo. La excepción es la fusión, que es un solo commit (pasos 3 a 5).
4. Los commits van en español y sin línea de coautoría.
5. Criterio ante un conflicto:
   - **red, cifrado, seguridad y misiones:** manda la 0.3.6;
   - **nombre, interfaz, español, contenido propio:** manda SA:Together;
   - **lanzador:** queda el del paso 2;
   - **si los dos arreglan lo mismo:** queda un solo arreglo, según la tabla del paso 4.

---

# Parte A: v2.0.0

## Paso 1. Preparación

1. Comprobar si ya salió SA:COOP 0.3.7. Si salió, revisar sus cambios y usarla como base.
2. Guardar en un commit lo pendiente en la carpeta: la eliminación de "Mods recomendados" y este plan.
3. Dejar fuera del commit el archivo `.7z` suelto que hay en la raíz.
4. Crear la rama `v2.0.0` desde `upstream/main`.
5. Compilar la 0.3.6 sin cambios, para confirmar que las herramientas alcanzan. Trae librerías nuevas, entre ellas ZeroTier.

**Listo cuando:** la 0.3.6 original compila en este PC.

## Paso 2. Lanzador nuevo

**Estado (19-12-2026):** hechas la parte 1 (nombre, logotipo, español y letras que faltaban en las fuentes: 2.1 salvo lo que depende del paquete, y 2.2) y la parte 2 (funciones del fork, 2.3 salvo lo descartado, y ajuste de pantalla, 2.5), con la revisión de la navegación y del lugar de cada botón. Hecha también la parte 3, el arte propio (2.4). Falta la aprobación del autor de SA:Together.

Es lo primero que se programa. La base es el lanzador de SA:COOP 0.3.6, que imita el menú del juego: sus fuentes, colores, sonidos, fondos y personajes de las pantallas de carga. Encima se ponen las funciones del lanzador de SA:Together. Al final del paso se puede abrir y usar, aunque el mod todavía no esté fusionado.

### 2.1. Identidad

1. Nombre SA:Together en la ventana, el logotipo, el icono y los textos.
2. El archivo sigue llamándose `sa_together.exe`, y el paquete, `SA-Together-vX.Y.Z.zip`. El lanzador 1.5.2 busca esos nombres para actualizarse.
3. Las versiones se leen del GitHub de SA:Together, no del de SA:COOP.
4. Los datos siguen en `%LOCALAPPDATA%\SA-Together`. Se leen el idioma y la carpeta del juego que el usuario ya tenía, y se pasan al formato nuevo, que admite varias carpetas.
5. El registro de enlaces de invitación y las referencias a la web de SA:COOP se quitan (paso 7).

### 2.2. Español y fuentes del juego

1. **Ampliar las fuentes.** Las cuatro que trae (gótica, menú, texto y Pricedown) no tienen `á é í ó ú ü ñ ¿ ¡`. Se dibujan a partir de sus propias letras, para que mantengan el mismo estilo.
2. El lanzador solo distingue ruso e inglés, con los dos textos juntos en el código. Se agrega el español a todos y un selector de idioma en Opciones, que también cambia el del mod.
3. Revisar cada pantalla en los tres idiomas: el español suele ser más largo que el inglés.

### 2.3. Funciones de SA:Together que se incorporan

| Función | Dónde queda |
|---|---|
| Activar o desactivar SA:Together y jugar sin el mod | Pantalla "Jugar" |
| Skins propias: agregar, desactivar, borrar y ver en 3D | Pantalla nueva "Skins" |
| Otros mods: lista, activar, desactivar, agregar y borrar | Pantalla nueva "Mods" |
| Aviso de mods que chocan, con opción de apagarlos y jugar | "Mods" y antes de iniciar el juego |
| Instalar cualquier versión publicada, también una anterior | "Actualizaciones", con las advertencias de ahora |
| Instalar o renovar el cargador ASI | "Instalar" y "Ayuda" |
| Cerrar, minimizar o dejar abierto el lanzador al jugar | Ya lo tiene el nuevo, en Opciones |

Las pantallas nuevas usan los mismos controles que el resto: cruz como cursor, teclado, ratón y sonidos. El visor 3D se adapta para dibujarse dentro de ellas.

Se conservan las funciones que el lanzador de SA:COOP ya trae: crear partida, unirse, copias de las partidas guardadas, prueba de red, recopilación de registros, varias carpetas del juego, ajustes del mod e invitaciones por Steam. La lista de partidas abiertas queda oculta hasta tener el canal propio (paso 7).

### 2.4. Arte propio en el menú

1. En Opciones, un apartado **"Arte del menú"** con tres modos: **del juego** (por defecto), **mío** y **mezclado**.
2. "Agregar" copia el archivo a `%LOCALAPPDATA%\SA-Together\arte`, fuera de la carpeta del juego, para que una actualización no lo borre. Cada uso tiene su carpeta: `personajes`, `fondos` y `skins`. La carpeta decide dónde se ve la imagen, y otro botón la abre para poner archivos a mano. La página muestra el formato y las dimensiones que pide cada una. "Descargar arte original" copia en ellas las imágenes del lanzador, ocultas, para editarlas o usarlas de modelo.
3. Tres tipos de imagen:
   - **Personaje**, en la esquina inferior derecha: PNG con fondo transparente. Rota cada 15 segundos, como los originales.
   - **Fondo**, en la esquina superior derecha: JPG, PNG o BMP.
   - **Skins**, detrás del modelo del visor: JPG, PNG o BMP.
4. Cada imagen tiene vista previa, tamaño, posición y opciones para ocultarla o quitarla. Quitarla borra solo la copia, no el archivo original.
5. Una imagen dañada o demasiado grande se rechaza con un aviso y se usa la del juego. Nunca impide abrir el lanzador.
6. Lo que cada persona agrega se ve solo en su PC. Para que una imagen le aparezca a todo el mundo, se incluye en `src/launcher/res` y sale con la versión.
7. El visor de "Skins" lleva por defecto un fondo de **Grove Street**, detrás del modelo, con los bordes fundidos a negro. El arte actual del lanzador no tiene esa imagen: sale de una captura del juego.

### 2.5. Ajuste de pantalla con un clic

El error es `Cannot find 1920x1080x32 video mode`: con la pantalla ampliada en Windows (125 %, 150 %...), el juego busca un tamaño que no existe y no abre. Ocurrió y se corrigió en una copia limpia el 19-12-2026.

1. **Detectarlo:** la pantalla está ampliada y `gta_sa.exe` de la carpeta elegida no tiene el ajuste de compatibilidad `HIGHDPIAWARE`.
2. **Ofrecerlo** en la pantalla principal y antes de iniciar el juego:

   > **Tu pantalla está ampliada al 125 %.** El juego podría no abrir. ¿Activar el ajuste de compatibilidad? **[Corregir] [Ahora no]**

3. **Al aceptar**, se agrega `HIGHDPIAWARE` a ese `gta_sa.exe` en el registro del usuario, sin permisos de administrador. Si el archivo ya tenía otros ajustes, como `WINXPSP2`, se conservan.
4. "Ahora no" no vuelve a preguntar en esa carpeta. El ajuste se puede activar o quitar desde Ayuda.
5. Windows guarda el ajuste por ruta, así que se vuelve a comprobar si cambia la carpeta.

### 2.6. Comprobación

- Imágenes de todas las pantallas en español, inglés y ruso, en 1280x720, 1920x1080 y 2560x1080. El lanzador trae un modo para generarlas sin abrir la ventana (`--shot`).
- Pruebas con una carpeta de datos aparte (`SATOGETHER_LAUNCHER_DATA`), sin tocar la configuración real.
- Instalar, actualizar y volver a una versión anterior en una copia del juego, no en la instalación principal.

**Listo cuando:** el autor de SA:Together lo prueba y aprueba su aspecto.

## Paso 3. Fusión

Fusionar `merge-clean-main` dentro de la rama. Así git conserva los dos historiales y una versión futura de SA:COOP entrará solo con sus diferencias.

Estas partes propias están en archivos que la 0.3.6 no tiene y entran sin conflicto de texto:

- **Mundo vivo:** peatones con objetos y rutinas, ratas, palomas y escenas en bares (`living-world`, `assets/living`).
- **Vehículos y aeronaves personales**, con F5, placas, taller y aparición libre.
- **Skins compartidas** entre jugadores y revisión de mods al entrar.
- **Project2DFX**, estadísticas, búsqueda policial compartida, paracaídas y rueda de gestos.
- **Tabla de textos en español.**

## Paso 4. Resolver los conflictos

### Código del juego y del servidor (19 archivos)

| Zona | Archivos | Qué se hace |
|---|---|---|
| Protocolo y versión | `Protocol.h`, `Version.h` | Protocolo 68, nombre SA:Together y mensajes renumerados (paso 5) |
| Conexión | `NetClient.cpp`, `NatTraversal.cpp`, `Internet.cpp` | Queda la 0.3.6: cifrado, TCP, ZeroTier, Steam y cuatro servidores de aviso. Los registros, en inglés como en SA:Together |
| Sesión | `Session.cpp`, `Session.h` | Se unen: motivos de desconexión de la 0.3.6 y aviso de aparición libre de vehículos |
| Reconexión | `Flow.cpp` | Queda la de SA:Together: 3 minutos, mismo lugar, vida, dinero y armas. Se quita el reintento de 1 minuto y se suma "Volver al anfitrión" |
| Servidor | `Server.cpp` | Envío cifrado de la 0.3.6, más la lista de mods y los archivos de skins |
| Núcleo | `Core.cpp` | Se unen. El detector de cuelgues queda en 8 segundos y solo con el mod activo |
| Parches del motor | `Patches.cpp` | Quedan los dos: tareas y eventos (SA:Together) y la tabla de sectores de 500 a 2000 (0.3.6) |
| Jugadores | `Players.cpp` | `/tp` combinado: con el auto en exteriores, a pie hacia interiores y a la superficie del agua |
| Voz | `Voice.cpp`, `Voice.h` | Volumen por jugador de la 0.3.6, que no distorsiona sobre el 100 %. Se conserva la elección de micrófono y altavoces |
| Ventanas | `ConnectMenu.cpp`, `PlayersMenu.cpp`, `Widgets.cpp`, `Widgets.h` | F9 y F2 de SA:Together, con las opciones nuevas integradas. Queda un deslizador para cada tipo de valor |
| Ajustes | `Config.h` | Se unen las claves de los dos |

Además:

- Los volúmenes por jugador ya guardados (`[voice] players`) se convierten al formato nuevo.
- El `coop.ini` inicial de la 0.3.6 vive en otro archivo (`DefaultIni.cpp`). Ahí se pasan el español y las claves propias.
- "Prohibir trucos" pasa a afectar también al anfitrión, como en la 0.3.6.

### Lanzador (7 archivos)

Queda el lanzador hecho en el paso 2. Al fusionar se retiran los archivos del lanzador viejo de SA:Together: si conviven, `tools/build.py` compilaría los dos en un mismo programa. Antes de quitarlos se comprueba que cada función de la tabla 2.3 ya esté en el nuevo.

### Documentación y empaquetado (8 archivos)

- `README.md` y `docs/ARCHITECTURE.md`: versión en español, con lo nuevo de la 0.3.6.
- `README.ru.md` y `.github/release-notes.md`: siguen eliminados.
- `install.bat`, instrucciones, `build.yml` y `tools/build.py`: nombres de SA:Together, con las librerías nuevas.

## Paso 5. Arreglar los choques que git no detecta

1. **Mensaje 37 repetido.** En la 0.3.6 es el intercambio de claves (`S_KEX`) y en SA:Together la lista de mods (`S_MODS`). Los mensajes propios pasan a números alejados de los que usa SA:COOP, para que una versión futura no vuelva a chocar. Antes se comprueba que estén libres:

   | Grupo | Hoy | Propuesta |
   |---|---|---|
   | Cliente a servidor | 13, 14 | 18, 19 |
   | Servidor a cliente | 37, 38 | 60, 61 |
   | Entre jugadores | 191 a 195 | 240 a 244 |

2. **Lista de mods sin cifrar.** `SendMods` la enviaría en claro y el juego la descartaría. Pasa al envío cifrado. Se revisan todos los demás envíos del servidor.
3. **Archivos de skins.** Su reenvío a un solo jugador se adapta al cifrado por conexión.
4. **Cierre del servidor.** Se adopta el código 2 de la 0.3.6; en SA:Together el 1 significaba eso, y en SA:COOP significa que un jugador se fue.
5. **Idioma.** La 0.3.6 solo distingue ruso e inglés. Se adaptan sus textos, la lista de partidas y los mensajes del servidor al español.
6. **Skins propias.** Los dos arreglan los modelos "bloqueados" y el fallo al cerrar el juego. Se deja un solo camino y se prueba el cierre.
7. **Servicios de SA:COOP.** Se quitan o cambian las referencias a su web, su lista de partidas y su aplicación de Discord.

**Listo cuando:** todo compila y pasan `fsd_check`, `spanish_check` y `build.py dist`.

## Paso 6. Corregir los fallos conocidos de la 0.3.6

| Fallo | Qué ocurre | Arreglo |
|---|---|---|
| #218 | Rechaza partidas con más de 560 artículos de tienda, algo que pasa con mods | Corregir el límite para que acepte esas partidas, sin quitar la protección |
| #217 | Con GInput y `ControlsSet=2`, los demás no ven ni oyen los disparos a pie | Enviar la acción del jugador, no el botón físico |
| #219 | La barra de vida trata 100 como el máximo, aunque pueda llegar a 176 | Usar la vida máxima real, también en el panel de grupo de SA:Together. Lo mismo con el chaleco |

Si la 0.3.7 ya los trae, se usan los arreglos de su autor.

## Paso 7. Conexión y partidas abiertas

1. Comprobar el orden de los caminos: directo, TCP, ZeroTier y, al final, el retransmisor si el anfitrión configuró uno.
2. Activar la invitación por Steam. Mientras se juega, Steam muestra "Spacewar"; se indica en el README y se puede apagar.
3. Poner la lista de partidas abiertas en F9, en un canal propio. Viene apagada: el anfitrión elige aparecer. Publica su apodo, la misión, la cantidad de jugadores y el idioma.
4. Ocultar el enlace de invitación (el estado en Discord vuelve con la aplicación propia).

## Paso 8. Subsección "Experimental" en F9

1. Al final de los ajustes, una línea pequeña y gris, "Experimental", plegada por defecto.
2. Al abrirla se ve siempre esta advertencia, sin ventanas que aceptar:

   > **Funciones experimentales.** Pueden causar parpadeos, bajones de rendimiento o cierres del juego. Si notas problemas, apágalas aquí.

3. Dentro va Project2DFX: interruptor, distancia de visión y alcance de las luces. Esos controles desaparecen de la pestaña Juego.
4. En instalaciones nuevas viene apagado (`project2dfx_enabled = 0`). Quien actualiza conserva su valor.
5. Regla para el futuro: una función con fallos o incompleta empieza aquí y pasa al menú normal cuando esté probada y estable.

## Paso 9. Textos

- Traducir unos 90 textos nuevos del juego.
- Agregar los textos propios nuevos en español, inglés y ruso.
- Revisar que los textos largos quepan en F9 y F2.

## Paso 10. Documentación y paquete

1. `HISTORIAL.md`: sección 2.0.0 con novedades, problemas resueltos y problemas conocidos.
2. `README.md`: conexión, Steam, partidas abiertas, "Experimental" y el aviso de que 1.x y 2.0.0 no se conectan entre sí.
3. `docs/ARCHITECTURE.md`: cifrado, caminos de conexión y mensajes renumerados.
4. Licencias en el paquete: ZeroTier (MPL 2.0, con enlace a su código), Steamworks y las demás librerías nuevas.
5. Confirmar que el `.zip` no lleva símbolos ni documentación interna, incluido este plan.

## Paso 11. Pruebas

### Automáticas

- `py -3 tools/fsd_check.py`
- `py -3 tools/spanish_check.py`
- `py -3 tools/build.py dist`, sin avisos

Las pruebas que menciona el autor de SA:COOP no están en su repositorio, así que no se pueden ejecutar aquí.

### En el juego, con dos jugadores

| Área | Qué comprobar |
|---|---|
| Arranque y cierre | Abrir, cargar, guardar y cerrar, también con una skin propia puesta |
| Conexión | Red local, código por internet y Steam |
| Reconexión | Cortar la red y volver al mismo lugar con vida, dinero y armas |
| Servidor | Contraseña, versión incompatible y cierre del anfitrión |
| Mods y skins | Aviso de mods faltantes y descarga de skins, ya cifrados |
| Vehículos | Personales, placas, hangares, tuneo, nitro y caja de las pickups |
| Teletransporte | `/tp` con auto, a interiores y al agua; `/tpm`, `/tpq` y `/goto` |
| Mundo vivo | Peatones, ratas, palomas y los 7 bares, con el anfitrión y con el invitado |
| Interfaz | F2, F4, F5, F9, F10, voz y los tres idiomas |
| Lanzador | Instalar, actualizar desde la 1.5.2, jugar con y sin el mod, skins, mods y arte propio |
| Pantalla ampliada | Con Windows al 125 %: aparece el aviso, se corrige con un clic y el juego abre |
| Experimental | Apagado en instalación nueva; encendido conservado al actualizar |
| Misiones | Dam and Blast, Catalyst, Vertical Bird, Up Up and Away, Amphibious Assault, Da Nang Thang y Mike Toreno |
| Partidas con mods | Una partida con mods de mapa o de tiendas |
| Más jugadores | Desafío de 3 o 4, si hay gente para probarlo |
| Compatibilidad | SA:COOP 0.3.6 y SA:Together no se conectan entre sí, en ninguno de los dos sentidos |

Project2DFX puede seguir con fallos sin frenar la versión. Un cierre del juego, una partida dañada o una pérdida de progreso sí la frenan.

## Paso 12. Publicación

Solo con autorización, después de las pruebas:

1. Subir la versión a 2.0.0 en `Version.h`.
2. Repetir las comprobaciones y revisar el README.
3. Fusionar a `main`.
4. Crear la etiqueta `v2.0.0` y subir **solo esa** (`git push origin v2.0.0`, nunca `--tags`).
5. Revisar la release: `SA-Together-v2.0.0.zip`, `sa_together.exe` y sus notas.
6. Actualizar una instalación 1.5.2 desde el lanzador y comprobar que conserva `coop.ini`, skins y partidas.

Todos los jugadores deben actualizar a la vez.

---

# Parte B: después de la 2.0.0

## Paso 13. v2.0.x: detalles

De lo aprobado para la 1.5.3:

- Listas de objetos visibles ampliadas a 4000 y freno sobre la distancia total, para el parpadeo.
- El control "objetos en pantalla" va a "Experimental". La pestaña "Gráficos" no se crea por ahora, porque todo su contenido es de Project2DFX.

## Paso 14. v2.1.0: mundo más lejano y más poblado

Lo planeado para la 1.6.0, probando cada punto por separado:

1. Más distancia de los modelos lejanos.
2. Precarga de modelos cerca del límite.
3. Aparición más gradual de los objetos.
4. Distancia de detalle, solo si hace falta: es la principal sospechosa del parpadeo.
5. Autos y peatones visibles desde más lejos, y controles de densidad en F9.
6. Ampliación de los límites de peatones y vehículos.

Además, un botón en el mapa de pausa para ir a la marca, que endereza el auto y acomoda la cámara. `/tpm` sigue funcionando.

Lo que falle o quede a medias va a "Experimental".

## Paso 15. Sin fecha

- **Enlace de invitación:** requiere una página web propia y un tipo de enlace distinto del de SA:COOP.

---

# Riesgos

| Riesgo | Cómo se reduce |
|---|---|
| Algo se fusiona sin conflicto, pero falla en el juego | Lista del paso 5, revisión de los envíos del servidor y pruebas con dos jugadores |
| La revisión de partidas de la 0.3.6 rechaza otras partidas con mods | Arreglo del #218 y prueba con partidas modificadas |
| Las funciones nuevas de SA:COOP chocan con los vehículos personales | Probar juntos tuneo, nitro, imán y vehículos personales |
| Sale la 0.3.7 a mitad del trabajo | La fusión conserva el historial: se incorpora solo la diferencia |
| La 1.5.2 no puede actualizarse al lanzador nuevo | Mismos nombres de archivo y prueba de actualización real antes de publicar |
| Los textos en español no caben o salen sin acentos | Fuentes ampliadas e imágenes de cada pantalla en los tres idiomas |
| La fusión no resulta estable | `main` sigue en la 1.5.2 y la rama se puede descartar |

# Cómo empezar

El trabajo arranca con el paso 1 cuando el autor de SA:Together lo indique explícitamente.
