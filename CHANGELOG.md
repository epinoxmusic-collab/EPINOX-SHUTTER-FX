# Changelog

## 1.2.1 — 2026-12-25
Pacote melodic: 30 presets novos (total 142). Som, parâmetros e os 112 presets anteriores iguais à 1.2.0. Build e instalador para Windows e Mac.
- Categorias "Melodic - ...": Arp (4), Lead (2), Pad (6), Progressive (6), Breakdown (6) e Afterhours (6).
- Usam os recursos da v1.2: eco sincronizado (1/8D, 1/4T...), pan por passo, filtro por passo com subida de tensão, multibanda (só agudos / só médios / sidechain nos graves), forma por passo, evolve, tape stop, reverso e cadeia (MT Starlight Chain).
- Testes: núcleo 12.452 verificações e `ShutterPluginCheck` 36.788 no Linux, 0 falhas (os 142 presets carregados no plugin e comparados com o núcleo).
- Não testado: no Ableton e num Mac real.

## 1.2.0 — 2026-12-25
Versão grande: multibanda, filtro/pan/pitch/reverso/forma por passo, eco com feedback, evolve, cadeia, performance por MIDI,
forma de onda e MIDI do padrão. Com tudo da v1.2 no padrão, o som é o mesmo da v1.1 (o GATE continua bit a bit igual à v0.1).
Projetos e presets antigos abrem iguais. Build e instalador para Windows e Mac.
- **BANDA (multibanda):** o efeito age em tudo ou só em graves, médios ou agudos (crossover Linkwitz-Riley de 4ª ordem; divisões ajustáveis 40 Hz-1 kHz e 800 Hz-12 kHz). O resto passa direto. Com BANDA diferente de "Tudo", o som passa pelo crossover (mesmo volume em todas as frequências, com a fase de um crossover).
- **Faixas novas por passo:** FILTRO (passa-baixa ressonante 40 Hz-20 kHz, com RESO), PAN (balanço estéreo), FORMA (forma do volume só daquele passo); no STUTTER, PITCH (a última repetição desce até -24 semitons; tape stop) e REVERSO (repetições ao contrário).
- **ECO sincronizado** depois do corte: ECO RATE (1/32 a 1/2, com pontuado e tercina), FEEDBACK (0-95%) e ECO MIX. Os passos fechados ficam com o rastro do eco.
- **EVOLVE:** a cada 2, 4, 8 ou 16 compassos alguns passos mudam (liga/desliga e nível) a partir do padrão original, com sorteio fixo (o render sai sempre igual).
- **CADEIA:** até 8 compassos, um padrão A-D em cada; o botão do padrão que está tocando fica marcado.
- **Performance por MIDI:** C5-D#5 trocam o padrão ao vivo; segurar C6-F6 faz stutter (1/4, 1/8, 1/16, 1/32, 1/8T, 1/16T) só enquanto a tecla estiver apertada. Clicar num padrão (ou automatizar PATTERN) solta a nota de padrão. As notas reservadas não reiniciam o padrão no TRIGGER MIDI (o kick no C1 continua funcionando).
- **Forma de onda ao vivo** atrás dos passos: entrada (verde escuro) e saída (clara), 8 pontos por passo.
- **MIDI do padrão:** arrastar o botão MIDI para o Ableton cria um clipe com uma volta do padrão (nota C3, velocity = nível; SEQUENCER e STUTTER viram pulsos). Clicar salva o `.mid`.
- Interface: páginas SOM / BANDA / ECO / MOVIMENTO; só aparecem as faixas que o modo usa.
- 22 presets novos que usam os recursos (Multibanda, Filtro, Pan, Tape Stop, Eco, Forma, Evolve, Cadeia): total 112. Os 90 anteriores não mudaram.
- 10 parâmetros automatizáveis novos (total 21); presets do usuário no formato 3 (os antigos continuam abrindo).
- Testes: núcleo 11.312 verificações e `ShutterPluginCheck` 34.688 no Linux, 0 falhas (inclui plugin = núcleo com tudo ligado, em blocos de 1 a 512 amostras).
- Não testado: no Ableton e num Mac real (em especial o arrastar do MIDI e as notas de performance, que dependem do DAW).

