# Brekem Generation

**Un limitador de cuadros que entiende la generación de cuadros.**

En casi todos los juegos, si prendes la generación de cuadros (FSR 3, XeFG, DLSS-G...) con límite de 60, salen 60 reales
+ 60 inventados = 120, que pelea con la sincronización vertical y da tirones. Con Brekem Generation, límite 60 y
generación 2x dan **30 reales + 30 inventados = 60**, parejos.

- Un solo archivo C++17 (`include/brekem_generation.h`), sin dependencias, licencia MIT.
- Limita los cuadros reales a `meta de pantalla / multiplicador`, tomando en cuenta la sincronización vertical.
- **Nunca más del 50% inventado:** si piden 3x o 4x se usa 2x, y avisa si el generador reporta más inventados que reales.
- Ritmo preciso: temporizador de alta resolución más una espera corta al final; después de un tirón no recupera con
  una ráfaga de cuadros rápidos.
- Cuenta reales, inventados y en pantalla, el 1% bajo y qué tan parejo va.
- Avisa cuando la PC no aguanta la meta y sugiere una que sí aguante pareja (60 Hz: 60 → 30 → 20).

Ejemplos para tu propio bucle, Unreal, Godot y Unity en [examples/engines.md](examples/engines.md).

**Límites:** decide cuándo empieza cada cuadro real; no inventa cuadros ni cambia cómo los inventa el FSR. 30 + 30 se
ve como 60 pero responde como 30.

Licencia MIT © 2026 Brekem.
