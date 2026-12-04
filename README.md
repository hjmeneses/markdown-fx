# Markdown FX

*Animated Markdown titles for OBS: a native source with GPU effects and a Canva-style dock.*

Fuente nativa para **OBS Studio** (C++ y Qt) que dibuja Markdown con estilo y anima los títulos en la GPU: ondas, glitch, arcoíris, neón, contorno, eco, píldora y más. Se edita desde un dock estilo Canva, con plantillas, Google Fonts bajo demanda y tarjetas de efectos.

*[English below](#english)*

## Qué hace

- **Fuente `Markdown FX`:** Markdown con GFM (tablas, tachado, listas de tareas) convertido con [MD4C](https://github.com/mity/md4c) y dibujado con [litehtml](https://github.com/litehtml/litehtml) en un hilo aparte, así que OBS no se traba al escribir. No usa Browser Source ni CEF.
- **Capas:** una fuente puede tener varias capas de Markdown, cada una con su posición, fuente, tamaño, color y opacidad, y agruparlas.
- **Dock estilo Canva:** barra contextual (fuente, tamaño, negrita, color, alineación, posición), panel **Texto** con plantillas listas (título animado, tercio inferior, neón, empezamos, cita, tabla de estado, lista del día…), panel **Efectos** con tarjetas y panel **Capas**. El Markdown crudo queda escondido hasta que lo abres. Deshacer y rehacer en todo.
- **Google Fonts:** un catálogo de ~60 familias por categoría. La primera vez que eliges una se descarga sola y queda guardada en la carpeta de configuración del plugin; no se instala nada en el sistema.
- **12 efectos de GPU** para los títulos, combinables (hasta 6 por título).

## Efectos

Se aplican desde el panel **Efectos** o escribiéndolos al final de un título:

```markdown
# Bienvenidos al directo {fx=wavy+aurora+glow speed=0.4 glow=0.35}
# EN VIVO {fx=pill bg=#E11D48E6}
# Neón {fx=neon+lift shadow=0.6}
```

| Efecto | Qué hace | Parámetros |
|---|---|---|
| `wavy` | Ondas que recorren las letras | `amplitude` (0–64 px), `frequency` (0–4), `speed` |
| `glitch` | Cortes y separación RGB a saltos | `glitch` (0–1), `speed` |
| `rainbow` | Degradado arcoíris en movimiento | `speed` |
| `aurora` | Degradado suave tipo aurora | `speed` |
| `hollow` | Solo el contorno de las letras | `stroke` (0.5–12 px) |
| `pulse` | Late suavemente | `speed` |
| `echo` | Copias desfasadas detrás | `echo` (0–64 px) |
| `glow` | Resplandor | `glow` (0–1) |
| `neon` | Tubo de neón con el color del texto | `glow` (0–1) |
| `lift` | Sombra flotante debajo | `shadow` (0–1) |
| `pill` | Fondo de píldora ajustado al texto | `bg=#RRGGBB[AA]` |
| `glass` | Placa de vidrio esmerilado | `bg=#RRGGBB[AA]` |

Se escriben en el orden de la cadena: geometría (`wavy` o `glitch`) → color (`rainbow` o `aurora`) → `hollow` → `pulse` → `echo` → luz (`glow` o `neon`) → `lift` → fondo (`pill` o `glass`). De cada grupo entre paréntesis va uno solo. Si algo no cuadra, el dock lo avisa.

El vidrio no desenfoca lo que hay detrás: es una placa con tinte, grano, brillo y borde.

## Instalación

Por ahora no hay builds publicados. Para compilarlo, igual que la [plantilla oficial de plugins de OBS](https://github.com/obsproject/obs-plugintemplate), con Qt:

```powershell
cmake --preset windows-x64
cmake --build build_x64 --config RelWithDebInfo
```

Con OBS cerrado, copia `build_x64\rundir\RelWithDebInfo\markdown-fx.dll` a `C:\ProgramData\obs-studio\plugins\markdown-fx\bin\64bit\` y el contenido de `build_x64\rundir\RelWithDebInfo\markdown-fx\` a `C:\ProgramData\obs-studio\plugins\markdown-fx\data\`. Abre OBS, agrega una fuente **Markdown FX** y activa el dock en **Paneles → Markdown FX**.

## Plataformas

Hoy el dibujo usa Direct2D y DirectWrite, así que funciona solo en **Windows**. La versión para macOS y Linux (dibujo con QPainter, descargas con libcurl) está en la rama [`cross-platform`](https://github.com/hjmeneses/markdown-fx/tree/cross-platform).

## Transparencia y uso de IA

Siguiendo las [directrices de recursos de OBS](https://obsproject.com/forum/resources/) y la [política de IA de OBS Studio](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **Asistencia de IA:** Este plugin se desarrolló con apoyo de asistentes de programación de IA para la implementación en C++/Qt (fuente, render de Markdown, efectos de GPU, dock y descarga de fuentes), CI y documentación, bajo dirección, revisión y pruebas del autor.
- **Verificación y pruebas:** Probado en vivo en OBS Studio 33 en Windows: cada efecto revisado con capturas reales, y el dock probado en ancho completo y angosto.

---

## English

A native **OBS Studio** source (C++ / Qt) that renders styled Markdown and animates its headings on the GPU, edited from a Canva-style dock.

- **Markdown FX source:** GFM Markdown parsed with MD4C and laid out with litehtml on a background thread; no Browser Source or CEF. Several Markdown layers per source, each with its own position, font, size, colour and opacity, and groups.
- **Canva-style dock:** contextual toolbar, a **Text** panel with ready-made templates (animated title, lower third, neon, starting soon, quote, status table, checklist…), an **Effects** panel with cards and a **Layers** panel. The raw Markdown stays hidden until you open it. Full undo/redo.
- **Google Fonts:** a catalog of ~60 families. A family is downloaded the first time you pick it and cached in the plugin's config folder; nothing is installed system-wide.
- **12 GPU effects** for headings, up to 6 per heading, from the Effects panel or written after a heading: `# Live now {fx=wavy+aurora+glow speed=0.4}`. Effects: `wavy`, `glitch`, `rainbow`, `aurora`, `hollow`, `pulse`, `echo`, `glow`, `neon`, `lift`, `pill`, `glass`; parameters `amplitude`, `frequency`, `speed`, `glitch`, `stroke`, `echo`, `glow`, `shadow`, `bg=#RRGGBB[AA]`. Write them in chain order (geometry → colour → hollow → pulse → echo → light → lift → backdrop); the dock warns about anything it cannot apply.

**Build:** like the official [OBS plugin template](https://github.com/obsproject/obs-plugintemplate) with Qt: `cmake --preset windows-x64` and `cmake --build build_x64 --config RelWithDebInfo`. There are no published builds yet.

**Platforms:** rendering currently uses Direct2D/DirectWrite, so it is **Windows only**. The macOS and Linux version (QPainter rendering, libcurl downloads) lives in the [`cross-platform`](https://github.com/hjmeneses/markdown-fx/tree/cross-platform) branch.

### Development Transparency & AI Disclosure

In compliance with the [OBS Project Resource Guidelines](https://obsproject.com/forum/resources/) and the [OBS AI/Machine Learning Policy](https://github.com/obsproject/obs-studio/blob/master/CONTRIBUTING.md#aimachine-learning-policy):

- **AI Assistance:** This plugin was developed with the assistance of AI coding tools for the C++/Qt implementation (source, Markdown rendering, GPU effects, dock, and font downloads), CI, and documentation, under the author's direction, review, and testing.
- **Verification & Testing:** Tested live in OBS Studio 33 on Windows: every effect checked with real captures, and the dock tested at full and narrow widths.

## License

GPL-2.0-or-later