## 1.1.0 — 2026-12-24
Pacote techno: 30 presets novos (total 90). Som do núcleo, parâmetros e os 60 presets anteriores iguais à 1.0.1. Build e instalador para Windows e Mac.
- 30 presets "Techno - ..." em 9 estilos: Melodic (4), Progressive (2), Peak Time (4), Hard (4), Hypnotic (4), Minimal (3), Dub (3), Industrial (3), Acid (3). Usam os 4 modos (Gate, Stutter, Rhythm, Sequencer), polirritmia (7 sobre 4, 13 passos), swing, chance, ratchet e trigger por áudio (Hard Kick Duck).
- Gerados por `tools/gen_presets.py`. Os 10 da v0.1 continuam os primeiros e iguais.
- Testes: núcleo 9.540 verificações e `ShutterPluginCheck` 7.769 no Linux, 0 falhas (todos os 90 presets carregados no plugin e comparados com o núcleo).
- Downloads do GitHub (artefatos) com a versão no nome: `EPINOX-SHUTTER-FX-v1.1.0-Windows` e `EPINOX-SHUTTER-FX-v1.1.0-Mac`.
- Não testado: no Ableton e num Mac real.

## 1.0.1 — 2026-12-24
Marca nova no cabeçalho. Som, presets e parâmetros iguais à 1.0.0. Build e instalador para Windows e Mac.
- Logo **EPINOX** (arco verde + letras, imagem com transparência embutida no plugin) e, ao lado, **SHUTTER FX** desenhado com letras finas e geométricas no mesmo estilo do logo, com a mesma largura, a mesma altura e a mesma base do EPINOX (FX em verde).
- Marca num arquivo compartilhado entre os plugins Epinox (`plugin/EpinoxBrand.h`: paleta, logo e letras).
- Correção: depois de redimensionar a janela, as abas de faixa (NÍVEL, CHANCE...) voltavam para a posição errada; agora ficam sempre lado a lado.
- Não testado: no Ableton e num Mac real.

## 1.0.0 — 2026-12-24
Fases 2 e 3 do blueprint completas e 50 presets novos (60 no total). Build e instalador para Windows (VST3) e Mac (VST3 + AU, universal).
- **4 modos de verdade** (abas no topo, automatizáveis):
  - **GATE:** o mesmo da v0.1, agora com CHANCE por passo. Os 10 presets da v0.1 soam **bit a bit iguais** (teste contra uma cópia congelada do núcleo da v0.1).
  - **STUTTER:** os passos ligados repetem o começo do próprio passo de 2 a 8 vezes (faixa REPEAT); os desligados deixam o som passar. Buffer de 8 s alocado só no `prepareToPlay`; emendas com janela de 1 ms (sem clique).
  - **RHYTHM:** o volume anda do nível de um passo ao do próximo, sem cortes secos; o SHAPE escolhe a curva (Square = degraus).
  - **SEQUENCER:** cada passo com pulsos (REPEAT 1 a 8), tempo aberto de cada pulso (GATE 5% a 100%) e chance.
- **Faixas por passo** acima da matriz: NÍVEL, GATE, REPEAT e CHANCE (só aparecem as que o modo usa). A CHANCE é sorteada de forma fixa por volta do padrão: o render/bounce sai sempre igual.
- **PASSOS 1 a 32** (duas linhas acima de 16). Comprimentos como 5, 7 ou 12 criam **polirritmia** contra o compasso. Passos além do comprimento ficam apagados e não são editáveis.
- **SWING** (0 a 100%): o passo par de cada par fica com 50% a 75% do tempo do par; comprimento ímpar deixa o último passo reto.
- **TRIGGER:** SYNC (timeline), AUDIO (cada ataque reinicia o padrão no passo 0; usa o **sidechain** quando ligado, senão a própria entrada; SENS de -6 a -48 dBFS; detecção em menos de 4 amostras) e MIDI (cada note-on reinicia o padrão na amostra exata; no Ableton, mande uma faixa MIDI para o plugin).
- **4 padrões (A, B, C, D)** por instância, com troca automatizável (parâmetro *Pattern*): dá para mudar de padrão durante a música. Shift+clique copia o padrão atual para outro. **RANDOM** (sorteia de acordo com o modo) e **LIMPAR**.
- **SHAPE:** 3 formas novas (Triangle, Soft Square, Swell), 8 no total.
- **60 presets** (10 da v0.1 + 50 novos) em todos os modos: Gate (24), Sequencer (16), Stutter (10) e Rhythm (10), incluindo polirritmia, swing, trigger por áudio e por MIDI. Gerados por `tools/gen_presets.py`.
- **Compatibilidade:** projetos da v0.1 abrem com o mesmo som (o padrão de 16 passos vira A-D; novos parâmetros no padrão da v0.1). Presets do usuário da v0.1 (schema 1) carregam; os novos salvam modo, passos, swing, trigger e os 4 padrões (schema 2).
- **Parâmetros automatizáveis (11):** Amount, Smooth, Rate, Shape, Mix, Mode, Length, Swing, Trigger, Sensitivity e Pattern.
- **Testes:** núcleo com 8.430 verificações (compatibilidade bit a bit com a v0.1, MIX/AMOUNT 0 = original nos 4 modos, independência do tamanho de bloco, polirritmia, swing, chance, pulsos e gate do SEQUENCER, movimento do RHYTHM, repetições e emendas do STUTTER, trigger MIDI na amostra, trigger por áudio com sensibilidade e hold-off, estresse com automação extrema, 60 presets), conferidos por mutação. Validação do plugin (`ShutterPluginCheck`, 6.689 no Linux): som do plugin idêntico ao núcleo, estado com os 4 padrões, projeto e preset da v0.1, MIDI e sidechain pelo `processBlock`, troca de padrão automatizada, abas, faixas, 32 passos, RANDOM/LIMPAR/cópia e interface sem sobreposição em todos os modos.
- **Não testado:** no Ableton (sidechain e roteamento de MIDI para o plugin são do Ableton e precisam ser conferidos lá) e num Mac real.

