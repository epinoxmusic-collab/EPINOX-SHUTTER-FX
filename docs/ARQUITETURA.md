# EPINOX SHUTTER FX — arquitetura (v0.1.0)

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

## Fase 2 (planejado, não implementado)
- 32 passos: troca do comprimento só na volta do ciclo, para não pular de fase.
- STUTTER: buffer circular pré-alocado no `prepareToPlay`, captura no início do passo, repetição com crossfade nas emendas.
- RHYTHM: acentos e piso de groove com headroom, sem saturação no caminho limpo.
- Swing por par de passos; randomização com semente (determinista).
- O formato do preset já guarda `mode`, para esses modos entrarem sem migração.
