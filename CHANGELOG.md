# Changelog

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
