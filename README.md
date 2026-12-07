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

Se eligen en la pestaña **Animar** del dock: con una capa seleccionada, **Entrada** o **Salida**, una tarjeta (al pasar el mouse muestra su animación), **Por** (capa, línea, palabra o letra), **Duración** y **Retraso**. Con Retraso las capas entran una tras otra. **▶ Ver entrada / Ver salida** reproduce la de todas las capas en el lienzo del dock (y en **Vista GPU**, con el render real, sobre una copia privada de la fuente), sin tocar lo que sale al aire. **Reproducir en la fuente** la dispara en la fuente real de OBS: se ve en la vista previa de OBS y, si la fuente está al aire, en la transmisión; al terminar una salida la fuente se oculta.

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

A native **OBS Studio** source (C++ / Qt) that renders styled Markdown and animates its headings on the GPU, edited from a Canva-style dock.

- **Markdown FX source:** GFM Markdown parsed with MD4C and laid out with litehtml on a background thread; no Browser Source or CEF. Several Markdown layers per source, each with its own position, font, size, colour and opacity, and groups.
- **Canva-style dock:** contextual toolbar, a **Text** panel with ready-made templates (animated title, lower third, neon, starting soon, quote, status table, checklist…), an **Effects** panel with cards, an **Animate** panel (entrance and exit of each layer) and a **Layers** panel. Double-click a layer to edit its text without the effect code (kept, and changed in Effects); **Ctrl + double-click** or the `</>` button opens the full Markdown. Full undo/redo.
- **Google Fonts:** a catalog of ~60 families. A family is downloaded the first time you pick it and cached in the plugin's config folder; nothing is installed system-wide.
- **17 GPU effects** for headings, up to 6 per heading, from the Effects panel or written after a heading: `# Live now {fx=wavy+aurora+glow speed=0.4}`. Effects: `wavy`, `glitch`, `rainbow`, `aurora`, `crystal`, `gradient`, `hollow`, `pulse`, `echo`, `glow`, `neon`, `flare`, `trace`, `lift`, `pill`, `glass`, `squircle`; parameters `amplitude`, `frequency`, `speed`, `glitch`, `stroke`, `echo`, `glow`, `shadow`, `blur`, `refraction`, `flare`, `trail`, `colors=#RRGGBB,#RRGGBB[,…]` (2–4 colours), `angle`, `flow`, `bg=#RRGGBB[AA]`. `gradient` paints the heading with your own colours at any angle; `flow` scrolls it on its own clock (0 = still). `glass` and `crystal` refract and blur the scene behind the source, like [Live Glass](https://github.com/hjmeneses/live-glass). Write them in chain order (geometry → colour → hollow → pulse → echo → light → flare → trace → lift → backdrop); the dock warns about anything it cannot apply.
- **Entrance and exit animations** per layer: `fade`, `rise`, `drop`, `slide-left`, `slide-right`, `pop`, `zoom`, `wipe`, `blur` and `typewriter`, for the whole layer or line by line, word by word or letter by letter (`"by": "word"`), each with its own duration and delay, picked in the dock's **Animate** tab (cards that play on hover, and **▶** to preview every layer on the dock's canvas without touching the live output); in the layer's JSON they are `"animIn": {"type": "rise", "duration": 0.8, "delay": 0}` and `"animOut"`. The exit is the entrance played backwards. The entrance plays when the source goes live; the exit plays when the item is hidden with the **Markdown FX: animation** hide transition (the exit is fitted into its duration) or from the per-source hotkeys; when an exit ends the source is hidden (its eye in Sources turns off), and showing it again plays the entrance.
- **Launcher dock** (**Docks → Markdown FX: launcher**): a thin bar with one button per Markdown FX source in the scene on air (program in studio mode, groups and nested scenes included), so the big dock can stay closed during a stream. A click on a hidden source shows it with its entrance; on a visible one it plays its exit and hides it when the exit ends, with or without a hide transition. A thin bar shows the progress while it animates, and clicks wait for it to finish. **✎ Panel** opens the Markdown FX dock; sources that do not fit go to **⋯**.

**Build:** like the official [OBS plugin template](https://github.com/obsproject/obs-plugintemplate) with Qt: `cmake --preset windows-x64` and `cmake --build build_x64 --config RelWithDebInfo`. Ready-made builds for Windows (`.zip`, unzip into `C:\ProgramData\obs-studio\plugins\`), macOS (`.pkg`) and Ubuntu (`.deb`) are on the [Releases](https://github.com/hjmeneses/markdown-fx/releases/latest) page. Ready-to-paste examples are in [`examples/`](examples/).

**Platforms:** Windows renders with Direct2D/DirectWrite and downloads fonts with WinHTTP. macOS and Linux render with QPainter and download with libcurl; they are built in CI, and on Linux (Ubuntu 26.04) rendering and font downloads were tested outside OBS, but they still need a try inside OBS on Linux and on a Mac. Pick the renderer at build time with `-DMDFX_RENDERER=d2d` or `qt` (`qt` also works on Windows).

### Development Transparency & AI Disclosure

In compliance with the [OBS Project Resource Guidelines](https://obsproject.com/forum/resources/) and the [OBS AI/Machine Learning Policy](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **AI Assistance:** This plugin was developed with the assistance of AI coding tools for the C++/Qt implementation (source, Markdown rendering, GPU effects, dock, and font downloads), CI, and documentation, under the author's direction, review, and testing.
- **Verification & Testing:** Tested live in OBS Studio 33 on Windows: every effect checked with real captures, and the dock tested at full and narrow widths.

## License

GPL-2.0-or-later
