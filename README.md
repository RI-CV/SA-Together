# SA:Together v1.5

<p align="center">
  <a href="https://github.com/rafaconstanzo1-commits/Grand-Theft-Auto-San-Andreas-Co-op/releases/latest/download/sa_together.exe"><b>⬇ Descargar SA:Together (sa_together.exe)</b></a>
  &nbsp;·&nbsp;
  <a href="https://github.com/rafaconstanzo1-commits/Grand-Theft-Auto-San-Andreas-Co-op/releases/latest">Última versión</a>
  &nbsp;·&nbsp;
  <a href="https://github.com/rafaconstanzo1-commits/Grand-Theft-Auto-San-Andreas-Co-op/releases">Todas las versiones</a>
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licencia-MIT-blue" alt="Licencia MIT"></a>
  <img src="https://img.shields.io/badge/GTA_San_Andreas-1.0_US-orange" alt="GTA San Andreas 1.0 US">
  <img src="https://img.shields.io/badge/idioma-espa%C3%B1ol-green" alt="En español">
</p>

**SA:Together** es un mod cooperativo para GTA San Andreas en el que dos, tres o cuatro jugadores recorren la historia juntos por la red. Un
jugador es el host: el juego corre sobre su partida guardada y es quien inicia las misiones. Los demás se conectan a él
y juegan en el mismo mundo con personajes propios, con su propio dinero, habilidades y aspecto.

