# Ryu Recorder

Grabador de pantalla para Windows: captura el escritorio por GPU (DXGI Desktop
Duplication) y el audio del sistema (WASAPI loopback), y guarda un MP4 con H.264
y AAC.

## Requisitos

- Windows 10/11 con Visual Studio 2022 (MSVC) y Windows SDK.
- `ffmpeg.exe` en `C:\ffmpeg\bin`, en el `PATH`, o en la variable `RYU_FFMPEG`.

## Compilar

```
build.bat
```

Genera `ryu.exe`. Sin CMake ni vcpkg.

## Comprobar

```
powershell -ExecutionPolicy Bypass -File check.ps1
```

Graba unos segundos con un tono de prueba y verifica que el MP4 tiene la
duracion esperada y que el audio no tiene huecos. Dice `PASS` o `FAIL`.

## Interfaz

Al abrir aparece un dock flotante, siempre visible y **excluido de la
grabacion**: puedes usarlo mientras grabas y nunca sale en el video.

![Dock](docs/bar.png)

- **Punto de estado**: gris (parado), rojo (grabando), amarillo (pausa).
- **Grabar / Detener**, **Pausar / Reanudar** y **Elegir region**.
- **Audio del sistema** y **cursor**: iconos que se resaltan cuando estan activos.
- **Ajustes** (engranaje), **Modo avanzado** (camara y ventana superpuesta) y
  abrir carpeta.
- **Contador** a la derecha; en reposo muestra el estado.
- Se arrastra desde cualquier punto vacio y recuerda su posicion.
- Clic derecho sobre el dock: menu con grabar/parar y salir.

### Panel de ajustes

![Panel](docs/panel.png)

Cada pantalla aparece como una tarjeta con una miniatura en vivo, su resolucion
y si es la principal. Ademas: fps (30/60), calidad (Baja/Media/Alta), indicador
de estado, la carpeta donde se guardan las grabaciones, el **dispositivo de
audio**, el **microfono** y la **fuente**: pantalla completa o una ventana
concreta.

### Grabar una ventana

En **Fuente** eliges `Pantalla` o `Ventana`. En modo ventana aparece una lista
con las ventanas abiertas; se graba el contenido de esa ventana aunque este
tapada, con su cursor incluido. Si la ventana cambia de tamano, el video
mantiene el tamano inicial y la ventana se escala dentro con bordes negros.

Un juego en pantalla completa **exclusiva** no se puede capturar; en ventana sin
bordes si. Las ventanas minimizadas no emiten imagen.

### Microfono

Se graba en una **pista de audio separada** de la del sistema, para poder subir
o bajar la voz al editar. VLC te deja elegir la pista; el reproductor de Windows
suele usar solo la primera.

### Superposiciones (Modo avanzado)

En el panel, **Modo avanzado...** abre una ventana para sumar hasta dos fuentes
encima de la principal:

- **Camara**: la webcam (o una camara virtual), con efecto espejo.
- **Ventana**: otra ventana abierta.

Las dos se pegan como un cuadrado 1:1 recortado al centro. Con **Colocar
superposiciones** se abre un editor a pantalla completa: arrastra para mover y
tira de la esquina para el tamano. **Enter** guarda y **Esc** cancela. La
posicion se recuerda para las siguientes grabaciones.

La composicion se hace en CPU, asi que sube un poco el uso de procesador; a
30 fps va bien. La ventana superpuesta se queda en el ultimo frame si se
minimiza o se cierra. El audio de la camara no se usa: el microfono es el del
apartado anterior. Si la camara esta ocupada o bloqueada por permisos de
Windows, se graba sin ella y se avisa.

Sobre el audio: se graba lo que suena por el dispositivo elegido (por defecto,
el predeterminado de Windows). Si tienes cascos y altavoces, o un monitor por
HDMI, asegurate de que sea ese el seleccionado; si no, la pista sale muda. Si
una grabacion termina sin ningun sonido, la app lo avisa.

### Avisos

Un pitido corto al empezar y otro al parar, para saberlo sin mirar la pantalla.

La pantalla elegida se guarda por **nombre de dispositivo** (`\\.\DISPLAY1`), no
por indice, para que al desenchufar y volver a enchufar un monitor no se grabe
el equivocado. Si el monitor guardado ya no existe, cae al principal.

### Atajos y bandeja

- **Ctrl+Alt+R** grabar/parar, **Ctrl+Alt+P** pausa.
- Icono en la bandeja con menu para mostrar, grabar/parar y salir.

Las grabaciones se guardan en la carpeta `Grabaciones` junto al ejecutable (o en
la que elijas en los ajustes) como `Ryu_AAAAMMDD_HHMMSS.mp4`. Los ajustes van a
`RyuRecorder.ini` (o a `%APPDATA%\RyuRecorder` si la carpeta del ejecutable es de
solo lectura).

### Indicador de estado

Mientras se graba se dibuja un marco en el borde de la pantalla: **rojo**
grabando, **amarillo** en pausa, **gris** al detenerse. Tambien esta excluido de
la captura, asi que no aparece en el video. Si el sistema no soporta esa
exclusion, la app recorta 6 px del borde y deja el marco fuera del area grabada.

### Pausa

La pausa no deja hueco: el video y el audio dejan de avanzar y el archivo final
solo dura el tiempo realmente grabado.

### Si el equipo no da abasto

Codificar en tiempo real depende de la maquina. Si pides demasiado (por ejemplo
1920x1080 a 60 fps) el codificador puede quedarse atras: la grabacion se detiene
sola, se guarda lo que dio tiempo a codificar y se avisa. Con 30 fps suele ir
bien. Ademas, al empezar una grabacion muy exigente se avisa una vez.

### Recuperacion

Si el programa muere a mitad de una grabacion, quedan `<salida>.part.mkv`,
`.part.pcm` y `.part.fmt`. Al abrir de nuevo, la app ofrece reconstruirlos como
`<salida>_recuperado.mp4`.

## Estructura

```
src/
  main.cpp                    estado global, host de mensajes y acciones
  recorder.*                  sesion de grabacion (captura + montaje)
  capture/
    screen_capture.*          DXGI Desktop Duplication, cursor y region
    window_capture.*          captura de una ventana (Windows.Graphics.Capture)
    camera_capture.*          camara web (Media Foundation)
    audio_capture.*           WASAPI loopback (sistema) y captura (micro)
    display_info.*            enumerar pantallas con nombre legible
  encode/
    ffmpeg_writer.*           proceso ffmpeg y tuberia de video
    compositor.*              camara/ventana encima del video
    recovery.*                rescate de grabaciones sin terminar
  ui/
    gfx.*                     superficie con alfa y utilidades GDI+
    bar.*                     dock flotante
    settings_panel.*          panel de pantallas y ajustes
    source_picker.*           ventana Modo avanzado
    scene_editor.*            colocar las superposiciones
    settings.*                ajustes persistentes en .ini
    tray.*                    icono de bandeja
    indicator.*               marco de estado excluido de la captura
    region_selector.*         overlay para elegir la region
```

## Limitaciones conocidas

- Graba un solo monitor a la vez.
- Como maximo una camara y una ventana superpuesta; no hay escenas ni varias
  camaras. El audio de la camara no se mezcla.
- Si se bloquea la sesion (Win+L) o se desconecta la pantalla durante la
  grabacion, la captura se detiene y se avisa.
- El dock y el indicador tampoco aparecen en capturas de pantalla normales (es
  inherente a la exclusion).
