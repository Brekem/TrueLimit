# TrueLimit

**Un limitador de cuadros que entiende la generación de cuadros.** Por Brekem.

En casi todos los juegos, si prendes la generación de cuadros (FSR 3, XeFG, DLSS-G...) con límite de 60, salen 60 reales
+ 60 inventados = 120, que pelea con la sincronización vertical y da tirones. Con TrueLimit, límite 60 y generación 2x
dan **30 reales + 30 inventados = 60**, parejos.

- Un solo archivo C++17 (`include/truelimit.h`), sin dependencias, licencia MIT.
- Limita los cuadros reales a `meta de pantalla / multiplicador`, con la sincronización vertical y la tasa **exacta**
  del monitor (59.94 Hz no es 60; `tl::DetectRefreshHz()` la lee en Windows).
- **Regla del 50%:** nunca planea más de un cuadro inventado por cada real (3x o 4x se usa como 2x). No puede frenar a
  un generador que esté en 3x por su cuenta, pero si le pasas el conteo lo avisa (`over_half_generated`) para que el
  juego lo baje.
- Ritmo preciso, con modo de bajo consumo (`spin_ms = 0`) para laptops; después de un tirón no recupera con ráfaga.
- Estadísticas que se pueden leer desde otro hilo: reales, inventados y en pantalla del último segundo (reacciona al
  cambiar de escena), y 1% bajo y qué tan parejo va de los últimos 1000 cuadros. Los inventados salen marcados como
  estimados si el juego no le pasa el conteo real.
- Avisa cuando la PC no aguanta la meta mirando los cuadros lentos, no el promedio, y sugiere una meta que sí aguante
  pareja (60 Hz: 60 → 30 → 20). Con `BeforePresent()` no confunde la espera de la sincronización vertical con trabajo;
  sin eso, y con la sincronización prendida, no opina en vez de equivocarse.
- `Configure()` se puede llamar en cada cuadro: solo empieza de cero si cambian los valores.

Ejemplos para tu propio bucle, Unreal, Godot y Unity en [examples/engines.md](examples/engines.md).

**Límites honestos:** decide cuándo empieza cada cuadro real; no inventa cuadros. Las pruebas usan trabajo falso de
CPU: que llegue parejo a la pantalla se mide en un juego de verdad. Si tu FSR ya frena el juego con la sincronización
vertical, mide antes de usar los dos juntos. 30 + 30 se ve como 60 pero responde como 30. En Unreal lo práctico es la
cuenta (`RealFrameTarget()` en el límite del motor); el ritmo preciso de `Wait()` sirve más en motores propios.
`DetectRefreshHz()` lee solo el monitor principal y, con G-Sync/FreeSync, da la tasa máxima. En Windows anterior a
Windows 10 (1803) el ritmo es menos exacto.

Licencia MIT © 2026 Brekem.
