# Ejemplos / Examples

Markdown listo para pegar en una capa de una fuente **Markdown FX** (dock → capa → Markdown).
Ready-to-paste Markdown for a **Markdown FX** layer (dock → layer → Markdown).

| Archivo | Qué es |
|---|---|
| [`empezamos.md`](empezamos.md) | Pantalla de inicio: título con ondas y aurora |
| [`agenda.md`](agenda.md) | Lista de tareas del día con luz por el contorno y fondo squircle |
| [`estado.md`](estado.md) | Tabla de estado con neón y destello |
| [`en-vivo.md`](en-vivo.md) | Insignia "EN VIVO" que late |
| [`escena-completa.json`](escena-completa.json) | Las cuatro juntas como composición (la de la captura del README), con entradas escalonadas (el título palabra por palabra, las listas línea por línea, EN VIVO letra por letra) y salida con desvanecido |

`escena-completa.json` es el valor del ajuste `mdfx_composition` de la fuente; sirve para crearla por obs-websocket:
`CreateInput` con `inputKind = "mdfx_source"` e `inputSettings = { "mdfx_composition": <el JSON como texto>, "width": 1920, "height": 1080 }`.
