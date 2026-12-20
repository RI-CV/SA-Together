# Qué agrega este fork a SA:COOP

Este repositorio es un fork de [SA:COOP 0.3.5](https://github.com/Karimov-Akbar/sa-coop), el mod cooperativo para
GTA San Andreas. Mantiene todo lo del original (misiones de la historia juntos, sincronización de vehículos, peatones,
voz, chat) y agrega lo siguiente. Las imágenes son capturas de las pruebas automáticas con dos juegos en el mismo PC.

> Todos los jugadores necesitan esta versión del mod: los mensajes nuevos no los entiende el SA:COOP original.

## Español

Toda la interfaz en español: ventanas, chat, avisos, animaciones, armas y mensajes del servidor. Se elige en F9 (RU, EN, ES).

![Ventana de jugadores (F2) en español](images/fork/f2-espanol.jpg)

## Skins y animaciones

- Skins propias con nombre y retrato, hasta 512, con buscador, favoritos y categorías en F4.
- Rueda de gestos (F10) con 8 animaciones a elección.
- La skin propia que lleva cada jugador se descarga sola en los demás juegos, sin reiniciar. Se puede guardar para siempre
  o bajar de una vez todo el paquete de skins del host.
- Al entrar, se revisan los mods de modloader: si falta alguno del host, dice cuáles.

| | |
|---|---|
| ![Skins propias en F4](images/fork/skins-propias.jpg) | ![Rueda de gestos](images/fork/rueda-gestos.jpg) |
| ![Skins de otros jugadores](images/fork/skins-jugadores.jpg) | ![Mods que faltan para entrar](images/fork/mods-faltantes.jpg) |

## Conexión

- Reconexión automática durante 3 minutos si se corta la conexión, al mismo lugar y con la misma vida, dinero y armas.
- Panel de grupo con la vida, el chaleco y la distancia de cada compañero.
- Ajustes de voz por jugador (volumen y silencio) y generales (modo, distancia, micrófono).
- Comando `/goto x y [z]`, y `/tp` y `/tphere` que también llevan hacia y desde interiores.

| | |
|---|---|
| ![Reconexión automática](images/fork/reconexion.jpg) | ![/tp dentro de Ammu-Nation](images/fork/tp-interior.jpg) |

## Vehículos personales (F5)

- Hasta 4 vehículos por jugador: al guardar uno en un garaje, pregunta si se quiere como personal.
- Placa con el nombre del jugador o con el texto que escriba. Tuneo, color y daños se guardan solos.
- Sale en la calle más cercana; destruido, se recupera por $1000. Icono en el mapa con el color del jugador.
- Guardarlo funciona con gente adentro: desaparece y cada uno queda donde estaba.
- Si un jugador sale, su vehículo queda abierto para todos (icono gris). Si vuelve, se cierra y desaparece a los 30 s.
- Spawner libre de cualquier vehículo, si el host lo permite al crear la partida.

| | |
|---|---|
| ![Pregunta al guardar en un garaje](images/fork/vehiculo-pregunta.jpg) | ![Ventana de vehículos personales](images/fork/vehiculos-f5.jpg) |
| ![Placa con el nombre del jugador](images/fork/placa.jpg) | ![Vehículo de un jugador que salió](images/fork/vehiculo-abierto.jpg) |

## Aeronaves personales

- 2 espacios para aviones y helicópteros. Se guardan en los hangares de Las Venturas y Verdant Meadows, frente a los de
  Los Santos y San Fierro, y los helicópteros en cualquier H del mapa.
- Los aviones salen en la pista del aeropuerto desbloqueado más cercano; los helicópteros, en el centro de la H más cercana.
- Taller en los puntos de guardado: los 128 colores del juego y reparación.
- Señales en el mundo y en el radar para cada punto de guardado.
- Las H de techo (torres de Las Venturas, K.A.C.C. y biblioteca de Los Santos) tienen un marcador que baja a la calle y
  otro que sube, con fundido a negro.
- Paracaídas para cualquiera que suba a una aeronave, como piloto o pasajero.

| | |
|---|---|
| ![AT-400 en la pista de Los Santos](images/fork/avion-pista.jpg) | ![Pregunta al dejar una aeronave en el hangar](images/fork/aeronave-hangar.jpg) |
| ![Taller de aeronaves](images/fork/taller.jpg) | ![Señal en el helipuerto del aeropuerto](images/fork/helipuerto.jpg) |
| ![Helicóptero en la H del techo de la biblioteca](images/fork/techo-helicoptero.jpg) | ![Marcador para bajar del techo](images/fork/techo-marcador.jpg) |

## Más

- Locales con horario (bares, clubes, tiendas de noche) abiertos a cualquier hora mientras hay partida, para entrar con o sin el host.
- Estadísticas de la sesión en F2: tiempo, muertes, asesinatos, vehículos destruidos, kilómetros y dinero ganado de cada jugador.

![Estadísticas de la sesión en F2](images/fork/estadisticas.jpg)
