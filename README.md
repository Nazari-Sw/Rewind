# Rewind — Nazari Software

Generador de risers invertidos (reverse reverb) en formato VST3.

## Cómo se usa

1. Pon **Rewind** como efecto en el canal del mixer que quieres convertir en riser (voz, instrumento o Master).
2. Ubica el cursor de reproducción justo donde empieza la frase o el golpe y dale **play**: Rewind captura el audio que pasa por el canal. También puedes **soltar un archivo de audio** sobre la forma de onda.
3. Elige **Vox / Inst**, el largo (1/4, 1/2, 1 o 2 compases, según el tempo del proyecto), la mezcla y el tamaño, y los efectos **Phone, Chorus, Drive, Tremolo**.
4. **Listen** lo escucha, **Loop** lo repite y **Hold** bloquea la captura para que un nuevo play no reemplace el audio.
5. Arrastra **"Arrastrar a la pista"** a la playlist para pegarlo antes del golpe, o usa **Guardar** para exportarlo como .wav.

## Compilar

GitHub Actions compila Windows, macOS y Linux en cada push (pestaña *Actions* → artefacto `Rewind-VST3-Windows`).

Localmente:

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
