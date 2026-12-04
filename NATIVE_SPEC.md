# MDFX Native Plugin — Especificación de Arquitectura

## Objetivo
Migrar `obs-markdown-fx` (actualmente HTML + obs-websocket + Exeldro obs-markdown/CEF) a un **plugin nativo de OBS Studio 30+ en C++** (un solo `.dll`) con flujo visual estilo **módulo de texto de Canva**:
- Sin dependencia de CEF/navegador ni obs-websocket.
- Compatibilidad con el modelo JSON actual (`mdfx_composition`) y la sintaxis de efectos `{fx=...}` en títulos Markdown.

## Stack Técnico
- **Lenguaje / Build:** C++20 + CMake (basado en `obs-plugintemplate` oficial de OBS).
- **UI (Dock nativo):** Qt6 (`obs_frontend_add_dock_by_id`), `QGraphicsView`/`QGraphicsScene` para el lienzo interactivo, `QUndoStack` para Ctrl+Z/Ctrl+Y, y `obs_display_t` embebido para vista previa real.
- **Markdown → HTML:** `MD4C` (C, ligero, soporte GFM/tablas).
- **HTML/CSS → RGBA:** `litehtml` + backend `Direct2D`/`DirectWrite` (Windows) en un hilo worker. Renderizado bajo demanda (0 % CPU en reposo).
- **Efectos en tiempo real (GPU):** Shaders `.effect` (HLSL) en `video_render` de `libobs`.

## Arquitectura del Plugin
1. **Fuente nativa (`obs_source_info`):**
   - Guarda `mdfx_composition` en `obs_data_t`.
   - Mantiene una textura `gs_texture_t` cacheada por capa.
   - Re-renderiza una capa en el hilo worker solo cuando cambia su Markdown, estilo o tamaño; sube a GPU con `gs_texture_set_image()`.
2. **Pipeline FX en HLSL (`.effect`):**
   - Cadena de efectos en orden: `wavy` (seno real en GPU, sin romper ligaduras) → `rainbow`/`aurora` → `pulse` → `glow` (después de `wavy`).
   - Efectos adicionales estilo Canva: contorno (*hollow*), neón, sombra flotante (*lift*), fondo tipo píldora y vidrio esmerilado (*glassmorphism* vía filtro de escena o `gs_texrender_t`).
   - `speed=0` congela el acumulador de tiempo de la capa.
3. **Dock nativo (Qt6):**
   - Botones rápidos: *Agregar título*, *Agregar texto*, *Agregar tabla*.
   - Cuadrícula de plantillas/combinaciones visuales.
   - Lienzo con arrastre, redimensionado, snap a bordes/centros (`Alt` desactiva), doble clic para editar Markdown.
   - Panel derecho: tipografía, color, alineación y tarjetas visuales de FX con sliders.

## Hitos de implementación (orden estricto)
- **Hito 1:** Esqueleto CMake + `obs-plugintemplate` que compile y cargue en OBS con una fuente vacía y un Dock Qt6 básico.
- **Hito 2:** Integrar `MD4C` + `litehtml` + Direct2D/DirectWrite para renderizar una capa Markdown a `gs_texture_t` en hilo worker.
- **Hito 3:** Shader `.effect` con la cadena `wavy → rainbow/aurora → pulse → glow` aplicada sobre la textura de títulos.
- **Hito 4:** Dock Qt6 con `QGraphicsView`, manejo de múltiples capas, persistencia JSON `mdfx_composition` y `QUndoStack`.
- **Hito 5:** Galería de plantillas estilo Canva y efectos avanzados (incluyendo *glassmorphism*).