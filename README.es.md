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
- Estadísticas de los últimos 1000 cuadros reales (reales, inventados, en pantalla, 1% bajo, qué tan parejo va), que
  se pueden leer desde otro hilo.
- Avisa cuando la PC no aguanta la meta mirando los cuadros lentos, no el promedio, y sugiere una meta que sí aguante
  pareja (60 Hz: 60 → 30 → 20).

Ejemplos para tu propio bucle, Unreal, Godot y Unity en [examples/engines.md](examples/engines.md).

**Límites honestos:** decide cuándo empieza cada cuadro real; no inventa cuadros. Las pruebas usan trabajo falso de
CPU: que llegue parejo a la pantalla se mide en un juego de verdad. Si tu FSR ya frena el juego con la sincronización
vertical, mide antes de usar los dos juntos. 30 + 30 se ve como 60 pero responde como 30.

Licencia MIT © 2026 Brekem.
