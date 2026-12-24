# EPINOX SHUTTER FX

**Shape the rhythm. Control the sound.** Plugin de efeito da EPINOX MUSIC para sequenciamento rítmico de volume:
cortes, aberturas e grooves sincronizados com o projeto, desenhados numa matriz de passos.
Feito para Ableton Live (10.1 ou mais novo) e outras DAWs. VST3 no Windows; VST3 e AU no Mac.

![interface](docs/mockup-shutter-fx.png)

## Estado (v0.1.0 — Fase 1)
| Recurso | Estado |
|---|---|
| Matriz 16 passos (liga/desliga + intensidade) | feito, testado |
| Modo GATE sincronizado (1/1 a 1/32 + tercinas) | feito, testado |
| AMOUNT, SMOOTH, RATE, SHAPE, MIX | feito, testado |
| 10 presets de fábrica + presets do usuário | feito, testado |
| Instaladores Windows e Mac | CI |
| Teste no Ableton | pendente (usuário) |
| Fase 2: Stutter, Rhythm, 32 passos, swing, randomização | próximas versões |
| Fase 3: trigger por áudio/MIDI, polirritmia | depois |

## Instalar
- **Windows:** `EPINOX-SHUTTER-FX-vX.Y.Z-Windows-Setup.exe` → `C:\Program Files\Common Files\VST3\EPINOX SHUTTER FX.vst3`
- **Mac:** `EPINOX-SHUTTER-FX-vX.Y.Z-Mac.pkg` → `/Library/Audio/Plug-Ins/VST3/EPINOX SHUTTER FX.vst3` e `/Library/Audio/Plug-Ins/Components/EPINOX SHUTTER FX.component`.
  Assinatura só "ad hoc" (sem notarização): se o macOS bloquear, botão direito no `.pkg` → *Abrir*.
- No Ableton: Preferências → Plug-ins → **Rescan**. O plugin aparece em *Plug-ins → VST3 → EPINOX MUSIC*.

Os instaladores saem do GitHub Actions a cada push (aba **Actions** → execução verde → *Artifacts*). Uma tag `vX.Y.Z`
publica uma **Release** com os instaladores dos dois sistemas e os SHA-256.

## Usar
1. Coloque o SHUTTER FX numa faixa de áudio (ou depois de um instrumento).
2. Escolha um preset na lista à direita ou pelas setas do topo.
3. Desenhe os passos: arraste na barra para a intensidade; clique no LED embaixo para ligar/desligar.
4. RATE escolhe a duração de cada passo; SHAPE a forma do volume dentro do passo; SMOOTH suaviza as bordas.
5. AMOUNT e MIX dosam o efeito. **SALVAR** grava o seu preset.

## Build
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release        # baixa o JUCE 8.0.12
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure  # testes do nucleo (sem JUCE)
build/.../ShutterPluginCheck                            # validacao do plugin com host falso
```
Só o núcleo e os testes, sem baixar o JUCE: `cmake -S . -B build-core -DSHUTTER_BUILD_PLUGIN=OFF`.

## Estrutura
```
include/shutter/Core.h      nucleo DSP (relogio por amostra, gate, shapes, rampas) - C++20, sem JUCE
include/shutter/Presets.h   10 presets de fabrica
plugin/                     processador, interface e validacao (JUCE)
tests/CoreTests.cpp         testes do nucleo
installer/                  Inno Setup (Windows) e pkg (Mac)
cmake/                      ajuste do JUCE: janela por software no Windows
docs/ARQUITETURA.md         arquitetura e decisoes
```
