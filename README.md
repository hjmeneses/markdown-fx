# Markdown FX

*Animated Markdown titles for OBS: a native source with GPU effects and a Canva-style dock.*

Fuente nativa para **OBS Studio** (C++ y Qt) que dibuja Markdown con estilo y anima los títulos en la GPU: ondas, glitch, arcoíris, neón, contorno, eco, píldora y más. Se edita desde un dock estilo Canva, con plantillas, Google Fonts bajo demanda y tarjetas de efectos.

![Una escena hecha con Markdown FX: título con ondas y aurora, lista con luz por el contorno, tabla con neón y destello, insignia EN VIVO](docs/images/escena.webp)

*[English below](#english)*

## Qué hace

- **Fuente `Markdown FX`:** Markdown con GFM (tablas, tachado, listas de tareas) convertido con [MD4C](https://github.com/mity/md4c) y dibujado con [litehtml](https://github.com/litehtml/litehtml) en un hilo aparte, así que OBS no se traba al escribir. No usa Browser Source ni CEF.
- **Capas:** una fuente puede tener varias capas de Markdown, cada una con su posición, fuente, tamaño, color y opacidad, y agruparlas.
- **Dock estilo Canva:** barra contextual (fuente, tamaño, negrita, color, alineación, posición), panel **Texto** con plantillas listas (título animado, tercio inferior, neón, empezamos, cita, tabla de estado, lista del día…), panel **Efectos** con tarjetas, panel **Animar** (entrada y salida de cada capa) y panel **Capas**. Doble clic en una capa edita su texto sin el código de los efectos (se conservan y se cambian en Efectos); **Ctrl + doble clic** o el botón `</>` abre el Markdown completo. Deshacer y rehacer en todo.
- **Google Fonts:** un catálogo de ~60 familias por categoría. La primera vez que eliges una se descarga sola y queda guardada en la carpeta de configuración del plugin; no se instala nada en el sistema.
- **17 efectos de GPU** para los títulos, combinables (hasta 6 por título).

## Efectos

![Los 17 efectos, cada uno aplicado a su propio nombre, y una combinación](docs/images/efectos.webp)

![Los efectos animados: wavy, rainbow, aurora, glitch, pulse y trace](docs/images/animados.webp)

Se aplican desde el panel **Efectos** o escribiéndolos al final de un título:

```markdown
# Bienvenidos al directo {fx=wavy+aurora+glow speed=0.4 glow=0.35}
# EN VIVO {fx=pill bg=#E11D48E6}
# Mi marca {fx=gradient colors=#FDE047,#F97316,#DB2777 angle=90}
# Neón {fx=neon+lift shadow=0.6}
```

| Efecto | Qué hace | Parámetros |
|---|---|---|
| `wavy` | Ondas que recorren las letras | `amplitude` (0–64 px), `frequency` (0–4), `speed` |
| `glitch` | Cortes y separación RGB a saltos | `glitch` (0–1), `speed` |
| `rainbow` | Degradado arcoíris en movimiento | `speed` |
| `aurora` | Degradado suave tipo aurora | `speed` |
| `crystal` | Letras de vidrio que refractan lo que hay detrás, con el tinte del color del texto | `blur` (0–40 px), `refraction` (−100–100 px) |
| `gradient` | Degradado con tus colores (de 2 a 4), en el ángulo que quieras; quieto o en movimiento | `colors=#RRGGBB,#RRGGBB[,…]`, `angle` (0–360°), `flow` (−2–2, 0 = quieto) |
| `hollow` | Solo el contorno de las letras | `stroke` (0.5–12 px) |
| `pulse` | Late suavemente | `speed` |
| `echo` | Copias desfasadas detrás | `echo` (0–64 px) |
| `glow` | Resplandor | `glow` (0–1) |
| `neon` | Tubo de neón con el color del texto | `glow` (0–1) |
| `flare` | Destello anamórfico: una raya de luz que cruza a la altura de las letras (de [JJAnamorphic Lens](https://github.com/hjmeneses/jjanamorphic-lens)) | `flare` (0–1) |
| `trace` | Una luz que recorre el contorno de cada letra y sus huecos, con resplandor del color del texto (de [Light Trace](https://github.com/hjmeneses/light-trace)) | `trail` (0.05–1), `speed` |
| `lift` | Sombra flotante debajo | `shadow` (0–1) |
| `pill` | Fondo de píldora ajustado al texto | `bg=#RRGGBB[AA]` |
| `glass` | Placa de vidrio que desenfoca y refracta lo que hay detrás | `bg=#RRGGBB[AA]` (tinte), `blur`, `refraction` |
| `squircle` | Fondo con esquinas de superelipse (squircle) | `bg=#RRGGBB[AA]` |

Se escriben en el orden de la cadena: geometría (`wavy` o `glitch`) → color (`rainbow`, `aurora`, `crystal` o `gradient`) → `hollow` → `pulse` → `echo` → luz (`glow` o `neon`) → `flare` → `trace` → `lift` → fondo (`pill`, `glass` o `squircle`). De cada grupo entre paréntesis va uno solo. Si algo no cuadra, el dock lo avisa.

`glass` y `crystal` leen la escena donde está la fuente, sin la fuente, igual que [Live Glass](https://github.com/hjmeneses/live-glass): siguen a la fuente si la mueves, escalas, rotas o recortas. Cuestan dibujar la escena una vez más por cuadro (una vez por fuente, no por título). Lo que hay debajo dentro de la misma fuente (otras capas) no se ve a través del vidrio. Donde no hay escena detrás (la vista previa del dock, un proyector de la fuente sola) se dibuja un vidrio aproximado.

## Animaciones de entrada y salida

Cada capa puede tener su propia animación de entrada y de salida, completa o por línea, palabra o letra. La salida es la entrada al revés: una capa que entra subiendo sale bajando por donde llegó.

![La escena de ejemplo entrando: el título palabra por palabra, la agenda y la tabla línea por línea, EN VIVO letra por letra; luego sale con desvanecido](docs/images/animaciones.webp)

| Tipo | Qué hace |
|---|---|
| `fade` | Aparece / se desvanece |
| `rise` | Sube desde abajo |
| `drop` | Baja desde arriba |
| `slide-left` | Llega desde la derecha |
| `slide-right` | Llega desde la izquierda |
| `pop` | Crece con un pequeño rebote |
| `zoom` | Se acerca desde un poco más grande |
| `wipe` | Se descubre de izquierda a derecha |
| `blur` | Pasa de desenfocada a nítida |
| `typewriter` | Máquina de escribir: aparece letra por letra, sin movimiento |

**Por capa, línea, palabra o letra:** con **Por** (`by` en el JSON) la animación se aplica a cada línea, palabra o letra por separado, una tras otra: las palabras suben de a una, las letras rebotan en cadena. La capa tarda lo mismo sea cual sea la unidad: la última pieza termina al final de la Duración. Lo que no es texto (el brillo de un efecto, una viñeta, un borde de tabla) se mueve con la pieza más cercana, así que la capa en reposo queda idéntica.

**Cuándo se reproducen:**

- **Entrada:** cuando la fuente sale al aire (cambias a su escena o la muestras).
- **Salida con el ojo de la lista de Fuentes:** en la fuente, clic derecho → **Transición al ocultar** → **Markdown FX: animación**, con la duración que quieras (por ejemplo 1000 ms). Mientras dura esa transición OBS sigue dibujando la fuente y la salida de cada capa se ajusta a ella. En **Transición al mostrar** hace la entrada.
- **Atajos:** en Ajustes → Atajos, cada fuente tiene **Markdown FX: animación de entrada** y **de salida**. Al terminar la salida la fuente se oculta (se apaga su ojo en Fuentes) en las escenas que están en pantalla; al volver a mostrarla hace su entrada.

Se eligen en la pestaña **Animar** del dock: con una capa seleccionada, **Entrada** o **Salida**, una tarjeta (al pasar el mouse muestra su animación), **Por** (capa, línea, palabra o letra), **Duración** y **Retraso**. Con Retraso las capas entran una tras otra. **▶ Ver entrada / Ver salida** reproduce la de todas las capas en el lienzo del dock (y en **Vista GPU**, con el render real, sobre una copia privada de la fuente), sin tocar lo que sale al aire. **▶ Ver en la fuente** la dispara en la fuente real de OBS: se ve en la vista previa de OBS y, si la fuente está al aire, en la transmisión; al terminar una salida la fuente se oculta.

**Lanzador.** Para disparar animaciones durante la transmisión sin tener abierto el dock grande, abre **Paneles → Markdown FX: lanzador**: una barra delgada con un botón por cada fuente Markdown FX de la escena al aire (en Modo Estudio, la de Programa; incluye grupos y escenas anidadas). ● = visible, ○ = oculta. Un clic en una fuente oculta la muestra con su entrada; en una visible reproduce su salida y la oculta al terminar, aunque no tenga configurada la transición al ocultar. Mientras anima, una barrita muestra el avance y otro clic se ignora. **✎ Panel** abre el dock de Markdown FX. Las fuentes que no caben quedan en **⋯**.

En la composición (Propiedades de la fuente → Composición JSON) quedan así, en cada capa:

```json
"animIn":  { "type": "rise", "duration": 0.8, "delay": 0, "by": "word" },
"animOut": { "type": "fade", "duration": 0.5, "delay": 0 }
```

`by` es `layer` (si falta), `line`, `word` o `letter`.

## Ejemplos

En [`examples/`](examples/) hay Markdown listo para pegar en una capa (inicio de stream, agenda, tabla de estado, insignia EN VIVO) y la composición completa de la captura de arriba.

## Instalación

Descarga la versión más reciente en [Releases](https://github.com/hjmeneses/markdown-fx/releases/latest):

- **Windows:** con OBS cerrado, descomprime `markdown-fx-*-windows-x64.zip` en `C:\ProgramData\obs-studio\plugins\` (queda `C:\ProgramData\obs-studio\plugins\markdown-fx\bin` y `\data`).
- **macOS:** instala `markdown-fx-*-macos-universal.pkg`.
- **Linux (Ubuntu):** `sudo apt install ./markdown-fx-*-x86_64-linux-gnu.deb`.

Abre OBS, agrega una fuente **Markdown FX** y activa el dock en **Paneles → Markdown FX**.

### Compilar

Igual que la [plantilla oficial de plugins de OBS](https://github.com/obsproject/obs-plugintemplate), con Qt:

```powershell
cmake --preset windows-x64
cmake --build build_x64 --config RelWithDebInfo
```

Para instalar lo compilado, con OBS cerrado copia `build_x64\rundir\RelWithDebInfo\markdown-fx.dll` a `C:\ProgramData\obs-studio\plugins\markdown-fx\bin\64bit\` y el contenido de `build_x64\rundir\RelWithDebInfo\markdown-fx\` a `C:\ProgramData\obs-studio\plugins\markdown-fx\data\`.

## Plataformas

- **Windows:** dibuja con Direct2D y DirectWrite, y descarga las fuentes con WinHTTP.
- **macOS y Linux:** dibujan con QPainter y descargan con libcurl. Se compilan en CI. En Linux (Ubuntu 26.04) se probó el render y la descarga de fuentes fuera de OBS; todavía falta probarlo dentro de OBS en Linux y en una Mac.

La forma de dibujar se elige al compilar con `-DMDFX_RENDERER=d2d` o `qt`. `qt` también funciona en Windows.

## Transparencia y uso de IA

Siguiendo las [directrices de recursos de OBS](https://obsproject.com/forum/resources/) y la [política de IA de OBS Studio](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **Asistencia de IA:** Este plugin se desarrolló con apoyo de asistentes de programación de IA para la implementación en C++/Qt (fuente, render de Markdown, efectos de GPU, dock y descarga de fuentes), CI y documentación, bajo dirección, revisión y pruebas del autor.
- **Verificación y pruebas:** Probado en vivo en OBS Studio 33 en Windows: cada efecto revisado con capturas reales, y el dock probado en ancho completo y angosto.

---

## English

A native **OBS Studio** source (C++ and Qt) that renders styled Markdown and animates its headings on the GPU: waves, glitch, rainbow, neon, outline, echo, pill and more. It is edited from a Canva-style dock, with templates, on-demand Google Fonts and effect cards.

![A scene made with Markdown FX: a heading with waves and aurora, a list with light running along its outline, a table with neon and flare, an ON AIR badge](docs/images/escena.webp)

### What it does

- **`Markdown FX` source:** GFM Markdown (tables, strikethrough, task lists) parsed with [MD4C](https://github.com/mity/md4c) and laid out with [litehtml](https://github.com/litehtml/litehtml) on a background thread, so OBS does not stall while you type. No Browser Source or CEF.
- **Layers:** one source can hold several Markdown layers, each with its own position, font, size, colour and opacity, and they can be grouped.
- **Canva-style dock:** a contextual toolbar (font, size, bold, colour, alignment, position), a **Text** panel with ready-made templates (animated title, lower third, neon, starting soon, quote, status table, checklist…), an **Effects** panel with cards, an **Animate** panel (entrance and exit of each layer) and a **Layers** panel. Double-click a layer to edit its text without the effect code (the effects are kept, and changed in Effects); **Ctrl + double-click** or the `</>` button opens the full Markdown. Undo and redo for everything.
- **Google Fonts:** a catalog of ~60 families by category. A family downloads by itself the first time you pick it and is cached in the plugin's config folder; nothing is installed system-wide.
- **17 GPU effects** for headings, combinable (up to 6 per heading).

### Effects

![The 17 effects, each applied to its own name, and a combination](docs/images/efectos.webp)

![The animated effects: wavy, rainbow, aurora, glitch, pulse and trace](docs/images/animados.webp)

Apply them from the **Effects** panel or write them at the end of a heading:

```markdown
# Welcome to the stream {fx=wavy+aurora+glow speed=0.4 glow=0.35}
# ON AIR {fx=pill bg=#E11D48E6}
# My brand {fx=gradient colors=#FDE047,#F97316,#DB2777 angle=90}
# Neon {fx=neon+lift shadow=0.6}
```

| Effect | What it does | Parameters |
|---|---|---|
| `wavy` | Waves running through the letters | `amplitude` (0–64 px), `frequency` (0–4), `speed` |
| `glitch` | Jumpy cuts and RGB split | `glitch` (0–1), `speed` |
| `rainbow` | Moving rainbow gradient | `speed` |
| `aurora` | Soft aurora-like gradient | `speed` |
| `crystal` | Glass letters that refract what is behind them, tinted with the text colour | `blur` (0–40 px), `refraction` (−100–100 px) |
| `gradient` | A gradient with your own colours (2 to 4) at any angle; still or moving | `colors=#RRGGBB,#RRGGBB[,…]`, `angle` (0–360°), `flow` (−2–2, 0 = still) |
| `hollow` | Only the outline of the letters | `stroke` (0.5–12 px) |
| `pulse` | Gentle heartbeat | `speed` |
| `echo` | Offset copies behind | `echo` (0–64 px) |
| `glow` | Glow | `glow` (0–1) |
| `neon` | Neon tube in the text colour | `glow` (0–1) |
| `flare` | Anamorphic flare: a streak of light crossing at the height of the letters (from [JJAnamorphic Lens](https://github.com/hjmeneses/jjanamorphic-lens)) | `flare` (0–1) |
| `trace` | A light running along the outline of each letter and its holes, glowing in the text colour (from [Light Trace](https://github.com/hjmeneses/light-trace)) | `trail` (0.05–1), `speed` |
| `lift` | Floating shadow underneath | `shadow` (0–1) |
| `pill` | Pill background fitted to the text | `bg=#RRGGBB[AA]` |
| `glass` | A glass plate that blurs and refracts what is behind it | `bg=#RRGGBB[AA]` (tint), `blur`, `refraction` |
| `squircle` | Background with superellipse (squircle) corners | `bg=#RRGGBB[AA]` |

Write them in chain order: geometry (`wavy` or `glitch`) → colour (`rainbow`, `aurora`, `crystal` or `gradient`) → `hollow` → `pulse` → `echo` → light (`glow` or `neon`) → `flare` → `trace` → `lift` → background (`pill`, `glass` or `squircle`). Only one from each group in parentheses. If something does not fit, the dock tells you.

`glass` and `crystal` read the scene where the source sits, without the source, just like [Live Glass](https://github.com/hjmeneses/live-glass): they follow the source when you move, scale, rotate or crop it. They cost drawing the scene one more time per frame (once per source, not per heading). What lies underneath inside the same source (other layers) does not show through the glass. Where there is no scene behind (the dock preview, a projector of the source alone) an approximate glass is drawn.

### Entrance and exit animations

Each layer can have its own entrance and exit animation, whole or by line, word or letter. The exit is the entrance played backwards: a layer that rises in drops out the way it came.

![The example scene coming in: the heading word by word, the agenda and the table line by line, ON AIR letter by letter; then it fades out](docs/images/animaciones.webp)

| Type | What it does |
|---|---|
| `fade` | Fades in / out |
| `rise` | Rises from below |
| `drop` | Drops from above |
| `slide-left` | Comes in from the right |
| `slide-right` | Comes in from the left |
| `pop` | Grows with a small bounce |
| `zoom` | Comes closer from slightly larger |
| `wipe` | Is uncovered from left to right |
| `blur` | Goes from blurred to sharp |
| `typewriter` | Typewriter: appears letter by letter, without movement |

**By layer, line, word or letter:** with **By** (`by` in the JSON) the animation applies to each line, word or letter separately, one after another: words rise one at a time, letters bounce in a chain. The layer takes the same time whatever the unit: the last piece ends at the end of the Duration. What is not text (an effect's glow, a bullet, a table border) moves with the nearest piece, so the layer at rest is identical.

**When they play:**

- **Entrance:** when the source goes live (you switch to its scene or show it).
- **Exit with the eye in the Sources list:** on the source, right-click → **Hide Transition** → **Markdown FX: animation**, with the duration you want (for example 1000 ms). While that transition runs OBS keeps drawing the source and each layer's exit is fitted into it. As a **Show Transition** it plays the entrance.
- **Hotkeys:** in Settings → Hotkeys, each source has **Markdown FX: entrance animation** and **exit animation**. When the exit ends the source is hidden (its eye in Sources turns off) in the scenes on screen; showing it again plays its entrance.

They are picked in the dock's **Animate** tab: with a layer selected, **Entrance** or **Exit**, a card (hovering it plays its animation), **By** (layer, line, word or letter), **Duration** and **Delay**. With Delay the layers come in one after another. **▶ Play entrance / Play exit** plays it for every layer on the dock's canvas (and in **GPU Preview**, with the real render, on a private copy of the source), without touching what is on air. **▶ Play on the source** triggers it on the real OBS source: it shows in OBS's preview and, if the source is on air, in the stream; when an exit ends the source is hidden.

**Launcher.** To trigger animations during a stream without the big dock open, open **Docks → Markdown FX: launcher**: a thin bar with one button per Markdown FX source in the scene on air (in Studio Mode, the Program scene; groups and nested scenes included). ● = visible, ○ = hidden. A click on a hidden source shows it with its entrance; on a visible one it plays its exit and hides it when it ends, even with no hide transition set. While it animates, a thin bar shows the progress and further clicks are ignored. **✎ Panel** opens the Markdown FX dock. Sources that do not fit go to **⋯**.

In the composition (source Properties → Composition JSON) they look like this, on each layer:

```json
"animIn":  { "type": "rise", "duration": 0.8, "delay": 0, "by": "word" },
"animOut": { "type": "fade", "duration": 0.5, "delay": 0 }
```

`by` is `layer` (when missing), `line`, `word` or `letter`.

### Examples

[`examples/`](examples/) has Markdown ready to paste into a layer (stream start, agenda, status table, ON AIR badge) and the full composition of the capture above.

### Installation

Download the latest version from [Releases](https://github.com/hjmeneses/markdown-fx/releases/latest):

- **Windows:** with OBS closed, unzip `markdown-fx-*-windows-x64.zip` into `C:\ProgramData\obs-studio\plugins\` (you get `C:\ProgramData\obs-studio\plugins\markdown-fx\bin` and `\data`).
- **macOS:** install `markdown-fx-*-macos-universal.pkg`.
- **Linux (Ubuntu):** `sudo apt install ./markdown-fx-*-x86_64-linux-gnu.deb`.

Open OBS, add a **Markdown FX** source and turn on the dock in **Docks → Markdown FX**.

#### Build

Like the official [OBS plugin template](https://github.com/obsproject/obs-plugintemplate), with Qt:

```powershell
cmake --preset windows-x64
cmake --build build_x64 --config RelWithDebInfo
```

To install what you built, with OBS closed copy `build_x64\rundir\RelWithDebInfo\markdown-fx.dll` to `C:\ProgramData\obs-studio\plugins\markdown-fx\bin\64bit\` and the contents of `build_x64\rundir\RelWithDebInfo\markdown-fx\` to `C:\ProgramData\obs-studio\plugins\markdown-fx\data\`.

### Platforms

- **Windows:** renders with Direct2D and DirectWrite, and downloads fonts with WinHTTP.
- **macOS and Linux:** render with QPainter and download with libcurl. They are built in CI. On Linux (Ubuntu 26.04) rendering and font downloads were tested outside OBS; they still need a try inside OBS on Linux and on a Mac.

The renderer is picked at build time with `-DMDFX_RENDERER=d2d` or `qt`. `qt` also works on Windows.

### Development Transparency & AI Disclosure

In compliance with the [OBS Project Resource Guidelines](https://obsproject.com/forum/resources/) and the [OBS AI/Machine Learning Policy](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **AI Assistance:** This plugin was developed with the assistance of AI coding tools for the C++/Qt implementation (source, Markdown rendering, GPU effects, dock, and font downloads), CI, and documentation, under the author's direction, review, and testing.
- **Verification & Testing:** Tested live in OBS Studio 33 on Windows: every effect checked with real captures, and the dock tested at full and narrow widths.

## License

GPL-2.0-or-later
