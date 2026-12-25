# EPINOX SHUTTER FX — arquitetura (v1.0.0)

## Separação de responsabilidades
| Camada | Onde | Regras |
|---|---|---|
| Núcleo DSP | `include/shutter/Core.h` | C++20 puro, sem JUCE, sem alocação, sem trava, determinista. Testado sozinho. |
| Presets de fábrica | `include/shutter/Presets.h` | dados constantes, mesmos tipos do núcleo |
| Processador | `plugin/PluginProcessor.*` | lê transporte e parâmetros, chama o núcleo; padrão de passos em `std::atomic` |
| Interface | `plugin/PluginEditor.*` | só lê atomics e escreve via `setStep`; nunca toca no áudio |
| Validação | `plugin/PluginCheck.cpp` | host falso; compara o plugin com o núcleo amostra a amostra |

## Relógio (sincronização com a DAW)
- No início de cada bloco: `ppq` (posição em batidas), `bpm` e `isPlaying` do host.
- Dentro do bloco: `ppq(n) = ppq0 + n * bpm / 60 / sampleRate` → o passo muda **na amostra certa**, qualquer que seja o buffer.
- Passo = `floor(mod(ppq, passoEmBatidas * 16) / passoEmBatidas)`; aceita ppq negativo (contagem do Ableton).
- Transporte parado (ou sem posição do host): segue sozinho a partir da última posição, no BPM do projeto (decisão do dono).
- Saltos de timeline (loop, scrub): o passo é recalculado do ppq do host; a suavização cuida da emenda (não há "reset" que estale).

## Ganho (modo GATE)
```
alvo     = passo ligado ? nivel * SHAPE(fase) : 0
g        = suavização de um polo (0,5 ms a 40 ms, pelo SMOOTH; 0,5 ms sempre, anti-clique)
saída    = entrada * (1 - MIX * AMOUNT * (1 - g))
```
- AMOUNT e MIX com rampa linear de 20 ms que termina exatamente no alvo: MIX 0 ou AMOUNT 0 = som original, bit a bit.
- SHAPE define a forma dentro do passo (Square, Ramp Down, Ramp Up, Bell, Exp Decay); SMOOTH só suaviza transições.
  Os dois não competem: um é a forma, o outro é o anti-clique.
- Latência zero. Estéreo com o mesmo ganho nos dois canais (mono também funciona).

## Estado e presets
- Parâmetros automatizáveis (5): AMOUNT, SMOOTH, RATE, SHAPE, MIX (APVTS).
- Padrão de passos: **não** automatizável (decisão do dono); salvo no projeto como filho `PATTERN` do estado.
  `getStateInformation` monta uma cópia do estado com o padrão lido dos atomics (não mexe no ValueTree de outra thread).
- Presets do usuário: XML `.epxshutter` com `schema`, `pluginVersion`, `mode`, parâmetros por nome (não por índice) e os passos.
  Campos desconhecidos são ignorados, valores fora da faixa são limitados: presets futuros (Fase 2) não quebram a v0.1.

## Modos (v1.0.0)
| Modo | O que faz | Faixas |
|---|---|---|
| GATE | `alvo = nivel * SHAPE(fase)` nos passos ligados, 0 nos desligados (igual à v0.1) | nível, chance |
| STUTTER | passo ligado: repete o começo do passo `REPEAT` (2-8) vezes; desligado: som normal. `saida = vivo + mix*amount*e*(nivel*repeticao - vivo)`, `e` suavizado em 1 ms, janela de 1 ms em cada emenda | nível, repeat, chance |
| RHYTHM | `alvo = nivel_i + (nivel_proximo - nivel_i) * curva(SHAPE, fase)`: o volume anda, sem corte seco | nível, chance |
| SEQUENCER | `REPEAT` pulsos no passo; cada pulso aberto por `GATE` do seu tempo, com SHAPE dentro do pulso | nível, gate, repeat, chance |

- O buffer do STUTTER (8 s, potência de 2) é alocado em `prepare()`; `process()` não aloca.
- A repetição parte do início real do passo (mesmo se o modo for ligado no meio do passo).

## Comprimento, swing e chance
- `locate(ppq, passo, comprimento, swing)` devolve passo, fase, duração do passo e o número da volta.
- Swing por par: o passo par fica com `0,5 + 0,25*swing` do par. Comprimento ímpar: o último passo fica reto.
- Chance: `hash(volta, passo) < chance` (SplitMix64). Determinista: o mesmo trecho da música sempre dá o mesmo resultado.

## Triggers
- SYNC: posição da timeline. AUDIO/MIDI: `local = ppq - ppqDoUltimoTrigger`; o padrão recomeça no passo 0 na amostra do evento.
- Áudio: envelope (ataque 0,5 ms, soltura 15 ms) do sidechain (bus 2, opcional) ou da própria entrada; dispara ao passar o limiar
  (`SENS`: -6 a -48 dBFS), rearma abaixo de metade do limiar, com hold-off de 30 ms.
- MIDI: posições dos note-on do bloco (até 256) entregues ao núcleo; o plugin não repassa MIDI.

## Padrões A-D
- 4 x 32 passos em `std::atomic` (sem trava). O parâmetro `Pattern` escolhe qual toca: automatizável.
- Estado: um filho `PATTERN bank="n"` por padrão. Projeto da v0.1 (um `PATTERN` sem `bank`, 16 passos) vira A-D.

## v1.2 — cadeia de sinal por amostra
```
entrada -> BAND (crossover LR4: parte com efeito | resto direto)
        -> FILTRO por passo (SVF passa-baixa, so enquanto algum passo usa)
        -> modo (GATE / RHYTHM / SEQUENCER: ganho; STUTTER: repeticao com PITCH e REVERSO)
        -> PAN por passo -> ECO sincronizado (RATE, FEEDBACK, MIX)
        -> + resto da BAND -> STUTTER de performance (notas C6-F6) -> saida
```
- Padrao tocando: CADEIA (por compasso) > nota C5-D#5 > parametro PATTERN. `Engine::process(..., Banks, ..., MidiEvent*)`.
- EVOLVE: `evolvedStep(passo, indice, periodo, amount)` e funcao pura do periodo da timeline (sem estado acumulado): o
  render sai igual em qualquer divisao de blocos.
- Cada recurso novo tem um caminho de bypass exato: com os valores padrao o motor faz as mesmas contas da v1.1.
- Interface: o processador guarda o pico de entrada e saida em 8 partes de cada passo (atomics) para a forma de onda.