Este repositorio es un fork de [SA:COOP 0.3.5](https://github.com/Karimov-Akbar/sa-coop), publicado bajo licencia MIT.
Conserva el juego cooperativo de la historia y suma mejoras de jugabilidad, conexión y sincronización. El resumen de
las funciones con capturas está en [docs/FORK.md](docs/FORK.md).

![CJ y su compañero de chaqueta verde junto a un muro que acaban de grafitear](docs/images/hero.jpg)

## Lo que distingue a SA:Together

### Jugabilidad

- Modo cooperativo para hasta cuatro jugadores, con sincronización del mundo y las misiones, y nivel de búsqueda
  compartido (`SharedWanted`) entre compañeros cercanos.
- Interfaz propia en español (F9) con paleta ámbar; teletransportes `/tpm` y `/tpq`, autos personales y aeronaves con
  helipuertos y hangares (`PersonalCars`).
- Desafíos multijugador de 2 a 4 jugadores (`Contest`), además de actividades, carreras, skins propias y rueda de gestos.
- Sistema ambiental 100 % local `living-world`: peatones con accesorios y rutinas, fauna urbana y vida en los bares
  (`BarLife`), incluidos vehículos que los jugadores pueden robar.
- Personalización: personajes de la historia en F4 (pestaña "Historia"), voz del personaje a elegir, vehículos en F5
  con filtro por tipo y búsqueda por teclado, y botones laterales del mouse asignables a cualquier acción.
- Lanzador e instalador `sa_together.exe` en español, inglés y ruso: instala el mod desde cero, lo activa o desactiva
  sin perder la configuración, muestra las skins en 3D, gestiona los mods y avisa de los que chocan con el mod, y
  cambia a cualquier versión publicada en GitHub.
- Project2DFX integrado: luces lejanas de noche y mayor distancia de visión, ajustables en F9 y sin plugins externos.

### Tecnología

- Cliente ASI de 32 bits para GTA San Andreas 1.0 US; el código del juego se integra mediante hooks, sin reemplazar los
  archivos del juego.
- Servidor separado y liviano: no ejecuta GTA. ENet transporta los mensajes y el servidor retransmite los eventos de
  juego entre clientes; el host coordina la historia.
- Canales separados para eventos confiables, estados frecuentes, voz y transferencias. La propiedad de entidades
  permite distribuir la sincronización de peatones y vehículos entre jugadores.
- Conexión por Internet con descubrimiento de dirección y apertura de puertos cuando la red lo permite, además de un
  relé TURN opcional.
- Compilación automatizada con Python y LLVM-MinGW, más comprobaciones del diseño por capas y de las traducciones.
- El mod declara el juego "DPI aware" al cargarse (sin tocar la compatibilidad de Windows) y amplía los límites de
  tareas y eventos de los personajes del juego, que el cooperativo agotaba. Los registros (`coop.log` y el del
  servidor) están en inglés.

## Qué hace el mod

### La historia juntos

El host inicia una misión, pero esta solo empieza cuando todos los jugadores están en el marcador. El host ve a quién
espera y puede empezar de inmediato con Y: los jugadores que están lejos son traídos. Si el compañero llega primero al
marcador, el host recibe una invitación y con Y aparece allí al instante. Los compañeros ven los mismos textos,
subtítulos, iconos del radar, marcadores, puntos de control de carreras y cronómetros, y los textos salen en el idioma
del juego de cada uno. También oyen lo que dicen los personajes durante las misiones fuera de las cinemáticas. Las armas
que la misión le da a CJ también las reciben los compañeros. Cuando la historia le quita todas las armas a CJ, los
compañeros cerca del host también pierden las suyas. Todos los jugadores reciben la recompensa de la misión. Los
enemigos atacan a todos y cualquier jugador puede herirlos.

Si la misión lleva a CJ a otro lugar después de una cinemática, el compañero queda junto al host. Los límites de la
misión sobre el nivel de búsqueda se aplican a un compañero cerca del host; lejos de él, el nivel de búsqueda funciona
como siempre. Las estrellas que una misión le da a CJ también las recibe un compañero cerca del host. Las rejas y
edificios que una misión abre o cambia también cambian para el compañero, igual que las partes del mapa que agrega una
misión, como el campo de marihuana de "Are You Going To San Fierro?". El compañero también puede tomar las fotos que
pide una misión. Un compañero que muere durante una misión vuelve junto al host. El compañero ve las escenas de la
misión con la misma cámara que el host.

El compañero participa en las misiones. Coloca las cargas en "Dam and Blast" y el micrófono en "Amphibious Assault",
sube una moto al camión en "Cop Wheels" y tira cajas del tren en "Catalyst". Ve el humo, los reflectores y las chispas
de las misiones, y sus disparos dan la alarma. Cualquier jugador puede cargar las cajas en el robo de la casa con Ryder
y subirlas a la camioneta. En el concurso de lowriders y en el baile de la playa el compañero juega junto al host, y
sus puntos suman al marcador común.

Si el host sube a una moto o a un vehículo sin asientos libres, el compañero recibe directamente un vehículo del mismo
tipo. Con tres o cuatro jugadores lo recibe el primer compañero, y los demás van con él mientras haya asientos. En las
misiones de la historia el compañero recibe su propio avión o helicóptero, como el Hydra en "Vertical Bird", y en las
misiones de Toreno también su propia mochila propulsora. En las misiones de Zero el compañero recibe su propia
ametralladora junto a la torreta del host o su propio juguete a control remoto: uno con arma o, en "New Model Army", con
imán. Un compañero lejos de la tienda de Zero recibe el juguete en la puerta. Cuando el host dispara desde un
helicóptero o un auto, como en "The Da Nang Thang" y "Reuniting the Families", el compañero dispara a su lado desde el
otro costado. En "Reuniting the Families", con tres o cuatro jugadores, los compañeros reciben su propio auto como el de
Sweet: el primero lo maneja detrás de Sweet y los demás disparan desde él. Si el host llega al objetivo de una misión
mientras el compañero sigue en camino, la misión lo espera hasta 45 segundos. El host ve a quién espera y deja de
esperar con Y.

<p align="center">
  <img src="docs/images/jetpack.gif" width="49%" alt="El host y el compañero suben por el pozo con mochilas propulsoras en Black Project">
  <img src="docs/images/rc-plane.gif" width="49%" alt="El avión a control remoto del compañero vuela sobre una calle de San Fierro en una misión de Zero">
  <img src="docs/images/lowrider.gif" width="49%" alt="El concurso de lowriders en la pantalla del compañero: su lowrider salta, el del host está detrás">
  <img src="docs/images/dance.gif" width="49%" alt="El host y el compañero bailan uno al lado del otro en la playa">
</p>

### Cinemáticas

Las cinemáticas se ven para todos los jugadores al mismo tiempo, y el compañero aparece junto a CJ. Camina con él: lo
sigue al paso sin saltar de un lugar a otro, y cuando está quieto escucha la conversación y se gira hacia quien habla.
Los recorridos de 130 cinemáticas están calculados de antemano a partir del mapa del juego, y el segundo y el tercer
compañero tienen los suyos. En los viajes en auto el compañero va con CJ si hay asiento. Una cinemática solo se puede
saltar entre todos: un jugador presiona Enter y los demás aceptan con Enter o rechazan con Esc.

<p align="center"><img src="docs/images/cutscenes.gif" alt="El compañero de chaqueta verde junto a CJ en tres cinemáticas"></p>

### Un mundo compartido

Todos los jugadores ven los mismos peatones, personas dentro de los edificios, autos y policía, la misma hora del día y
el mismo clima. Los peatones conversan e insultan igual para todos, y todos ven los controles policiales con sus
barreras. Cuando un jugador se aleja, los peatones y autos cerca de otro jugador pasan al juego de ese jugador en lugar
de desaparecer. Los postes y carteles derribados, los vidrios y cajas rotos, el fuego, los territorios de pandillas,
las puertas de edificios que abre una misión y las puertas de los Pay 'n' Spray y talleres se ven igual para todos.
Herraduras, ostras, fotos y grafitis cuentan para el mundo común. Ya no aparecen peatones ni autos nuevos justo delante
de otro jugador. Los pandilleros de los juegos de distintos jugadores pelean entre sí, la policía persigue a quien
tenga nivel de búsqueda y los SWAT bajan por cuerdas desde el helicóptero para todos. Los policías se mueven igual en
todas las pantallas: sostienen la pistola con las dos manos, se agachan para disparar y se mueven de costado alrededor
de su objetivo. La ametralladora del helicóptero policial dispara en todas las pantallas, y los autos de policía ya no
desaparecen para el compañero cuando muere el host. Los cuerpos y restos que lanzan las explosiones quedan en el mismo
lugar para todos. Las bolas de billar, los blancos del campo de tiro y otros objetos de actividades los ven los demás
jugadores.

### Vehículos

Cada jugador maneja por su cuenta o va de pasajero con otro. En el Shamal y otros aviones sin asientos de pasajero, y
en helicópteros y botes sin asientos libres, la tecla G te sube a bordo con el conductor: en un bote te sientas en sus
asientos y te paras para disparar con la vista del arma (la tecla de cambiar cámara); en un avión el primero se sienta
junto al piloto, y la tecla de entrar te baja, con paracaídas si el avión está en el aire. Quien sube a un avión o
helicóptero, como piloto o pasajero, recibe un paracaídas. Un pasajero puede disparar desde la ventana: el botón
derecho del mouse lo asoma con el arma y el izquierdo dispara. Así también dispara el RPG y el lanzacohetes
termodirigido, solo que sin fijar el blanco. El conductor también apunta y dispara hacia cualquier lado mientras
mantiene el botón derecho, también en moto. Todos en un auto oyen la misma radio: el conductor cambia la emisora y los
pasajeros oyen la misma canción desde el mismo punto. El tuneo y los daños los ven los demás jugadores. Funcionan el
tren de aterrizaje y las toberas de los aviones, las torretas del tanque y del camión de bomberos, la hidráulica, la
bocina, el reflector del helicóptero policial, los remolques, la grúa y el tractor del aeropuerto. Todos ven las
explosiones, cohetes, granadas, proyectiles de tanque, el agua del camión de bomberos, los tiroteos desde autos de los
NPC, los trenes y los juguetes a control remoto. Cualquier jugador puede dejar un auto en el garaje de un escondite o
sacarlo, y el mundo del host lo conserva.

<p align="center">
  <img src="docs/images/drift.gif" width="49%" alt="Un deportivo negro arranca y derrapa en una curva">
  <img src="docs/images/drive-by.gif" width="49%" alt="CJ maneja con su compañero al lado, y disparan desde las ventanas en movimiento">
</p>

### Vehículos personales (F5)

Cada jugador tiene hasta 4 vehículos personales. Al guardar un vehículo en el garaje de un escondite, una ventana
pregunta si se quiere como personal, y se le puede poner una placa con el nombre del jugador o con el texto que
escriba (8 caracteres). El tuneo, el color, los daños y el estado se guardan solos. Se pide desde la ventana F5 y sale
en la calle más cercana, uno a la vez. Si se destruye, se recupera por $1000. En el mapa se ve con un icono según el
tipo de vehículo, del color del jugador; los de los demás se pueden ocultar en F9, Ajustes, Juego.

Guardar el vehículo desde F5 funciona aunque haya gente adentro: desaparece y cada ocupante queda donde estaba. Si un
jugador sale de la partida, su vehículo queda en el mundo, abierto para todos y con un icono gris, y nadie puede
guardarlo como propio. Si ese jugador vuelve, el vehículo se cierra, saca a quien esté adentro y desaparece a los
30 segundos. Si el host marca "Permitir sacar cualquier vehículo" al crear la partida, o después en F9 durante la
partida, la pestaña "Todos los vehículos" de F5 deja sacar cualquier vehículo del juego (spawner libre); entonces el vehículo de quien salió se queda
como uno más. Esa pestaña filtra por tipo (Todos, Autos, Motos, Aéreos y Barcos) junto con el buscador: las flechas y
RePág/AvPág eligen un vehículo, también mientras se escribe, y Enter lo saca. Todos ven al instante si el host lo
permite.

<p align="center">
  <img src="docs/images/fork/vehiculo-pregunta.jpg" width="49%" alt="Al guardar un Sultan en el garaje, la ventana pregunta si se quiere como vehículo personal">
  <img src="docs/images/fork/vehiculos-f5.jpg" width="49%" alt="La ventana de vehículos personales con el Sultan en su espacio">
  <img src="docs/images/fork/placa.jpg" width="49%" alt="El Sultan personal con la placa BOTA">
  <img src="docs/images/fork/vehiculo-abierto.jpg" width="49%" alt="El Sultan de un jugador que salió, abierto para todos en Grove Street">
</p>

### Aeronaves personales

Además de los autos, cada jugador tiene 2 espacios para aviones y helicópteros. Se guardan en los hangares del
aeropuerto de Las Venturas y de Verdant Meadows, en las zonas marcadas frente a los hangares de Los Santos y San
Fierro, y los helicópteros también en cualquier H del mapa, aterrizando en su centro. Al aterrizar en esos lugares
con una aeronave que no es personal, pregunta si se la quiere quedar; con la propia, se abre F5 para guardarla. Al
guardarla, el personaje siempre queda de pie en el suelo.

Los aviones salen en la pista del aeropuerto desbloqueado más cercano y los helicópteros en el centro de la H más
cercana. Se pueden pedir desde cualquier lugar: el icono aparece en el mapa y la aeronave aparece al llegar. Cada
punto de guardado tiene una señal en el mundo (un anillo celeste y una flecha) y el avión del radar del juego; el
avión de cada jugador se ve en su color. En los puntos de guardado de aviones hay un taller: los 128 colores del juego
para el color principal y el secundario ($150) y reparación ($500).

Las H de techo (torres de Las Venturas, K.A.C.C. y biblioteca de Los Santos) tienen un marcador amarillo que baja a la
entrada del edificio, y otro en la calle que sube, con la pantalla fundida a negro. En el radar se ven con una H
amarilla.

<p align="center">
  <img src="docs/images/fork/avion-pista.jpg" width="49%" alt="El AT-400 personal en la pista del aeropuerto de Los Santos">
  <img src="docs/images/fork/aeronave-hangar.jpg" width="49%" alt="Pregunta al dejar una aeronave en el hangar de Verdant Meadows">
  <img src="docs/images/fork/taller.jpg" width="49%" alt="El taller de aeronaves con los colores del juego y la reparación">
  <img src="docs/images/fork/helipuerto.jpg" width="49%" alt="La señal de guardado en la H del aeropuerto de Los Santos">
  <img src="docs/images/fork/techo-helicoptero.jpg" width="49%" alt="El helicóptero personal en la H del techo de la biblioteca, con la H amarilla en el radar">
  <img src="docs/images/fork/techo-marcador.jpg" width="49%" alt="El marcador amarillo en el techo de la biblioteca para bajar a la calle">
</p>

### Progreso propio

La comida y el gimnasio, las habilidades con armas, la ropa, los cortes de pelo, los tatuajes y el dinero son propios
de cada jugador. Las habilidades de manejo, moto, bicicleta y vuelo son comunes: todos tienen la mejor de las de los
jugadores. Las estadísticas del menú también son comunes. Un trabajo secundario o desafío que completa un jugador
cuenta para todos, recompensa incluida. La lista de exportación de los muelles es común: un auto que entrega un
jugador se tacha para todos, y todos reciben el dinero. Lo que hace un jugador en un restaurante, el gimnasio, una
barbería o un salón de tatuajes también lo ven los demás, junto con la bandeja de comida, el cigarrillo, el teléfono
en la oreja, el salto en paracaídas, el estilo de pelea aprendido en el gimnasio, el agacharse con sus rodadas, la
recarga y el entrar por las puertas de las tiendas. Si un jugador cambia el modelo de su personaje, por ejemplo con
un selector de skins, los demás también ven el nuevo modelo.

El amigo entra al mundo del host como su propio CJ, con la ropa y los tatuajes que su CJ tiene en su propio juego. Si
el amigo entró desde el menú principal, el aspecto sale de su último guardado. Cuando el host guarda la partida,
también se guarda el progreso del amigo del lado del host. Las clases y medallas de escuelas, los niveles de trabajos
secundarios, el gimnasio, los saltos únicos y los negocios del compañero se conservan después de que se vuelve a
cargar el mundo del host. Cuando el host carga una partida, las armas del compañero vuelven a ser las de ese guardado.

![El compañero con su propia ropa boxea en el gimnasio](docs/images/boxing.jpg)

### Fuego amigo

Antes de crear la partida, el host puede permitir el fuego amigo con la casilla "Fuego amigo" de la ventana F9.
Entonces los jugadores pueden herirse y matarse con balas, puños, explosiones, fuego y autos. Sin la casilla no pueden
dañarse, y tampoco funciona el asesinato sigiloso con cuchillo por la espalda. Un jugador derribado cae y se levanta en
todas las pantallas. Al lado está la casilla "Vida compartida": con ella, la muerte de cualquier jugador hace fallar la
misión de la historia del host. Sin ella, un host que muere se levanta junto al compañero más cercano un par de
segundos después y la misión sigue. Solo falla cuando mueren todos.

### Idiomas

La ventana de SA:COOP, el chat, los avisos, las animaciones, las armas y los mensajes del servidor están en español,
inglés y ruso. El idioma se elige arriba a la derecha de la ventana F9 (ES, EN, RU), y cada jugador elige el suyo: el
host puede jugar en español y el compañero en inglés.

<p align="center"><img src="docs/images/fork/f2-espanol.jpg" alt="La ventana de jugadores (F2) en español" width="600"></p>

### Animaciones

La tecla U abre la ventana de animaciones. Tiene 234 animaciones: emociones, poses, acciones y bailes del juego,
16 animaciones para dos (saludos de mano, saludos de pandilla, una mano en el hombro, un trato, un regalo, una
discusión, un beso) y 72 animaciones de paquetes de otros autores, entre ellas bailes, breakdance y parkour. Las
pestañas tienen las animaciones principales de los servidores de rol de SA-MP: sentarse, acostarse, fumar, comer, el
teléfono, gestos. Fumar, beber, comer, el teléfono y la cámara ponen en la mano de CJ un cigarrillo, una botella, una
lata, una hamburguesa, un teléfono o una cámara. La animación elegida se ve al instante en la ventana sobre una copia
de tu CJ, y los demás jugadores la ven en tu personaje. Tu compañero acepta una animación para dos con Y, y su CJ se
pone frente al tuyo. Las poses, posturas, bailes y el estar sentado duran hasta que presionas Espacio o F. Una
animación corta se detiene con cualquier movimiento. Tus propias animaciones en archivos .ifp van en la carpeta
`coop/anims`: otro jugador las ve si tiene el mismo archivo. Las animaciones de los paquetes vienen con el mod, se
cargan solas y no reemplazan nada del juego. Cuando escribes en el chat, CJ gesticula un momento como si hablara.

La rueda de gestos (F10) tiene 8 huecos. En la ventana de animaciones, las teclas 1 a 8 ponen la animación elegida en
un hueco.

<p align="center">
  <img src="docs/images/animations.gif" width="49%" alt="La ventana de animaciones con una copia de CJ, y CJ bailando en Grove Street">
  <img src="docs/images/fork/rueda-gestos.jpg" width="49%" alt="La rueda de gestos con 8 animaciones">
</p>

### Skins

La tecla F4 abre la ventana de skins. Tiene las personas comunes del juego en pestañas (hombres, mujeres, pandillas,
servicios), paquetes de skins de otros autores que vienen con el mod (nuevos miembros de Families, Ballas, Vagos y
Aztecas, pandillas de San Fierro y Las Venturas, motociclistas, peatones beta y peatones quitados del juego) y tus
propias skins, hasta 512. Tiene buscador (basta con escribir, sin importar las tildes), favoritos (estrella o Tab) y
categorías. Una skin propia toma su nombre y retrato de su `.ini` y su `.rgba`, y con `category = Nombre` en el `.ini`
se agrupa en una categoría. La skin elegida se ve al instante en la ventana, y todos los jugadores ven la que llevas.
Se mantiene después de cargar una partida y en las cinemáticas, donde el host interpreta a CJ con su skin para todos y
mueve los labios cuando CJ habla, y los compañeros acompañan con las suyas. "Volver a CJ" devuelve a CJ con su ropa.
Tus propias skins van en la carpeta `coop/skins` como un archivo .dff y uno .txd con el mismo nombre. Una skin habla
con la voz de su persona y camina a su manera; para una skin propia, una línea del `peds.ide` del juego en
`coop/skins/peds.ide` define ambas cosas. En las cinemáticas y diálogos de la historia, el protagonista con una skin
tiene voz propia, femenina o masculina según la skin, y el nombre de CJ no se oye ni en las voces ni en los
subtítulos. Los barberos, vendedores, novias y pandilleros tampoco llaman al protagonista por su nombre. Estas voces
están en la carpeta `coop/voices` del paquete; sin ella suena la voz de CJ.

La pestaña "Historia" tiene 36 personajes de la historia: Sweet, Big Smoke, Ryder, Cesar, OG Loc, Woozie, Tenpenny,
Toreno, The Truth, las novias de CJ y más, con vista previa. Los demás jugadores los ven igual. El juego los carga en
sus diez ranuras especiales, que comparte con sus misiones y cinemáticas: si una misión necesita la ranura de tu
personaje, vuelves a ser CJ un momento y el personaje se vuelve a poner en otra.

La voz del personaje se elige en F9, Ajustes, Juego: la de la skin, la de CJ en cualquier skin o una de las 23 voces
del juego con más frases (Sweet, Big Smoke, Ryder, Cesar, pandilleros de Grove Street, Ballas, Vagos, Aztecas, Rifa y
Da Nang, y las novias de CJ). Donde la voz elegida no tiene frase para una situación, habla CJ. Las cinemáticas y los
diálogos de las misiones no cambian.

Las skins propias también se añaden, activan, desactivan o borran desde la pestaña Skins del lanzador.

La skin propia que lleva cada jugador se descarga sola en los juegos de los demás, sin reiniciar, y es temporal: se
borra al salir de la partida. En la pestaña "Jugadores" de F4 se puede guardar para siempre ("Guardar", o "Guardar
todo" para todas), y el botón del pack del host descarga todas las skins del host que falten. Esto se apaga en F9,
Ajustes, Juego, "Skins de otros".

<p align="center">
  <img src="docs/images/fork/skins-propias.jpg" width="49%" alt="La pestaña de skins propias de F4 con su retrato">
  <img src="docs/images/fork/skins-jugadores.jpg" width="49%" alt="La pestaña Jugadores de F4 con la skin de otro jugador y el pack del host">
  <img src="docs/images/skins.gif" width="49%" alt="La ventana de skins: vistas previas de los paquetes y la skin de Families elegida en CJ">
  <img src="docs/images/skin-cutscene.gif" width="49%" alt="Una cinemática con Big Smoke: el host interpreta a CJ con una skin de mujer, los compañeros con las suyas">
</p>

### Trabajos secundarios y actividades juntos

Los trabajos secundarios (taxi, paramédico, bombero, justiciero, proxeneta, mensajero), las carreras, las escuelas, el
campo de tiro, el transporte de carga y la cantera los juega cada jugador en su propio juego. Un trabajo con vehículo lo
inicia quien maneja. Un trabajo secundario, una carrera, un evento del estadio, la cantera, un turno de valet o una
ronda del campo de tiro se pueden jugar juntos: dentro de los 20 segundos desde que empiezan presiona Y, y los demás
jugadores reciben una invitación (Y: sí, N: no). Quien acepta ve sus marcadores, puntos de control, cronómetros y
avisos, puede acompañar y ayudar, por ejemplo apagar autos en llamas o disparar a los criminales, y recibe el mismo
dinero al final. Los niveles del trabajo quedan para el jugador que lo inició, y la recompensa por completarlo es
para todos. Los pasajeros del taxi, los bienes robados, los viajes de carga y los trabajos de la cantera suman juntos
para la recompensa.

En una carrera conjunta, también una de la historia, el segundo jugador también corre, con sus propios puntos de
control y su propia posición en pantalla. Quien va con un corredor ve la posición de ese corredor. El billar para dos
se juega por dinero: el perdedor le da la apuesta al ganador. Dos jugadores pueden estar en una misma escuela a la
vez: durante una clase el auto del otro jugador no se ve y no estorba.

<p align="center">
  <img src="docs/images/firefighters.gif" width="49%" alt="Los dos camiones de bomberos de los jugadores apagan un auto en llamas">
  <img src="docs/images/ambulance.gif" width="49%" alt="La ambulancia del compañero lleva un paciente al hospital, con otra ambulancia cerca">
  <img src="docs/images/courier.gif" width="49%" alt="El compañero reparte paquetes en BMX como mensajero en Los Santos">
  <img src="docs/images/pool.gif" width="49%" alt="El host y el compañero juegan billar">
</p>

Una actividad se puede convertir en competencia (`Contest`). Dentro de los 20 segundos desde que empieza presiona U,
y los demás jugadores reciben un desafío (Y: sí, N: no). De dos a cuatro jugadores pueden competir en la misma
actividad; los resultados aparecen arriba en la pantalla y al final cada uno sabe quién ganó. Las competencias
funcionan con básquetbol, billar, blackjack, ruleta, la rueda de la fortuna, el baile en un club, el concurso de
lowriders, los eventos del estadio, las carreras y los triatlones.

<p align="center">
  <img src="docs/images/club.gif" width="49%" alt="Una competencia de baile: el host y el compañero bailan en un club, con los dos puntajes arriba">
  <img src="docs/images/8-track.gif" width="49%" alt="Una competencia en el estadio 8-Track: el compañero corre con el marcador arriba, y luego el auto del host">
</p>

### Interiores

Mientras hay partida, los locales con horario (bares, clubes, tiendas de noche) abren a cualquier hora en todos los
juegos, así cualquier jugador entra con o sin el host; al terminar la partida vuelven sus horarios. Las casas
compradas por otro jugador también se pueden abrir. `/tp` y `/tphere` también llevan hacia y desde interiores: se entra
como por la puerta del edificio, y quien está en un vehículo se baja antes.

<p align="center"><img src="docs/images/fork/tp-interior.jpg" alt="Los dos jugadores dentro de Ammu-Nation después de un /tp" width="600"></p>

### Vida ambiental

El sistema `living-world` corre localmente en cada juego: los peatones pueden llevar objetos y hacer pequeñas rutinas
según su tipo y el clima; hay ratas junto a la basura y bandadas de palomas en espacios abiertos. `BarLife` añade
clientes y actividades en varios bares, además de coches que los jugadores pueden robar. La simulación se pausa en
situaciones concurridas o durante misiones e interiores, y se puede apagar o ajustar en F9. Los modelos y animaciones
se incluyen en `assets/living/`; su procedencia y atribución se detallan en «Código de terceros».

### Luces lejanas y distancia de visión (Project2DFX integrado)

SA:Together trae integrado lo que hace Project2DFX, sin instalar `SALodLights.asi` ni Open Limit Adjuster. De noche se
ven a lo lejos las farolas, las ventanas, los puentes y las pistas de la ciudad, que se encienden y apagan con un fundido.
Los objetos también se ven desde más lejos: hasta ×1,5, el máximo seguro sin ampliar las listas del motor. El
horizonte y la niebla quedan los del juego: alargarlos hacía parpadear los modelos lejanos vistos desde el aire. Para
que los modelos lejanos quepan, la memoria de streaming del juego sube de 50 a 256 MB (si otro mod ya puso más, se
respeta), y en las vistas más cargadas la distancia se frena sola. En F9, Ajustes, Juego, hay un interruptor y dos deslizadores, "Distancia de visión" y
"Alcance de las luces" (de 1,0 a 4,0). Se guardan en `coop.ini` [game] como `project2dfx_enabled`,
`project2dfx_draw_distance` y `project2dfx_corona_distance`. Si ya tienes instalado Project2DFX o SALodLights, el
módulo propio se apaga solo para no duplicar el efecto, y el lanzador te propone desactivar el externo.

### Conexión

Si se corta la conexión, el juego vuelve a entrar solo durante un máximo de 3 minutos, al mismo lugar y con la misma
vida, dinero y armas; se cancela en F9. A la izquierda hay un panel de grupo con el nombre, la vida, el chaleco, la
distancia y quién habla de cada compañero. Al entrar se revisan los mods de modloader: si falta alguno del host, no
deja entrar y dice cuáles son (la lista completa queda en `coop\missing-mods.txt`). Al crear la partida, con la casilla
"Exigir mis mods" desmarcada solo avisa y deja entrar.

<p align="center">
  <img src="docs/images/fork/reconexion.jpg" width="49%" alt="Aviso de conexión perdida y reintento automático">
  <img src="docs/images/fork/mods-faltantes.jpg" width="49%" alt="La ventana de conexión indica qué mods del host faltan">
</p>

### Todo lo demás

Hay chat de texto y chat de voz, y cuanto más lejos está el compañero, más bajo suena (con `proximity = 2` en la
sección `[voice]` de `coop.ini`, un compañero a más de 60 m o en otro interior no se oye). El volumen y el silencio de
cada jugador se ajustan en F2 (botón del altavoz) y se recuerdan por su nombre; en F9, Ajustes, Voz, están el modo, la
distancia, el volumen general, los altavoces, el micrófono y su ganancia. Un punto de ruta que un jugador marca en el
mapa aparece en el radar de los demás (con más de un compañero, el de cada uno en el color de su flecha), y una casa
que compra un jugador aparece comprada para todos. Cada uno elige el color de su flecha en la ventana F9 o con
`/blip`, el host también. Los demás ven el apodo de ese jugador en el chat y sobre su cabeza, y su punto de ruta, en
ese color, igual que la ruta del radar hasta él. Sobre la cabeza del compañero se ven su vida, chaleco, arma y
estrellas de búsqueda, o sobre su juguete a control remoto mientras lo maneja. Las guerras de territorio cerca del host
son del host, y las muertes de pandilleros rivales a manos de cualquier jugador las provocan. Un compañero a más de
100 m del host puede empezar su propia guerra, y el host ve en el chat de qué barrio es y cómo terminó. Los trucos de
clima, tráfico, peatones y velocidad del juego funcionan para todos, mientras que los de armas, dinero y salud solo
para el jugador que los escribió. El host puede prohibir los trucos a los compañeros con una casilla en la ventana F9.
Los trucos temáticos, como la fiesta en la playa, cambian los peatones para todos, pero solo el jugador que escribió
el código recibe la ropa y la katana.

Los compañeros cercanos comparten el nivel de búsqueda: sube al nivel más alto del grupo, pero bajarlo sigue siendo
individual. Algunos desafíos (baloncesto, casino, baile, lowriders, estadios, carreras y triatlones) admiten hasta
cuatro jugadores; el billar conserva el formato original de dos.

En F2, el botón "Estadísticas" muestra las de cada jugador en esta sesión: tiempo conectado, muertes, asesinatos,
vehículos destruidos, kilómetros a pie, al volante y en el aire, y dinero ganado.

<p align="center">
  <img src="docs/images/fork/estadisticas.jpg" width="49%" alt="Las estadísticas de la sesión de los dos jugadores en F2">
  <img src="docs/images/chat.jpg" width="49%" alt="El chat de los jugadores y el nombre sobre otro jugador con su vida y arma">
</p>

## Instalación

Se necesita GTA San Andreas versión 1.0 US, limpio o con mods. Si tu juego es de Steam o del Rockstar Games Launcher,
primero bájalo a la 1.0 US, por ejemplo con GTA SA Downgrader.

**Instalación en un clic (recomendada):**

1. Descarga [`sa_together.exe`](https://github.com/rafaconstanzo1-commits/Grand-Theft-Auto-San-Andreas-Co-op/releases/latest/download/sa_together.exe). El enlace siempre da el lanzador de la última
   versión. Ábrelo desde cualquier carpeta (por ejemplo, Descargas) o ponlo antes en la carpeta de GTA San Andreas
   1.0 US.
2. Pulsa **Instalar última versión**. Si no está junto a `gta_sa.exe`, primero pulsa "Seleccionar carpeta de GTA San
   Andreas".

El lanzador descarga el paquete `SA-Together-vX.Y.Z.zip` de esa versión y lo instala. También copia `sa_together.exe`
a la carpeta del juego. Si el juego no tiene cargador ASI, ofrece instalar el de SA:Together (el `vorbisFile.dll`
original queda como `vorbisHooked.dll`). Ese cargador deja escribible el código del juego, como Ultimate ASI
Loader, para que funcionen los plugins antiguos, y cada actualización lo renueva. Después pasa a la pantalla principal, lista para "Jugar SA:Together". En
"Elegir otra versión…" se instala otra versión; una anterior pide confirmación.

**A mano (alternativa):** descarga `SA-Together-vX.Y.Z.zip` desde [la última versión](https://github.com/rafaconstanzo1-commits/Grand-Theft-Auto-San-Andreas-Co-op/releases/latest).

1. Extrae el `.zip` en la carpeta raíz del juego, junto a `gta_sa.exe`; deben quedar allí `coop.asi`,
   `sa_together.exe`, `install.bat` y la carpeta `coop`.
2. Si el juego todavía no tiene cargador ASI, ejecuta `install.bat` desde esa carpeta. Si ya tiene uno (por ejemplo, el
   que trae Widescreen Fix), no hace falta instalar otro.
3. Abre `sa_together.exe` y pulsa "Jugar SA:Together". En el juego, abre la interfaz con F9 y escribe tu apodo.

### El lanzador (`sa_together.exe`)

El lanzador está en español, inglés y ruso: el idioma se elige arriba a la derecha (ES, EN, RU) y es el mismo que usa
el mod en el juego. Su aspecto sigue los menús de San Andreas:
- el logo y "Jugar" en letra de título con contorno negro;
- pestañas y botones en mayúsculas condensadas, con el marcador dorado del juego;
- la barra de descarga como las barras de estadísticas del juego.

Usa fuentes de Windows con tildes, ñ y cirílico: Impact, Bahnschrift Condensed y Segoe UI. Si falta alguna, usa otra
de reserva.

Si el juego o el mod faltan, muestra primero la instalación inicial (ver arriba); la carpeta elegida se recuerda. Con
el mod instalado tiene cuatro pestañas:

- **Inicio:** inicia el juego, activa o desactiva SA:Together sin borrar `coop.ini` ni las partidas (cambia `coop.asi`
  por `coop.asi.disabled`) y decide si el lanzador se cierra o se minimiza al jugar. Si falta el cargador ASI, lo avisa
  y lo instala con un botón.
- **Skins:** añade skins propias (un `.dff` y un `.txd` con el mismo nombre, sueltos o en una carpeta) a `coop\skins`,
  donde las ve la ventana de skins del juego (F4). También las activa, desactiva o borra. Al lado de la lista se ve en
  3D, con sus texturas, la skin elegida: se gira arrastrando con el ratón y se acerca con la rueda.
- **Mods:** lista los otros mods del juego (`.asi`, `.cs` y `.cleo` de la carpeta del juego, `scripts`, `cleo` y
  `modloader` con sus subcarpetas), y permite añadirlos, activarlos, desactivarlos o borrarlos. `coop.asi` no
  aparece: se maneja desde Inicio. La columna "Aviso" marca los que chocan con SA:Together, con el motivo debajo de
  la lista:
  - "Reemplazado por SA:Together": Project2DFX y SALodLights;
  - "Conflicto": SA-MP, otra copia de `coop.asi`, Open Limit Adjuster y fastman92 Limit Adjuster;
  - "Riesgo al cerrar": FramerateVigilante.

  "Desactivar conflictos" los apaga todos de una vez. Inicio también avisa de ellos, y "Jugar" ofrece desactivarlos
  antes de abrir el juego.

  Debajo, "Mods recomendados" muestra mods que van bien con SA:Together, con su nombre, qué mejoran y un botón
  "Descargar" que abre su página oficial:
  - SA - SkyGfx Extended: la luz, los reflejos, las sombras y la vegetación de PS2/Xbox;
  - Real Traffic Fix v2.2 Beta: tráfico más realista (frena en las curvas, esquiva obstáculos, los vehículos grandes
    van por la derecha);
  - Project Props - Map Revival v2.2: objetos del propio juego en las zonas vacías del mapa. No es un `.asi`: su
    carpeta se copia en `modloader` (la contraseña del `.zip` es `libertycity`);
  - Baxotic Limit Adjuster: límites del motor, memoria, distancia de LOD y densidad del tráfico, con un menú en el
    juego (F10 por defecto, se puede cambiar). Su carpeta se copia en `modloader`.

  Los `.asi` se instalan con "Añadir mod…": al elegir uno, también se copia su `.ini` si está al lado. Mientras está
  elegido un mod con aviso, su motivo ocupa el lugar de los recomendados. SkyGfx (`skygfx.asi`, `skygfx1.asi`, `skygfx2.asi`) nunca se marca como conflicto y convive con el
  Project2DFX integrado.- **Versiones:** muestra las versiones publicadas en GitHub con sus notas, y permite instalar una más nueva o volver a
  una anterior. Antes de instalar una versión anterior pide confirmación. De cada versión instala solo el paquete
  `.zip` adjunto, nunca el `sa_together.exe` que lo acompaña ni el código fuente. Una versión sin `.zip` se marca "Sin
  paquete .zip" y no se puede instalar. Si la versión principal cambia, avisa que
  todos los jugadores deben usar la misma. La instalación descarga el paquete, conserva tu `coop.ini` (solo le añade
  las opciones nuevas) y, si el paquete trae otro `sa_together.exe`, el lanzador se reinicia solo para actualizarse.

Al abrirse, el lanzador consulta GitHub en segundo plano y muestra "¡Nueva versión disponible!" cuando hay una más
reciente. Sin internet funciona igual.

No hace falta marcar nada en las propiedades de compatibilidad de `gta_sa.exe`: el mod declara el juego "DPI aware",
así funciona con escalas de Windows por encima del 100 % y con Widescreen Fix. `coop.ini` se puede copiar de un PC a
otro: si su `user_dir` apunta a una carpeta que no existe en este PC, se ignora (queda anotado en `coop\coop.log`) y
las partidas van a `Documentos\GTA San Andreas User Files`.

El historial de cada versión está en [HISTORIAL.md](HISTORIAL.md).

Para actualizar, usa la pestaña Versiones del lanzador o descomprime el nuevo paquete sobre los archivos anteriores. Tu configuración y el progreso de los
compañeros se conservan, y no hace falta volver a ejecutar `install.bat`. Todos los jugadores deben actualizar: las
distintas versiones del mod no se conectan entre sí, y este fork no se conecta con el SA:COOP original.

## Cómo jugar

El host presiona F9, abre la pestaña "Crear partida", elige una partida guardada y hace clic en "Iniciar servidor". Si
el host ya está en el juego, el servidor se crea a partir de la partida actual. Junto a la contraseña, el host elige
cuántos van a jugar: 2, 3 o 4. La casilla "Fuego amigo" sobre el botón permite que los jugadores se hieran entre sí, y
"Permitir sacar cualquier vehículo" activa el spawner libre; durante la partida se cambia con la misma casilla de F9,
junto a la lista de jugadores, y todos lo ven en el chat. Un par de segundos después la ventana muestra un código
como `XXXXX-XXXXX-XXXXX-XXXXX`, que el host envía a sus amigos. El código contiene la dirección IP externa del host,
así que envíalo solo a las personas con las que juegas.

El amigo abre la pestaña "Unirse", pega el código y hace clic en "Conectar". Después, el mundo del host se carga del
lado del amigo. Un amigo en la misma red puede escribir la dirección de la línea "En la misma red" que aparece bajo el
código del host.

<p align="center"><img src="docs/images/menu.jpg" alt="La ventana de SA:COOP en ruso: la pestaña Crear partida con 4 jugadores elegidos" width="600"></p>

La imagen muestra la ventana en ruso. ES arriba a la derecha la cambia a español.

También se puede empezar la historia desde el principio: el último elemento de la lista de partidas es "Partida
nueva". El host juega el prólogo solo, mientras el amigo se conecta de inmediato y espera. Cuando CJ sube a la
bicicleta, el amigo aparece junto a él, y hay una bicicleta para el amigo también. El dinero, las armas, las
habilidades y el aspecto del amigo también empiezan de cero en una partida nueva. Cuando el host vuelve a una partida
anterior, el amigo tiene todo lo que tenía en esa partida.

No hace falta Hamachi ni Radmin. El servidor abre su puerto con UPnP o atraviesa el NAT. Si ninguna de las dos cosas
funciona con sus proveedores de internet, el host puede activar un relé con la línea `turn` de `coop\server.ini`, como
explica la guía.

Cuando el host crea una partida, el mod revisa el Firewall de Windows. Si impediría que los amigos entren al servidor,
Windows pide permiso para hacer cambios, y tras "Sí" el mod permite `coop-server.exe` en todas las redes. Sin eso el
amigo ve que el servidor no responde, incluso en una red doméstica. Si un antivirus borró o bloqueó `coop.asi` o
`coop-server.exe`, agrega la carpeta del juego a sus exclusiones y vuelve a descomprimir el paquete.

## Teclas

| Tecla | Qué hace |
|---|---|
| F9 | la ventana de SA:COOP |
| T | chat: Enter envía un mensaje, Esc cierra el chat |
| B | chat de voz mientras se mantiene la tecla (el modo se elige en la ventana F9) |
| G | subir como pasajero al auto más cercano, por la puerta más cercana |
| Triángulo (mantener) | con mando: subir como pasajero |
| Y / N | sí o no a una pregunta en el centro de la pantalla (/tp, una invitación, un desafío). En el marcador de una misión el host la empieza de inmediato con Y, y en el objetivo de una misión Y deja de esperar a los compañeros |
| Cruceta derecha / izquierda | con mando: lo mismo que Y y N |
| Botón derecho del mouse | en un vehículo con arma: asomarse y apuntar, disparar con el botón izquierdo |
| F2 | los jugadores: dinero, regalar dinero y armas, volumen de voz, estadísticas de la sesión y, con más de dos jugadores, sus números y /tp y /tphere con un clic |
| U | animaciones: emociones, poses, acciones, bailes, animaciones para dos y las propias |
| Botones laterales del mouse | sin acción de fábrica: se asignan a cualquier acción de F9, Ajustes, Teclas, también al micrófono |
| F10 | la rueda de gestos |
| F4 | skins: las personas comunes del juego, los personajes de la historia, los paquetes, las propias y las de los demás jugadores |
| F5 | vehículos personales: hasta 4 autos y 2 aeronaves, el taller de aeronaves y, si el host lo permite, cualquier vehículo con filtro por tipo |
| F7 | ocultar la interfaz y volver a mostrarla |
| Enter / Esc | en una cinemática: proponer saltarla, aceptar / rechazar |

El chat admite los comandos `/help`, `/players`, `/goto x y [z]` (ir a un lugar del mapa: sin z busca el suelo o el
agua, y sin números muestra la posición actual), `/tp` (ir con tu compañero, también dentro de un edificio) y
`/tphere` (traer a tu compañero). Con más de dos jugadores el comando lleva el número del jugador: `/tp 2`,
`/tphere 3`. La ventana F2 muestra los números. `/tpm` lleva a la marca del mapa y `/tpq <número o palabra>` a un
lugar conocido (grove, ls, sf, lv, vm, tfls, loco, tfsf, waa, tflv); `/tpq` solo muestra la lista. Tu compañero responde a `/tp` y `/tphere` con Y o N. El host puede
expulsar a un jugador con `/kick <apodo> [motivo]` y, al crear la partida, desactivar `/tp`, `/tphere` y `/goto`
para los compañeros. El comando `/anims` abre la ventana de animaciones, y `/anims` con un número reproduce esa
animación de inmediato.

Las teclas de chat, pasajero, lista de jugadores, voz y animaciones se cambian en la ventana F9, botón "Ajustes",
donde también se asignan los botones laterales del mouse. Allí también se
eligen el modo del micrófono (mientras se mantiene la tecla, una pulsación lo enciende y apaga, siempre encendido o
apagado) y la opacidad del menú (25–100 %). La sección `[game]` de `coop\coop.ini` puede ocultar la marca del
compañero en el radar (`partner_blip = 0`) y el nombre sobre su cabeza (`name_tags = 0`), para un tiroteo en el que hay
que buscarse. `gps = 0` ahí apaga la ruta por calles hacia el punto de ruta o el destino de la misión que el radar
muestra en un vehículo. Cambia las teclas si, por ejemplo, la T estorba al escribir trucos.

Tres líneas más ayudan a grabar video en modo ventana (`windowed = 1`). `borderless = 1` quita el marco de la ventana,
así una ventana del tamaño de la pantalla parece el juego en pantalla completa. `window_title = ...` le da a la ventana
un título propio, para que el programa de grabación distinga una copia del juego de otra. `clean_screen = 1` en la
sección `[debug]` quita todo lo que dibuja el mod: el chat, los nombres sobre los jugadores y las ventanas.

## Limitaciones

- El progreso con las novias del compañero no se conserva: viene del mundo del host. Las ganancias de los negocios
  del compañero quedan en el mundo común, y cualquier jugador puede recogerlas, como con las del host.
- Las misiones de la historia y las carreras de Cesar corren en el juego del host: una misión no empieza sin el host
  en el marcador. Ahí espera a los demás hasta que el host presiona Y.
- El billar sigue siendo para dos; solo los desafíos compatibles admiten hasta cuatro. Los demás mientras tanto hacen
  otra cosa o miran.
- Durante una misión de la historia del host, el compañero no puede subir a los trenes del host. Fuera de las
  misiones cualquier jugador puede subir a un tren que no maneja otro jugador y manejarlo.
- El compañero recibe el progreso de la historia (nuevas zonas, gimnasios) al cargar el mundo del host. Esto ocurre en
  el marcador de la siguiente misión, o tras 10 minutos sin misiones, y tarda un par de segundos. El compañero conserva
  su posición, armas y progreso.
- El host guarda el perfil del compañero bajo su apodo. Con otro apodo, el dinero y las habilidades empiezan de cero.
- El vendedor de Ammu-Nation, los tiradores del campo de tiro, los crupieres del casino y otras personas que ponen los
  scripts de tiendas y actividades los crea cada juego para su propio jugador. Distintos jugadores pueden verlos
  diferentes.
- Lo que se derriba o rompe en las calles queda así unos minutos, y luego el mapa lo repone, como en el juego normal.
- Si el host y el compañero están los dos detrás de un NAT "simétrico" (común en internet móvil), el código de
  invitación no puede conectarlos sin un relé. Entonces hace falta `turn` o redirigir el puerto 7788/UDP al computador
  del host.
- Cada jugador oye su propio User Track Player. Cuando el conductor pone su música, el pasajero oye la suya, o la radio
  se apaga para él si no tiene.
- Solo se admite `gta_sa.exe` versión 1.0 US. Las instalaciones de los jugadores pueden ser distintas, pero los mods
  que cambian la historia o las partidas guardadas los necesitan todos. Si el `data\script\main.scm` del compañero es
  distinto del del host, el mundo del host no se carga para él, y el mod lo avisa en el chat.
- El mod va en la carpeta del juego, no en la de modloader: desde ahí no arranca, pide mover sus archivos y cierra el
  juego.
- Los mods instalados con modloader funcionan. Cada jugador ve sus propios modelos, texturas y efectos. Un auto que un
  mod agrega con un ID nuevo solo lo ve el jugador que tiene ese mod.
- CLEO, SilentPatch, el limit adjuster de fastman92 y el mod de primera persona (First Person Mod 3.0 de BoPoH) con
  skins propias funcionan. Cuando SA-MP inicia el juego, el mod se desactiva y no estorba.
## Errores e ideas

Los errores, crashes e ideas se reportan en los [Issues](../../issues) de este repositorio: qué pasó, cómo repetirlo,
la versión del mod y qué juego tienes.

Con un reporte de error, adjunta `coop\coop.log` de la carpeta del juego del jugador que tuvo el problema. Si el juego
crasheó, adjunta también `coop\crash.log`, y si no puedes conectarte, el `coop\server-data\server.log` del host. El
registro de la ejecución anterior queda como `coop\coop.old.log`: envíalo si el juego se volvió a abrir después de un
crash. Los reportes de crash más antiguos quedan en `coop\crash.old.log` cuando `crash.log` pasa de 128 KB.

## Compilar desde el código

Se necesita Windows, Python 3.10 o superior y PowerShell. Un script descarga el compilador (llvm-mingw) en la carpeta
`toolchain`:

```
powershell -ExecutionPolicy Bypass -File tools/get-toolchain.ps1
python tools/build.py          # coop.dll, coop-server.exe, vorbisFile.dll y sa_together.exe en build/release/bin
python tools/build.py dist     # lo mismo más el paquete listo dist/SA-COOP.zip
python tools/fsd_check.py      # revisa las dependencias entre capas
python tools/i18n_check.py     # revisa que cada texto del juego tenga su versión en inglés
python tools/spanish_check.py  # revisa que cada texto tenga su versión en español
```

GitHub Actions compila cada push y guarda el paquete en los artefactos de la compilación. Una etiqueta como `v0.2.0`
publica una versión con `SA-Together-vX.Y.Z.zip` adjunto y sus notas de HISTORIAL.md.

## Estructura del proyecto

El código sigue Feature-Sliced Design. Cada uno de los cuatro programas es una aplicación aparte con las capas `app`,
`pages`, `widgets`, `features`, `entities` y `shared`, y el código que comparten está en `src/common`.

```
src/
├── client/        coop.asi, corre dentro del juego
│   ├── app/       punto de entrada, bucle principal, parches del juego
│   ├── pages/     las ventanas (F9, F2, F4, F5, animaciones)
│   ├── widgets/   lo que se dibuja sobre el juego
│   ├── features/  historia y cinemáticas, progreso, garajes, voz, clima, paracaídas, estadísticas y más
│   ├── entities/  sesión, jugador, vehículo, vehículos personales, peatón, misión, perfil
│   └── shared/    envoltorios del motor, red, dibujo y entrada, configuración y traducciones
├── server/        coop-server.exe, el servidor para 2 a 4 jugadores
├── loader/        vorbisFile.dll, el cargador ASI para un juego limpio
├── launcher/      sa_together.exe, el lanzador: jugar, skins, mods y versiones de GitHub
└── common/        protocolo, red, registro y utilidades para todos
```

Una capa solo incluye las capas de abajo y su propia porción, lo que revisa `tools/fsd_check.py`. La arquitectura y el
protocolo se describen en [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Código de terceros

- [ENet](http://enet.bespin.org) (licencia MIT): transporte de red, `third_party/enet`.
- [MinHook](https://github.com/TsudaKageyu/minhook) (licencia BSD 2-Clause): intercepción de funciones, `third_party/minhook`.
- [Font Awesome Free](https://fontawesome.com) (licencia CC BY 4.0): el icono de micrófono del chat de voz,
  `src/client/features/voice/ui/microphone.svg`.
- [llvm-mingw](https://github.com/mstorsjo/llvm-mingw): el compilador, que se descarga al compilar.
- [Project2DFX](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX) de ThirteenAG (licencia MIT): la lista de luces
  de cada modelo (`SALodLights.dat`), en `third_party/project2dfx/lodlights.dat`. El paquete la instala como
  `coop\data\lodlights.dat`. El código que dibuja las luces es propio de SA:Together.
- Los recursos de vida ambiental proceden de Busy Pedestrians: Peds Events Project, Rats at the trash can y Birds,
  de ArtemQa146. Los archivos usados por el mod están en `assets/living/`; el paquete de Birds está en `birds/`.
- Las animaciones de la pestaña Paquetes (`package/coop/packs`) vienen de mods de otros autores, solo las animaciones
  nuevas de cada uno: Salute de KOT33 ([LibertyCity](https://libertycity.net/files/gta-san-andreas/94399-salute.html)), el saludo de GTA V de Alexander (Skone Modding)
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/98406-military-greeting-mod-gta-v-to-sa.html)), rap de Aleksey_Move
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/79275-animation-rapping.html)), poses de Androsz y mrandres5555
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/132610-new-static-animations.html)), poses en el suelo de Ruslan Konorov
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/132637-static-animations.html)), acciones de espera de GTA LCS convertidas por Mystertv y Junior_Djjr
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/140391-new-idle-animations-from-gta-lcs.html)), bailes disco de GRAF MC
  ([1](https://libertycity.net/files/gta-san-andreas/119882-anim-dance.html), [2](https://libertycity.net/files/gta-san-andreas/127294-anim-dance-v2.html)), bailes de fiesta de ATField02_GR
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/242533-new-dance-animations.html)), breakdance y trucos de Arch
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/26294-new-moves-breakdance-somersaults-and-more.html)), acrobacias de Spirit
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/34680-acrostreet-and-tricking-mod-v1.html)), parkour de Paul_Cortez
  ([MTA wiki](https://wiki.multitheftauto.com/wiki/EngineLoadIFP)).
- Las skins de la pestaña Paquetes de F4 (`package/coop/skinpacks`) vienen de mods de otros autores con su permiso,
  solo los modelos nuevos de cada uno: las pandillas Families, Ballas, Vagos y Aztecas de CemeteryBlunts con recursos de Endochronic,
  Cleon77, INNOCENT KILLAZ, Flaqko, Vados, Qube, Thiago555aug y Junior_Djjr ([1](https://libertycity.net/files/gta-san-andreas/207900-hq-families-pack-rosa-quality.html),
  [2](https://libertycity.net/files/gta-san-andreas/206135-hq-ballas-pack-rosa-quality.html), [3](https://libertycity.net/files/gta-san-andreas/203021-hq-vagos-pack-rosa-quality.html),
  [4](https://libertycity.net/files/gta-san-andreas/210958-hq-aztecas-pack-rosa-quality.html)), peatones quitados del juego de
  Jéssica Natália, Junior_Djjr y falsenail ([LibertyCity](https://libertycity.net/files/gta-san-andreas/179162-restored-unused-peds-unoffical-update.html)),
  peatones beta de Camel, Shiro_Mori, Babayka, Felo23, lk_1997_kl, Pobeda1945X2, Artur$MD, Cleoude y badboy_zay reunidos por Elmos
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/231970-beta-peds-restored.html)), y las pandillas San Fierro Rifa, Da Nang Boys,
  Tríadas, mafias italiana y rusa y Angels of Death MC del paquete de wizvich con recursos de CemeteryBlunts, SlingShot753,
  TylerNixon, DannyMODS, OgGato, DanXVII, MinnieMan121249, Persh, Stacks, Exocemetry, Jeansowaty y Thiago555aug
  ([LibertyCity](https://libertycity.net/files/gta-san-andreas/240761-criminal-peds-vary.html)).
- Las direcciones y estructuras del motor se verificaron con [gta-reversed](https://github.com/gta-reversed/gta-reversed)
  y [plugin-sdk](https://github.com/DK22Pac/plugin-sdk).

## Licencia

Este fork se basa en [SA:COOP](https://github.com/Karimov-Akbar/sa-coop), publicado bajo licencia MIT, y se distribuye
bajo la misma licencia (ver [LICENSE](LICENSE)). ENet, MinHook y el icono de Font Awesome tienen sus propias
licencias, y sus textos están en `third_party` y en la carpeta `coop\licenses` del paquete.

Este proyecto no está afiliado a Rockstar Games ni a Take-Two Interactive. Necesitas tu propia copia de GTA San
Andreas, y el repositorio no contiene archivos del juego.