## 0.1.0 — 2026-12-24
Primeira versão (Fase 1 do blueprint: MVP no modo GATE). Build e instalador para Windows (VST3) e Mac (VST3 + AU, universal).
- **Matriz de 16 passos:** cada passo liga/desliga e tem intensidade própria. Arrastar na barra define a intensidade; clicar no LED (ou botão direito na barra) liga/desliga; arrastar pelos LEDs pinta vários passos. O passo que está tocando acende.
- **Modo GATE:** corte rítmico sincronizado com o projeto, **na amostra exata** (a posição é calculada amostra por amostra a partir da timeline do Ableton, sem atraso de bloco).
- **Controles:** AMOUNT (profundidade do corte), SMOOTH (suavização de 0,5 a 40 ms; sempre há um mínimo anti-clique), RATE (1/1 a 1/32 e tercinas 1/4T a 1/32T), SHAPE (Square, Ramp Down, Ramp Up, Bell, Exp Decay) e MIX. Os cinco são automatizáveis; AMOUNT e MIX mudam com rampa de 20 ms (sem "zipper").
- **Transporte parado:** o plugin continua cortando no BPM do projeto; ao dar play, alinha com a timeline.
- **Passos salvos no projeto** (não são automatizáveis, para não encher a automação e o desfazer do Ableton).
- **10 presets de fábrica:** Techno Shutter, Melodic Gate, Rhythmic Flow, Space Cut, Minimal Pulse, Progressive Motion, Dark Groove, Industrial Sequence, Broken Rhythm e Deep Stutter (este como gate rápido em 1/32; o modo Stutter de verdade é da Fase 2). Lista à direita e setas no topo.
- **Presets do usuário:** botão SALVAR grava em `%APPDATA%\EPINOX MUSIC\SHUTTER FX\Presets` (Windows) ou `~/Library/Application Support/EPINOX MUSIC/SHUTTER FX/Presets` (Mac), arquivos `.epxshutter`.
- **Interface** na direção do mockup (`docs/mockup-shutter-fx.png`), 960x540, redimensionável (60% a 150%, proporção fixa). Na Fase 1 só aparece o que funciona: sem abas Stutter/Rhythm/Sequencer, SYNC liga/desliga e TRIGGER.
- **Estabilidade:** no Windows a janela é desenhada por software (o Direct2D derrubava o Ableton com driver de vídeo antigo, mesmo caso do EPINOX MIDI, MOTION FX, TEXTURE FX e VOX). Mac: Intel a partir do macOS 10.13, Apple Silicon a partir do 11; Windows 10 (1607) ou mais novo; Ableton Live 10.1 ou mais novo.
- **Testes:** núcleo DSP com 3.711 verificações (fronteira dos passos na amostra certa em 44,1/48/96 kHz e buffers de 1 a 2048, mesmo resultado para qualquer divisão em blocos, MIX 0 e AMOUNT 0 devolvem o som original bit a bit, degrau máximo limitado pela suavização, sem NaN com automação extrema, transporte parado, tercinas, presets), conferidos por mutação. Validação do plugin (`ShutterPluginCheck`, 771 verificações no Linux): som do plugin idêntico ao do núcleo, estado do projeto, presets de fábrica e do usuário, interface em 6 tamanhos sem sobreposição, edição com o mouse e, no Windows, o renderizador por software.
- **Não testado:** no Ableton (Windows e Mac), num Mac real e com os instaladores instalados de fato.
