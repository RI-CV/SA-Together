# Arquitectura de SA:Together

Este documento describe cómo está construido SA:Together 2.0 (protocolo 68): los programas que lo forman, cómo se
comunican, quién decide qué en el mundo compartido y dónde está cada cosa en `src/`. Está pensado para quien va a
modificar el código. Lo que el mod hace para el jugador está en el [README](../README.md) y en [FORK.md](FORK.md).

Los nombres de archivos, mensajes y constantes que se citan aquí existen en el código; si algo de este documento no
coincide con el código, el código manda.

## Índice

1. [Resumen](#1-resumen)
2. [Programas y estructura del código](#2-programas-y-estructura-del-código)
3. [Compilación](#3-compilación)
4. [Red](#4-red)
5. [Protocolo](#5-protocolo)
6. [Servidor](#6-servidor)
7. [Cliente](#7-cliente)
8. [Modelo de autoridad y sincronización](#8-modelo-de-autoridad-y-sincronización)
9. [Historia, mundo y progreso](#9-historia-mundo-y-progreso)
10. [Acceso al motor](#10-acceso-al-motor)
11. [Interfaz](#11-interfaz)
12. [Chat de voz](#12-chat-de-voz)
13. [Mods de los jugadores](#13-mods-de-los-jugadores)
14. [Configuración y archivos](#14-configuración-y-archivos)
15. [Diagnóstico](#15-diagnóstico)
16. [Límites de la arquitectura](#16-límites-de-la-arquitectura)

---

## 1. Resumen

| Parámetro | Valor |
|---|---|
| Juego | GTA San Andreas 1.0 US (`gta_sa.exe`, se comprueba la firma en `0x82457C`) |
| Lenguaje | C++ (llvm-mingw, i686) y Python para las herramientas |
| Plataforma | Windows de 32 bits: cliente, servidor y cargador |
| Transporte | [ENet](http://enet.bespin.org) sobre UDP, 4 canales, con los paquetes cifrados por conexión |
| Hooks | [MinHook](https://github.com/TsudaKageyu/minhook) y redirección de llamadas `call rel32` |
| Interfaz | Renderizador 2D propio sobre `IDirect3DDevice9`, con fuentes rasterizadas por GDI |
| Voz | WinMM, 16 kHz mono, IMA ADPCM |
| Jugadores | 2 a 4 (`proto::kMaxPlayers = 4`) |
| Puerto por defecto | 7788, UDP y TCP (`kDefaultPort`) |
| Versión del protocolo | `kProtocolVersion` en `src/common/config/version/Version.h` |

La idea central: **el juego del host es el dueño de la historia**. Su partida guardada es el mundo de todos, y solo
en su juego corren las misiones de `main.scm`. El servidor no ejecuta GTA: acepta conexiones, guarda la partida del
host y los perfiles de los compañeros, y retransmite los mensajes de juego sin leerlos. Cada juego simula lo que le
pertenece (su jugador, los peatones y vehículos que creó) y muestra copias, llamadas *espejos*, de lo que pertenece a
los demás.

---

## 2. Programas y estructura del código

El repositorio produce cuatro programas:

| Programa | Origen | Qué es |
|---|---|---|
| `coop.asi` (`coop.dll` al compilar) | `src/client` | El cliente. Lo carga un cargador ASI dentro de `gta_sa.exe` |
| `coop-server.exe` | `src/server` | El servidor. Lo lanza el juego del host al crear la partida |
| `sa_together.exe` | `src/launcher` | El lanzador e instalador. No comparte proceso con el juego: lee y escribe `coop.ini` |
| `vorbisFile.dll` | `src/loader` | Cargador ASI mínimo para un juego sin cargador; reenvía las funciones reales a `vorbisHooked.dll` |

El código sigue Feature-Sliced Design. Cada programa es una aplicación con las capas
`app > pages > widgets > features > entities > shared`. Un archivo solo incluye capas inferiores, su propia porción
(*slice*) o `src/common`. `tools/fsd_check.py` revisa estas reglas y la CI falla si se rompen.

```
src/
├── common/                    código de los cuatro programas (solo se incluye a sí mismo)
│   ├── api/protocol/          Protocol.h: canales, ids de mensaje, Hello y Welcome
│   ├── api/net/               ENet: MTU, límites de paquetes, envío por canal
│   ├── api/net/Kex.h          intercambio de claves de cada conexión
│   ├── api/nat-traversal/     UPnP, STUN, códigos de invitación, canal de señalización, TCP y ZeroTier
│   ├── api/lobby/             lista de partidas abiertas y solicitudes para entrar; hosts favoritos
│   │                          (`Favorites`, `favorites.ini`, común al lanzador y a F9); identidad
│   │                          permanente del host (`HostIdentity`, `host_identity.ini`, `server_id`);
│   │                          pase de amigo, anuncios privados cifrados (`satogether-private-1`),
│   │                          solicitudes firmadas, confianza y `bloqueados.ini` (2.0.3)
│   ├── config/version/        nombre, versión, versión del protocolo, puerto, tamaño del exe
│   └── lib/                   buffer (Writer/Reader), ini, log, util, crypto, shared-data
│                              (carpeta y bloqueo de los archivos comunes al lanzador y al juego),
│                              secret (DPAPI), release-sign (lista firmada de una release, SHA-256),
│                              rw-check (revisión de .dff y .txd antes del lector de RenderWare)
│
├── server/
│   ├── app/entry/             main.cpp: argumentos, server.ini, carpeta de datos
│   ├── app/server/            Server: conexiones, jugadores, mundo, perfiles, comandos, retransmisión
│   ├── features/internet/     UPnP, STUN, código de invitación, perforación de NAT
│   ├── shared/api/tcp-gate/   amigos que entran por TCP
│   ├── shared/api/zt-gate/    amigos que entran por ZeroTier
│   └── shared/api/turn-relay/ cliente TURN para amigos detrás de cualquier NAT
│
├── loader/app/entry/          vorbisFile.dll
│
└── client/
    ├── app/
    │   ├── entry/             DllMain
    │   ├── core/              Init, hooks de cuadro, módulos, teclas, chat, instantánea del mundo
    │   ├── patches/           parches del motor para el modo cooperativo
    │   ├── crash-handler/     crash.log y detector de bloqueos
    │   └── diagnostics/       registro detallado del arranque (verbose_log)
    ├── pages/                 connect-menu, la ventana F9
    ├── widgets/               pestañas de F9: players-menu, skins-menu, vehicles-menu (con la
    │                          pregunta del garaje), anims-menu (y la rueda F10); overlay (avisos y
    │                          preguntas en pantalla), party (lista de jugadores)
    ├── features/              una carpeta por función; la más grande es story/ (misiones, cinemáticas,
    │                          carreras, billar, desafíos, trabajos secundarios...)
    ├── entities/              session (flujo de la partida), player, vehicle, ped, personal-car, skin,
    │                          mission, profile, mods
    └── shared/
        ├── api/net-client/    hilo de ENet del cliente
        ├── api/net-session/   Session: conexión, handshake, lista de jugadores, enrutado de mensajes
        ├── game/              tipos y direcciones del motor, Script (opcodes), animaciones
        ├── lib/               Core.h (interfaz Module), memory (hooks), firewall
        ├── ui/                renderer, chat, input, widgets
        └── config/            coop.ini y textos en español (Spanish.cpp)
```

`third_party/` contiene ENet, MinHook y Font Awesome. `tools/re/` tiene scripts de ingeniería inversa (desensamblado de
SCM, lista de misiones, referencias cruzadas, símbolos) que no forman parte de la compilación.

---

## 3. Compilación

```
powershell -ExecutionPolicy Bypass -File tools/get-toolchain.ps1   # descarga llvm-mingw en toolchain/
python tools/build.py              # coop.dll, coop-server.exe, vorbisFile.dll y sa_together.exe en build/release/bin
python tools/build.py client       # solo el cliente
python tools/build.py --debug      # -O0
python tools/build.py dist         # además arma el paquete en dist/
python tools/build.py --with DIR   # compila también los .cpp de DIR dentro de coop.dll (el bot de pruebas)
python tools/fsd_check.py          # reglas de capas
python tools/i18n_check.py         # cada texto del juego tiene su versión en inglés
python tools/spanish_check.py      # cada texto tiene su versión en español
```

`build.py` compila sin sistema de proyectos: define los grupos de fuentes (ENet, MinHook, common, cada programa) y
llama a `i686-w64-mingw32-clang++` en paralelo. La versión del recurso de Windows sale de `COOP_VERSION_STR`.

`.github/workflows/build.yml` corre en `windows-latest` en cada push a `main` y en cada pull request: descarga el
compilador, revisa las capas, las traducciones y los textos en español, arma el paquete y lo guarda como artefacto.
Una etiqueta `v*` publica la release "SA:Together vX.Y.Z" con `SA-Together-vX.Y.Z.zip` y, como texto, la sección de
esa versión en `HISTORIAL.md` (`tools/release_notes.py`). Sin esa sección la release no se publica.

Los textos se escriben en ruso en el código, como en el SA:COOP original, con su versión en inglés al lado
(`TR(ruso, inglés)`); `shared/config/Spanish.cpp` agrega el español.

---

## 4. Red

### Topología

```
   juego del host ──┐
   (coop.asi)       │   ENet/UDP
                    ├──────────────►  coop-server.exe  (en el PC del host)
   compañero 1 ─────┤                 · handshake, lista de jugadores, chat, comandos
   compañero 2 ─────┤                 · guarda el mundo del host y los perfiles
   compañero 3 ─────┘                 · retransmite los mensajes de juego sin leerlos
```

El juego del host lanza `coop-server.exe` sin ventana (`entities/session/Flow.cpp`) con su apodo, una clave de host
(`--host-token`) y la partida elegida (`--world`), y luego se conecta a él como un cliente más. Cuando el host cierra
su juego, el servidor se detiene y desconecta a todos con `kByeServerStops`; los compañeros no intentan reconectarse.

### Canales

| Canal | Entrega | Uso |
|---|---|---|
| `CH_RELIABLE` (0) | confiable, ordenado | eventos |
| `CH_STATE` (1) | no confiable, secuenciado | posiciones y estados frecuentes |
| `CH_VOICE` (2) | no confiable | voz |
| `CH_BULK` (3) | confiable, ordenado | transferencias: el mundo, las skins propias |

El servidor no reenvía estados de `CH_STATE` a un jugador que todavía carga o está en el menú: llegarían viejos todos
juntos. La voz sí se reenvía.

### Límites del transporte (`common/api/net/Net.h`)

- MTU de 1200 bytes; 576 a través de un relé TURN o con un host en un teléfono. Los datagramas grandes se perdían en
  algunas líneas (VPN, redes móviles, routers que descartan fragmentos) y la conexión moría.
- Paquete máximo de 256 KB y 4 MB en espera por destinatario. El mundo viaja en trozos de 16 KB (`kWorldChunk`).
- En el servidor, un jugador que retransmite más de 8 MB en 10 s es expulsado; los archivos de skins tienen su propio
  límite de 64 MB.

### Internet sin VPN

`common/api/nat-traversal` y `server/features/internet` combinan, en este orden de preferencia:

1. **UPnP IGD**: el servidor abre su puerto en el router (SSDP y SOAP, sin bibliotecas externas).
2. **STUN** a través del propio socket de ENet, para conocer la dirección pública.
3. **Código de invitación** (`XXXXX-XXXXX-XXXXX-XXXXX`) con la dirección pública del host. El servidor lo manda al
   host con `S_INVITE` y la ventana F9 lo muestra. No se escribe en el log, porque los jugadores publican sus logs.
4. **Perforación de NAT**: el compañero anuncia su dirección en un canal de señalización HTTP compatible con ntfy, y
   el servidor le envía paquetes para abrir el camino.
5. **TCP** por el mismo puerto (`tcp-gate`), para cuando las respuestas UDP del host no llegan.
6. **ZeroTier** integrado (`zt-gate`): si no hay un camino directo, la partida pasa por sus servidores.
7. **Relé TURN** opcional (`turn` en `server.ini`, RFC 8656 parcial): cada amigo recibe un socket local que habla con
   el puerto del juego, así que ENet lo ve como un par normal.

TCP, ZeroTier y TURN dan a cada amigo un socket local propio hacia el puerto del juego, así que el resto del servidor no
los distingue. Las invitaciones por Steam (`features/steam-join`) usan la mensajería de Steam del mismo modo. La lista de
partidas abiertas usa su propio tema en los servidores ntfy (`lobby::kTopic`).

Al crear la partida, el cliente revisa el Firewall de Windows (`shared/lib/firewall`) y pide permiso para permitir
`coop-server.exe` si hace falta.

---

## 5. Protocolo

`src/common/api/protocol/Protocol.h` es la referencia del protocolo: cada id de mensaje lleva un comentario con el
formato de su contenido.

### Formato

Cada paquete de ENet empieza con un byte de id de mensaje. Los datos se escriben con `Writer` y se leen con `Reader`
(`common/lib/buffer/Buffer.h`).

- **Ids menores que 64: mensajes de servicio.** Los procesa el propio servidor. `C_*` van del cliente al servidor y
  `S_*` del servidor al cliente.
- **Ids de 64 en adelante: mensajes de juego (`G_*`).** El cliente envía `[id][datos]` y el servidor los reenvía a
  los demás como `[id][u8 remitente][datos]`, sin leer los datos. Solo `G_SKIN_FILES` lleva un destinatario que el
  servidor respeta.

Como el servidor no interpreta los mensajes de juego, agregar uno nuevo solo requiere cambiar los clientes. Varios
mensajes se agregaron sin subir la versión del protocolo porque un cliente que no los conoce los ignora y se comporta
como antes (los comentarios lo indican: *"no new protocol version"*).

### Handshake

1. Intercambio de claves (`common/api/net/Kex.h`): el primer paquete del cliente es un `C_HELLO` sin cifrar con la versión
   del protocolo y su clave pública; el servidor responde `S_KEX` con la suya. Si el cliente llegó con un código de
   invitación, el servidor demuestra además que lo conoce. Desde ahí, cada paquete va cifrado en las dos direcciones.
2. El cliente envía, ya cifrado, otro `C_HELLO` (`proto::Hello`): versión del protocolo, versión del mod, apodo, contraseña, clave de
   host (solo el juego que lanzó el servidor la conoce) y el tamaño de su `gta_sa.exe`.
3. El servidor responde `S_REJECT` (versión distinta, contraseña, sala llena, apodo en uso) o `S_WELCOME`
   (`proto::Welcome`): el id del jugador, el id del host, el mensaje de bienvenida, si hay mundo disponible, los demás
   jugadores y las opciones que eligió el host (fuego amigo, teletransporte, vida compartida, trucos, spawner de
   vehículos). El spawner lo puede cambiar el host durante la partida: `C_VEHICLE_SPAWNER` al servidor, que lo
   guarda para los `S_WELCOME` siguientes y lo reparte a todos con `S_VEHICLE_SPAWNER`. Las versiones anteriores a
   1.1.0 ignoran los dos mensajes.
4. Un compañero recibe `S_MODS` (los mods del host), luego su perfil (`S_PROFILE`) y después el mundo
   (`S_WORLD_BEGIN`, `S_WORLD_CHUNK`..., `S_WORLD_END`, con CRC).

`S_MODS` es el mensaje 39 desde la 2.0.0; en la 1.x era el 37, que la 0.3.6 usa para `S_KEX`.

Tres contraseñas incorrectas seguidas desde la misma dirección la bloquean un minuto.

### Grupos de mensajes de juego

| Grupo | Ids | Ejemplos |
|---|---|---|
| Jugador | 64–79 | `G_PLAYER_ONFOOT`, `G_PLAYER_DRIVER` y `G_PLAYER_PASSENGER` (estado, no confiables), `G_PLAYER_LOOK`, `G_PLAYER_STATS`, `G_PLAYER_WEAPONS`, `G_DAMAGE`, `G_EXPLOSION`, `G_PROJECTILE` |
| Vehículos y peatones | 80–95 | `G_VEH_CREATE`, `G_VEH_SYNC`, `G_VEH_OWNER`, `G_VEH_HANDOVER`, `G_PED_CREATE`, `G_PED_SYNC`, `G_PED_OWNER`, `G_RESYNC` |
| Objetos y mundo | 100–111, 138, 142 | `G_OBJ_*`, `G_PICKUP_*`, `G_FIRE`, `G_ZONE`, `G_ENEX`, `G_WORLD_STATE`, `G_WANTED`, `G_WORLD_OBJ`, `G_TRAIN` |
| Misión del host | 120–137, 143–172 | `G_MISSION_START/END`, `G_TEXT`, `G_BLIP`, `G_MARKER`, `G_CUTSCENE`, `G_SCRIPT_VARS`, `G_MISSION_REWARD`, `G_MISSION_POLICY`, `G_SCENE_CAM`, `G_IPL`, `G_MAP_EDIT` |
| Actividades | 155–162, 174–182 | `G_SIDE`, `G_SIDE_DONE`, `G_GANG_WAR`, `G_TURF_WAR`, `G_BEAT`, `G_CONTEST`, `G_POOL`, `G_RACE`, `G_RC`, `G_RADIO` |
| Jugadores entre sí | 133, 173, 176–178, 182 | `G_WAYPOINT`, `G_MARK_COLOUR`, `G_TP_ASK`, `G_MONEY`, `G_WEAPON_GIFT`, `G_EMOTE` |
| Propios del fork | 183–195 | `G_HOST_LOADED`, `G_HOST_VARS`, `G_KNOCK_OFF`, `G_SKIN_FILES`, `G_PERSONAL_CAR`, `G_ORPHAN_CAR`, `G_SESSION_STATS` |
| Voz | 200 | `G_VOICE` |

### Compatibilidad

`Welcome::Read` lee los campos agregados después solo si quedan bytes (`r.Remaining()`), así que un cliente nuevo
entiende la bienvenida de un servidor anterior. Cualquier cambio incompatible exige subir `kProtocolVersion`; el
servidor rechaza a un cliente de otra versión durante el handshake.

---

## 6. Servidor

`src/server/app/server/Server.cpp`. Un único hilo de red atiende ENet; la consola encola sus comandos y ese hilo los
ejecuta.

**Configuración.** `server.ini` y los argumentos de línea de comandos (que tienen prioridad): nombre, puerto,
contraseña, `max_players` (2 a 4), host reservado, mensaje de bienvenida, `friendly_fire`, `partner_teleport`,
`shared_life`, `partner_cheats`, `vehicle_spawner`, `internet` y `turn`.

**Jugadores.** Hay `kMaxPlayers + 1` espacios: el último solo recibe una conexión hasta su `C_HELLO`, para que un
jugador que vuelve tras un crash entre aunque su conexión anterior aún ocupe un lugar hasta que ENet la dé por
perdida.

**Rol de host.** Lo tiene quien presenta la clave de host, o el apodo reservado. `EnsureHost()` asigna el rol al
primer jugador conectado solo si no hay host reservado; con un host reservado, el rol espera a que vuelva. En la
práctica el servidor corre en el PC del host y se detiene con él, así que hoy no existe migración de host.

**Mundo.** El host sube su partida en trozos (`C_WORLD_BEGIN/CHUNK/END`). El servidor la guarda en memoria y en
`world\world.b`, y la envía a cada compañero que la pide. Si el host no puede guardar en ese momento (está en una
misión o en un vehículo), responde `C_WORLD_KEEP` y el servidor envía la última que tiene. `C_WORLD_NEWGAME` y
`C_WORLD_FOLLOW` cubren el prólogo de una partida nueva, que todavía no se puede guardar.

**Perfiles.** Cada compañero tiene un perfil opaco para el servidor (`C_PROFILE_SAVE`), guardado por apodo y por
partida del host (`C_GAME_ID`): otra partida del host trae los perfiles de esa partida. Un hilo aparte escribe los
perfiles en disco.

**Comandos.** `/help`, `/players`, `/pm`, `/me` para todos; `/kick` y `/say` solo para el host. `/tp`, `/tphere`,
`/goto`, `/tpm` y `/tpq` los procesa el cliente.

**Registro.** `server.log` anota las conexiones, las causas de cada desconexión (con el estado de ENet en ese
momento) y cada 30 s el tráfico enviado a cada jugador.

El servidor solo compila para Windows: usa la API de Windows para la consola, los archivos y la prueba de audio.

---

## 7. Cliente

### Arranque

`DllMain` llama a `core::Init` (`app/core/Core.cpp`), que:

1. Lee o crea `coop\coop.ini` y abre `coop\coop.log`.
2. Se desactiva si el juego lo inició SA-MP u open.mp.
3. Cierra el juego con un aviso si el mod está dentro de `modloader\`.
4. Instala el manejador de crashes y el detector de bloqueos.
5. Comprueba que el ejecutable sea 1.0 US; si no lo es, avisa y no hace nada más.
6. Inicializa MinHook, aplica los parches del motor (`app/patches`) e instala los hooks de cuadro.
7. Llama a `OnInstallHooks()` de cada módulo y conecta los eventos de `Session` con los módulos y con el flujo de la
   partida.

La conexión automática (para pruebas) espera al primer cuadro del menú principal, porque dentro de `DllMain` todavía no
existen la carpeta de usuario ni la red.

### Módulos

Casi todo el cliente son módulos: clases derivadas de `Module` (`shared/lib/core/Core.h`) que se registran solas.
Todos sus métodos corren en el hilo del juego:

| Método | Cuándo |
|---|---|
| `OnInstallHooks` | una vez, al arrancar |
| `OnSessionStart` / `OnSessionEnd` | al completar el handshake / al desconectarse |
| `OnPeerJoin` / `OnPeerLeave` / `OnPeerResync` / `OnHostChanged` | cambios en los demás jugadores |
| `OnGameStarted` / `OnGameShutdown` / `OnGameExit` | una partida queda jugable / se descarga / el juego se cierra |
| `OnPreProcess` / `OnPostProcess` | antes y después de `CGame::Process` |
| `OnFrame` | cada cuadro, también en los menús |
| `OnRender` | al dibujar la interfaz |
| `OnCommand` | un comando de chat local |

Los mensajes de red llegan a los módulos por `Session::SetHandler(id, función)`.

### Cuadro

Los hooks de cuadro redirigen llamadas de `Idle` y `FrontendIdle`. En cada cuadro: `CommonFrame()` procesa la red,
luego corre `OnPreProcess` de cada módulo, el `CGame::Process` del juego y `OnPostProcess`. Un cuadro de más de medio
segundo queda en el log con el módulo que más tardó.

### Red del cliente

`NetClient` (`shared/api/net-client`) corre ENet en su propio hilo: el juego encola lo que envía y una vez por cuadro
recoge lo recibido, así que la latencia nunca detiene el dibujo. `Session` (`shared/api/net-session`) hace el
handshake, mantiene la lista de jugadores, recibe el mundo y entrega cada mensaje a su handler.

### Flujo de la partida

`entities/session/Flow.cpp` lleva las fases `Idle → StartingServer → Connecting → WaitingWorld → LoadingWorld →
Playing`, más `Reconnecting`. Si se corta la conexión, el cliente reintenta solo durante 3 minutos y vuelve al mismo
lugar con la misma vida, dinero y armas (`SavedSpot`).

El compañero carga el mundo del host desde una ranura redirigida: el hook de `C_PcSave::GenerateGameFilename` hace
que la ranura 8 del juego (`kRedirectSlot = 7`) apunte a la copia local del mundo.

---

## 8. Modelo de autoridad y sincronización

### Quién decide qué

| Qué | Quién decide |
|---|---|
| Misiones de la historia, variables globales de `main.scm`, recompensas | el juego del host |
| Hora, clima, gravedad (`G_WORLD_STATE`) | el host |
| El jugador de cada uno: posición, vida, armas, aspecto, estadísticas | su propio juego |
| Peatones y vehículos | el juego que los creó (su *dueño*), con traspaso posible |
| El daño a una entidad | el dueño de la víctima (`G_DAMAGE` se dirige a él) |
| Expulsiones y opciones de la partida | el host, a través del servidor |

No hay validación central: el servidor no sabe nada del estado del juego. Cada cliente confía en lo que le envían los
demás.

### Jugadores remotos

Cada jugador remoto es un `CPlayerPed` real en el juego local (`entities/player/Players.cpp`), no un peatón común:
hace falta para la ropa, la grasa y el músculo y las animaciones propias del jugador. Se maneja con el control y la
cámara que envía su dueño, mediante cambio de contexto. Los estados `G_PLAYER_ONFOOT`, `DRIVER` y `PASSENGER` viajan
por `CH_STATE`; el resto (aparecer, morir, aspecto, armas, estadísticas) por el canal confiable.

### Peatones y vehículos

Cada juego es dueño de lo que creó: la población aleatoria y los peatones y vehículos de sus scripts
(`entities/ped/Peds.cpp`, `entities/vehicle/Vehicles.cpp`). Lo que está cerca de otro jugador se anuncia
(`G_PED_CREATE`, `G_VEH_CREATE`) y en los demás juegos aparece como espejo:

- `owner == mi id`: el juego local lo simula y envía su estado.
- `owner != mi id`: el espejo sigue los estados recibidos. Un peatón espejo se reproduce con los medios del propio
  juego (tareas de caminar, apuntar y disparar, drive-by, subir y bajar de autos, o la animación que hace su dueño),
  así que se ve nativo.

La propiedad se traspasa con `G_VEH_OWNER`, `G_VEH_HANDOVER` y `G_PED_OWNER`, por ejemplo cuando otro jugador conduce
un vehículo. `G_RESYNC` avisa que un juego se reinició, y los demás vuelven a anunciar lo suyo. Los estados llevan la
hora del remitente (`stateage::Clock`) para descartar paquetes desordenados y estimar su antigüedad.

### Otros sistemas sincronizados

Cada uno es un `feature` con sus mensajes: disparos y proyectiles (`shots`, `damage`), fuego y explosiones (`fire`),
objetos del mapa (`world-objects`), objetos de misión (`mission-objects`), pickups y grafitis (`pickups`), entradas a
interiores (`entrances`), garajes, territorios (`zones`), trenes, radio, nivel de búsqueda compartido
(`shared-wanted`), trucos, dinero, regalos de armas, puntos de ruta y GPS.

`living-world` es la excepción: es 100 % local. Cada juego crea sus propios pájaros, ratas y la vida de los bares, sin
red.

---

## 9. Historia, mundo y progreso

### Misiones

`features/story/missions/Missions.cpp` resume el enfoque:

- **Compañero:** el juego rechaza los disparadores de misión de `main.scm` (hook de
  `CPlayerPed::CanPlayerStartMission`). Tiendas, comida y peluquerías funcionan, porque se piden desde scripts
  cargados por cercanía.
- **Host:** también rechaza el disparador hasta que el compañero está en el mismo marcador (`G_MISSION_WAIT`), salvo
  que el host presione Y.
- **Mientras corre la misión**, el host envía lo que la misión muestra: textos y ayudas (`G_TEXT`), iconos del radar
  (`G_BLIP`), marcadores y puntos de control (`G_MARKER`, `G_CHECKPOINTS`), armas que da o quita (`G_MISSION_WEAPON`),
  cinemáticas (`G_CUTSCENE`, `G_SCENE_CAM`), fundidos y cronómetros (`G_FADE`, `G_ONSCREEN`), audio de la misión,
  cambios del mapa (`G_IPL`, `G_MAP_EDIT`) y reglas de la policía (`G_MISSION_POLICY`).
- Los peatones y vehículos de la misión son entidades comunes del host: se sincronizan como cualquier otra.

Esto se logra con hooks sobre el intérprete de scripts (`CRunningScript::Process` y el despacho de cada comando),
`CMessages`, `CHud`, `CRadar`, `C3dMarkers` y `CCutsceneMgr`. `mission-rules`, `cutscene-partner`, `rc-toys`,
`minigames`, `pool`, `race`, `contest`, `jobs` y `courier` adaptan misiones y actividades concretas para que el
compañero participe.

### El mundo compartido

El "mundo" es una partida guardada del host. Para enviarlo, `core::SaveWorldSnapshot` llama a
`CGenericGameStorage::GenericSave` hacia `coop\world\host_snapshot.b`, sin tocar las ranuras del jugador. No se puede
hacer durante una misión ni con el jugador en un vehículo, porque el juego no guarda en esos casos.

Cuando la historia avanza (`G_SCRIPT_VARS`, `WorldProgressed`), los compañeros vuelven a cargar el mundo del host en
el siguiente marcador de misión, o tras 10 minutos sin misiones, y recuperan su posición y armas (`SavedSpot`).

### Progreso del compañero

`features/progress/Progress.cpp`. El host progresa en su propia partida. El compañero tiene un perfil en el servidor:
dinero, todas las estadísticas, ropa, peinado y tatuajes, armas, estilo de pelea, vida y chaleco máximos, y las
recompensas de las misiones secundarias. El perfil se aplica sobre el mundo del host después de cada carga y se
guarda cuando cambia, y de inmediato cuando el host guarda (`G_HOST_SAVED`). Cada partida del host tiene sus propios
perfiles.

Estadísticas y misiones secundarias se combinan con `G_STAT_SYNC` (con reglas de suma, máximo, mínimo o valor del
host) y `G_SIDE_DONE`.

### Host en un teléfono

El protocolo admite un host que juega en un teléfono, con el servidor dentro de su juego (`Welcome::phoneHost`). Su
mundo no puede llegar como partida de PC, así que el compañero juega su propia partida con las variables de la
historia del host encima (`features/host-vars`, `G_HOST_VARS`).

---

## 10. Acceso al motor

Todas las direcciones son de `gta_sa.exe` 1.0 US. El resto de versiones no se admite.

- **`shared/lib/memory`**: escritura protegida, `Nop`, `Jump`, `Ret`, hooks en línea con MinHook (`HookFn`) y
  redirección de una instrucción `call rel32` (`RedirectCallFn`). La redirección guarda el destino anterior, que
  puede ser el hook de otro mod, y lo encadena: así el mod convive con CLEO, SilentPatch, modloader y otros.
- **`shared/game`**: estructuras y direcciones del motor (`Game.h`, `Types.h`) y animaciones (`Anim.h`).
- **`shared/game/Script`**: ejecuta un opcode de SCM desde C++ con el intérprete del propio juego, lo que da acceso a
  unos 2000 comandos probados:

  ```cpp
  int handle;
  game::script::Cmd(0x00A5).I(model).F(x).F(y).F(z).Out(&handle).Run();  // CREATE_CAR
  ```

- **`app/patches`**: desactiva el modo de pantalla dividida del juego y su correa de 20 m entre jugadores, y aplica las
  opciones de `coop.ini` (juego en segundo plano, sin pausa, ventana, saltar videos, varias instancias). También
  arregla los hooks de plugins compilados con un *injector* antiguo.

Para entender el motor se usa `plugin-sdk` como referencia de nombres y direcciones, más los scripts de `tools/re/`.

---

## 11. Interfaz

`shared/ui/renderer` es un renderizador 2D inmediato propio sobre `IDirect3DDevice9`. Las fuentes se rasterizan con
GDI en atlas de glifos, así que sirve cualquier fuente de Windows con cirílico. También puede dibujar con las fuentes
del juego (`CFont`). No se usa ImGui.

La interfaz se dibuja desde la última llamada 2D del juego (`CDebug::DebugDisplayTextBuffer`). Si otro plugin
intercepta esa llamada sin encadenarla, se dibuja antes de terminar la actualización de la cámara.

- `pages/`: la ventana F9, la única que toma el teclado y el ratón para sus pestañas (`widgets/*-menu`).
- `widgets/`: esas pestañas, avisos y preguntas en el centro de la pantalla (Y/N) y la lista de jugadores.
- `shared/ui/chat`, `input` (teclado, ratón y mando), `sa-menu` (estilo y filas de F9), `widgets` (controles comunes).
- F7 oculta el HUD del juego y la interfaz del mod; `clean_screen` la quita por completo.

---

## 12. Chat de voz

`features/voice/Voice.cpp`. Captura con WinMM a 16 kHz mono, en cuadros de 20 ms codificados en IMA ADPCM (unos
68 kbit/s), enviados por `CH_VOICE`. Cada jugador remoto tiene su propio flujo `waveOut` con un pequeño búfer contra
el jitter. El volumen baja con la distancia hasta un mínimo tipo "radio"; con `proximity = 2`, un jugador a más de
60 m o en otro interior no se oye. No hay paneo estéreo ni supresión de ruido.

WinMM se consulta cada 5 ms desde un hilo propio: algunas llamadas se bloquean hasta un segundo, y en el hilo del
juego eso producía tirones. Antes de usar el audio, el cliente lanza `coop-server.exe --probe-audio` para comprobar
que los drivers no crashean al cargarse; si crashean, se pierde ese proceso y no el juego.

---

## 13. Mods de los jugadores

- **Revisión de mods** (`features/mod-check`, `entities/mods`): el host envía la lista de archivos de vehículos,
  modelos y texturas de su modloader (`C_MODS`), por nombre y tamaño. Al compañero le llega antes del mundo
  (`S_MODS`). Si falta alguno, con `mod_check = 2` no entra y con 1 solo recibe el aviso. La lista completa queda en
  `coop\missing-mods.txt`; un archivo del mismo nombre y otro tamaño se informa como otra versión.
- **`main.scm`**: si el del compañero no coincide con el del host, el mundo del host no se carga y el chat lo avisa.
- **Skins propias** (`features/skin-share`, `entities/skin`): los archivos `.dff`, `.txd`, `.ini` y `.rgba` que le
  faltan a otro jugador se envían por `G_SKIN_FILES` en el canal `CH_BULK`, pieza por pieza.
- Los demás mods (modelos, texturas, efectos) son locales: cada jugador ve los suyos.

---

## 14. Configuración y archivos

### `coop\coop.ini` (cliente)

| Sección | Claves principales |
|---|---|
| `[player]` | `name` (el apodo), `language`, `skin` (un número de modelo, `nombre.dff` de una skin propia o `story:nombre` de un personaje de la historia), `favourite_skins` |
| `[connect]` | `auto_connect`, `mode`, `host`, `port`, `password`, `load_slot`, `mod_check`, `friendly_fire`, `partner_teleport`, `shared_life`, `partner_cheats`, `vehicle_spawner`, `reconnect`; `last_*`: la última partida, para volver a ella |
| `[lobby]` | `public`: aparecer en la lista de partidas abiertas |
| `[steam]` | `enabled`, `overlay` |
| `[game]` | `windowed`, `borderless`, `window_title`, `run_in_background`, `no_pause_menu`, `skip_intro`, `gps`, `partner_blip`, `name_tags`, `voice` (`skin`: la voz de la skin, `cj`: la de CJ, o una voz del juego de `Players::Voices`, como `VOICE_GNG_SWEET`; donde esa voz no tiene frase, habla CJ) |
| `[voice]` | `enabled`, `push_to_talk_key`, `always_on`, `toggle`, `volume`, `mic_gain`, `proximity`, `volumes` y `muted` (por apodo; reemplazan a `players` de la 1.x) |
| `[keys]` | `chat`, `enter_as_passenger`, `player_list`, `skins`, `vehicles`, `emote_wheel`, `anims` (códigos de tecla de Windows; 5 y 6 son los botones laterales del ratón, atrás y adelante) |
| `[debug]` | `overlay`, `verbose_log`, `clean_screen` |

Casi todo se cambia desde la ventana F9; `SaveConnectSettings` lo escribe en el archivo.

### `coop\server.ini` (servidor)

Se crea con valores por defecto la primera vez. Ver la [sección 6](#6-servidor).

### Archivos en disco

| Archivo | Contenido |
|---|---|
| `coop\coop.log`, `coop\coop.old.log` | registro del cliente, actual y anterior |
| `coop\crash.log` | crashes y bloqueos |
| `coop\world\host_snapshot.b` | la instantánea del mundo que el host envía |
| `coop\missing-mods.txt` | los mods del host que faltan |
| `server-data\world\world.b` | el mundo que guarda el servidor |
| `server-data\profiles\<partida>\<apodo>.bin` | los perfiles de los compañeros, por partida del host y apodo |
| `server-data\server.log` | registro del servidor |

Si la carpeta del juego no admite escritura (por ejemplo, bajo `Program Files`), el servidor usa
`%LOCALAPPDATA%\SA-Together\server-data\` y trae una sola vez lo que dejaron las 1.x en su carpeta anterior o en el VirtualStore.

---

## 15. Diagnóstico

- **`coop.log`**: cada módulo registra lo importante. `verbose_log = 1` agrega el detalle del arranque
  (`app/diagnostics`).
- **`crash.log`**: excepción, módulo y desplazamiento, registros y pila probable. También se registran, con límite,
  las violaciones de acceso de primera oportunidad, porque algunos mods las tragan y el crash real llega después.
  `ReclaimCrashFilter` vuelve a poner el filtro propio encima cuando otro plugin lo reemplaza.
- **Detector de bloqueos**: si el hilo principal pasa 8 s sin latido, su pila se escribe en `crash.log`.
- **Cuadros largos**: los de más de 500 ms se registran con el módulo que más tardó.
- **Estadísticas de red**: `NetClient` cuenta bytes enviados y recibidos y el RTT; el servidor envía los pings
  (`S_PINGS`) y registra el tráfico cada 30 s.
- **Pruebas**: `build.py --with DIR` compila un bot de pruebas dentro de `coop.dll`. `core::RequestScreenshot` toma
  capturas para las pruebas con dos juegos en el mismo PC.

---

## 16. Límites de la arquitectura

Estos límites vienen del diseño, no de errores puntuales. Conviene tenerlos presentes al planear cambios:

- **El estado de una misión existe solo en la memoria del juego del host.** No se puede transferir a otro jugador ni
  restaurar a mitad de misión sin serializar el intérprete de scripts y todas las entidades que creó.
- **El servidor corre en el PC del host y se detiene con él.** Si el host se cae, la sesión termina; la reconexión
  automática solo cubre a los compañeros.
- **El servidor no conoce el estado del juego.** No puede validar dinero, posiciones ni recompensas; cualquier
  antitrampas tendría que vivir en los clientes.
- **El mundo solo se puede capturar fuera de misión y con el jugador a pie**, porque se usa el guardado del propio
  juego.
- **Solo Windows y solo GTA SA 1.0 US.** Todas las direcciones del cliente son de ese ejecutable, y el servidor usa la
  API de Windows.
- **Cada juego tiene sus propios archivos.** Las diferencias en los archivos de datos (`handling.cfg`, `.ide`,
  `gta.dat`) no se revisan; solo los mods de modloader por nombre y tamaño, y `main.scm`.
