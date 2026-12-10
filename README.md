# Anima Dreams — app de animação 2D (C++20 + Kotlin)

Réplica da estrutura do **Procreate Dreams** (Theater · Stage · Timeline · Flipbook · Keyframes · Perform),
com canvas **branco**, interface clara e ícones vetoriais próprios.

## Como abrir e compilar
1. **Android Studio** (Ladybug ou mais novo), JDK 17.
2. SDK Manager: **Android SDK 35**, **NDK 27.0.12077973** e **CMake 3.22.1** (SDK Tools).
3. `File > Open` na pasta deste projeto → sync do Gradle → ▶ Run (aparelho Android 8.0+/OpenGL ES 3.0).
   - Se o Studio sugerir atualizar o AGP/Kotlin, pode aceitar (Upgrade Assistant).
   - Outro NDK? Troque `ndkVersion` em `app/build.gradle.kts` (qualquer NDK com clang ≥ 15 serve para C++20).

## Teste do núcleo C++ no PC (sem Android)
```
tests/run.sh           # g++ -std=c++20 + ASan/UBSan: 73 verificações
tests/check_platform.sh # checa a sintaxe do código JNI/EGL/GLES/MediaCodec com headers stub
```

## Arquitetura (≈80% C++ · 20% Kotlin, medido por linhas não vazias)
```
app/src/main/cpp/core/        núcleo portátil C++20 (testado no PC)
  math, easing, keyframes     Mat3, Easing (Linear/In/Out/In-Out), faixas de keyframe (Move&Scale, Opacity, Blur, HSB)
  bitmap, brush               bitmap esparso em tiles 128², motor de pincel (streamline, pressão, buffer de traço,
                              Paint/Smudge/Erase) com deltas para desfazer
  model, edit                 Movie → Tracks → Contents (Flipbook/Drawing) → faixas do Flipbook → frames; regras do manual
  compose, cpu_render, hsb    cena do palco/canvas, onion skin, renderizador de CPU (exportação, miniaturas)
  perform                     gravação do movimento → keyframes (filtro de movimento, estende o content)
  history                     desfazer/refazer (estrutura, pixels, grupos)
  project_io, png, binio      formato .pdream (RLE), PNG, JSON
  engine, commands            gestos, reprodução, seleção, comandos (≈75) e estado JSON para a UI
app/src/main/cpp/platform/    Android: EGL/OpenGL ES 3 (thread própria), JNI, exportação MP4 (MediaCodec/MediaMuxer)
app/src/main/java/.../*.kt    só interface: Theater, Editor, Timeline (Compose), ícones, ponte JNI
```
A UI Kotlin **não altera o modelo**: envia comandos (`Core.cmd("addFrame")`) e lê o estado em JSON.
O desenho do canvas/palco (OpenGL ES), os toques (caneta com pressão, 2 dedos = pan/zoom/giro), a reprodução e a
exportação rodam no C++. Composição, opacidade, HSB, modos de mesclagem e onion skin são feitos na GPU;
os pixels do pincel são carimbados na CPU (C++), por determinismo e testabilidade.

## Mapa do manual do Procreate Dreams → este app (veja `docs/MAPA_PROCREATE_DREAMS.md`)
Feito: Theater (novo filme, abrir, apagar) · Stage/Canvas branco com zoom/giro · Timeline (régua, tracks, contents, mover,
aparar, dividir, duplicar, copiar/recortar/colar, laço, multisseleção) · Flipbook (faixas, adicionar/duplicar/apagar/limpar/
dividir frame, hold, preencher duração, inverter, onion skin, opacidade da faixa) · Compose/Perform/Keyframe ·
Keyframes com 4 suavizações, inverter, mover · Perform com filtro de movimento · Filtros keyframeáveis (Opacity, HSB) ·
Exportar PNG, MP4 (H.264) · salvar automático.
Ainda não: Gaussian Blur renderizado (os keyframes existem) · áudio, vídeo/foto/texto como content · máscaras,
clipping, grupos · curvas bezier de keyframe · keyframes por parâmetro separado · Dreams Cloud.

## Status de verificação (honesto)
- Núcleo C++20: compilado e testado no PC (73 verificações com ASan/UBSan; PNG validado com PIL; JSON validado com Python).
- Código Android em C++ (JNI/EGL/GLES/MediaCodec): só checado contra headers stub — **não rodou em aparelho**.
- Kotlin/Compose e Gradle: **não compilados** aqui. Se algum erro aparecer no Sync/Build, copie a mensagem.

## Biblioteca de pincéis — preview nativo

A biblioteca não tem um motor de desenho independente. Cada miniatura é gerada por uma instância temporária de `Bitmap` e pela mesma classe `Stroke` de `core/brush.cpp` usada no desenho do canvas. O resultado RGBA é entregue à interface por JNI; Compose apenas apresenta a imagem. Os previews abrangem os 19 presets de pintura, sem colocar borracha ou mistura no catálogo.

O teste `testBrushPreview` verifica se cada preset produz uma imagem válida com pixels visíveis.
