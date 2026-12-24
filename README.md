# EPINOX SHUTTER FX

**Shape the rhythm. Control the sound.** Plugin de efeito da EPINOX MUSIC para sequenciamento rítmico de volume:
cortes, aberturas e grooves sincronizados com o projeto, desenhados numa matriz de passos.
Feito para Ableton Live (10.1 ou mais novo) e outras DAWs. VST3 no Windows; VST3 e AU no Mac.

![interface](docs/mockup-shutter-fx.png)

## Estado (v1.0.0)
| Recurso | Estado |
|---|---|
| Modos GATE, STUTTER, RHYTHM, SEQUENCER | feito, testado |
| 1 a 32 passos (polirritmia), swing, chance por passo | feito, testado |
| Faixas por passo: nível, gate, repeat, chance | feito, testado |
| Trigger: Sync, Áudio (sidechain ou entrada), MIDI | feito, testado (fora do Ableton) |
| 4 padrões A-D automatizáveis, RANDOM, LIMPAR | feito, testado |
| 90 presets de fábrica (30 de techno) + presets do usuário | feito, testado |
| Instaladores Windows e Mac | CI |
| Teste no Ableton | pendente (usuário) |

## Instalar
- **Windows:** `EPINOX-SHUTTER-FX-vX.Y.Z-Windows-Setup.exe` → `C:\Program Files\Common Files\VST3\EPINOX SHUTTER FX.vst3`
- **Mac:** `EPINOX-SHUTTER-FX-vX.Y.Z-Mac.pkg` → `/Library/Audio/Plug-Ins/VST3/EPINOX SHUTTER FX.vst3` e `/Library/Audio/Plug-Ins/Components/EPINOX SHUTTER FX.component`.
  Assinatura só "ad hoc" (sem notarização): se o macOS bloquear, botão direito no `.pkg` → *Abrir*.
- No Ableton: Preferências → Plug-ins → **Rescan**. O plugin aparece em *Plug-ins → VST3 → EPINOX MUSIC*.

Os instaladores saem do GitHub Actions a cada push (aba **Actions** → execução verde → *Artifacts*). Uma tag `vX.Y.Z`
publica uma **Release** com os instaladores dos dois sistemas e os SHA-256.

## Usar
1. Coloque o SHUTTER FX numa faixa de áudio (ou depois de um instrumento) e escolha um preset (lista à direita ou setas).
2. Escolha o modo nas abas: **GATE** (corta), **STUTTER** (repete), **RHYTHM** (volume em movimento) ou **SEQUENCER** (pulsos por passo).
3. Desenhe os passos: arraste na barra para o valor da faixa escolhida (NÍVEL, GATE, REPEAT, CHANCE); clique no LED para ligar/desligar.
4. **PASSOS** muda o comprimento (1 a 32); RATE a duração de cada passo; SHAPE a forma; SMOOTH suaviza as bordas; SWING dá balanço.
5. **A B C D** guardam 4 padrões (automatize *Pattern* para trocar durante a música; Shift+clique copia). RANDOM sorteia, LIMPAR apaga.
6. **TRIGGER:** *Audio* reinicia o padrão a cada ataque — no Ableton, escolha a faixa do kick no seletor de sidechain do plugin; *MIDI* reinicia a cada nota — crie uma faixa MIDI com *MIDI To* apontando para o SHUTTER FX.
7. AMOUNT e MIX dosam o efeito. **SALVAR** grava o seu preset (com os 4 padrões).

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
include/shutter/Core.h      nucleo DSP (relogio por amostra, 4 modos, swing, chance, triggers) - C++20, sem JUCE
include/shutter/Presets.h   90 presets de fabrica (gerado por tools/gen_presets.py)
plugin/                     processador, interface e validacao (JUCE)
tests/                      testes do nucleo (+ copia congelada do nucleo v0.1 para compatibilidade)
installer/                  Inno Setup (Windows) e pkg (Mac)
cmake/                      ajuste do JUCE: janela por software no Windows
docs/ARQUITETURA.md         arquitetura e decisoes
```
