# Do manual do Procreate Dreams para o código

| Página do manual (help.procreate.com/dreams) | Onde está implementado |
|---|---|
| Interface (Theater, Stage, Timeline, modos) | `Theater.kt`, `Editor.kt`, `Timeline.kt`; modos em `Engine::mode_` |
| Palco e Canvas (palco, canvas, gestos) | `Engine::touch`, `viewMatrix`, `gl_renderer.cpp`, canvas branco em `draw()` |
| Linha do tempo (tracks, contents, laço, multiseleção) | `edit.cpp`, comandos `multi*`, `Timeline.kt` |
| Flipbook (frames, tracks, onion skin, hold) | `edit.cpp` (`addFrame`, `duplicateFrame`, `splitFrame`, `fillDuration`…), `buildOnion` |
| Flipbook mini / modo Desenho | `Space::Draw`, `FlipPanel` em `Editor.kt` |
| Keyframes | `keyframes.cpp`, comandos `key*` |
| Suavização (Easing) | `easing.hpp` |
| Executando (Perform) | `perform.cpp`, `Engine::startPerform/endPerform` |
| Multi-select / Cronograma | `multiLasso`, `copy/cut/paste` em `commands.cpp` |
| Teatro (Theater) | `Engine::listMoviesJson/createMovie/openMovie` |
