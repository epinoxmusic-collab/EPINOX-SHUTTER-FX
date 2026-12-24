# EPINOX SHUTTER FX — instruções do repositório
- Núcleo em `include/shutter/` é C++20 padrão, sem JUCE, sem alocação e sem trava na thread de áudio. JUCE só em `plugin/`.
- O som do plugin tem de ser idêntico ao do núcleo (o `ShutterPluginCheck` compara amostra a amostra).
- Antes de commitar: `cmake -S . -B build-core -DSHUTTER_BUILD_PLUGIN=OFF && cmake --build build-core && ctest --test-dir build-core`.
  Com o plugin: rodar também o `ShutterPluginCheck` (Linux: `xvfb-run`).
- REGRA PERMANENTE: toda entrega tem build e instalador para Windows e Mac (CI) e o número da versão no CHANGELOG, no commit e no resumo.
  Versão em um lugar só: `project(... VERSION x.y.z)` no `CMakeLists.txt`.
- Não implementar botões sem função nem recursos fictícios. O que for da Fase 2/3 não aparece na interface antes de funcionar.
- Não misturar a identidade do MOTION FX (curvas/automação contínua) com a do SHUTTER FX (passos).
- Windows: a janela é desenhada por software (`cmake/EpinoxSoftwareRenderer.cmake`). Não remover: o Direct2D derruba o Ableton com driver de vídeo antigo.
- Compatibilidade: Ableton Live 10.1+, Windows 10 1607+, macOS 10.13+ (Intel) / 11+ (Apple Silicon).
- Decisões de produto são do dono (Giliard). Registrar mudanças no `CHANGELOG.md` e dizer sempre o que não foi testado.
