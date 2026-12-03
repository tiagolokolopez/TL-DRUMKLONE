# TL DRUMKLONE

Plugin VST3 para Windows (FL Studio) que **clona kits de batería a partir de audio**: arrastras un loop, un break o una canción y el plugin detecta los golpes, los clasifica, agrupa los parecidos y aísla un one-shot limpio de cada sonido, cargándolos en 16 pads tocables por MIDI.

Código propio, hecho con JUCE 8 + CMake.

## Compilar en tu GitHub (sin instalar nada)

1. Crea un repositorio nuevo en GitHub (por ejemplo `TL-DRUMKLONE`).
2. Sube todo el contenido de esta carpeta (incluida `.github/`) a la rama `main`.
3. Abre la pestaña **Actions**. El workflow *Build TL DRUMKLONE* se ejecuta solo (también puedes lanzarlo con *Run workflow*).
4. Cuando termine (unos 8-12 min la primera vez), entra en la ejecución y descarga **TL-DRUMKLONE-VST3-Windows** desde *Artifacts*.

## Instalar

1. Descomprime el artifact. Obtendrás la carpeta `TL DRUMKLONE.vst3`.
2. Cópiala a `C:\Program Files\Common Files\VST3\`.
3. En FL Studio: *Options → Manage plugins → Find installed plugins* (con *Verify plugins* activado).
4. Búscalo en *Add → TL DRUMKLONE* (instrumento).

## Uso

- **Cargar audio**: arrastra un WAV/AIFF/FLAC/MP3/OGG a la ventana o pulsa *LOAD AUDIO*.
- **Pads**: 16 pads, notas MIDI C1 (36) a D#2 (51). Kick en C1, snare en D1, clap en D#1, hat cerrado en F#1, hat abierto en A#1, cymbal en C#2.
- **Perillas** (del pad seleccionado): LEVEL, PAN, TUNE (±12 st), DECAY, TONE (filtro paso bajo). Además MUTE, SOLO y CHOKE GROUP (A–D).
- **SENS**: sensibilidad de detección. Al soltar la perilla se vuelve a analizar el mismo archivo.
- **Clic derecho en un pad**: cambiar tipo (afecta al nombre y a la salida) o vaciarlo. La clasificación es heurística; si se equivoca, corrígela aquí.
- **Exportar**: arrastra un pad fuera del plugin hacia FL Studio (Playlist, Channel Rack, etc.) y se crea un WAV de 24 bits.
- **Salidas separadas**: Main (todo) + Kick, Snare, Clap, Hats, Tom, Perc, Cymbal, Other. En FL Studio: botón de configuración del plugin → *Output* para activarlas y enrutarlas al mixer.
- El kit (muestras y parámetros) se guarda dentro del proyecto de FL Studio.

## Notas

- Audio máximo analizado: 12 minutos. Funciona mejor con baterías relativamente descubiertas (loops de batería, breaks, beats); en canciones completas con mucho contenido los resultados varían.
- JUCE se distribuye bajo AGPLv3 o licencia comercial. Para uso personal no hay problema; si distribuyes el plugin, revisa su licencia (https://juce.com/juce-8-licence/).
