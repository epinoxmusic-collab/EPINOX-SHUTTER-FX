    // ======== (incluido dentro do main de CoreTests.cpp) testes da Fase 2/3 e dos presets ========

    // helper: roda o motor novo com Params completos, blocos de tamanho `block`, com triggers MIDI opcionais
    auto runV2 = [](const std::vector<float>& in, double sr, int block, const Pattern& pat, const Params& p, double bpm, double ppq0,
                    bool playing, const std::vector<int>& midiAt = {}, std::vector<int>* stepsPerSample = nullptr,
                    const std::vector<float>* side = nullptr) {
        Engine e;
        e.prepare(sr);
        std::vector<float> out = in;
        const double inc = bpm / 60.0 / sr;
        for (std::size_t start = 0; start < out.size(); start += static_cast<std::size_t>(block)) {
            const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), out.size() - start));
            std::vector<int> trig;
            for (int t : midiAt)
                if (t >= static_cast<int>(start) && t < static_cast<int>(start) + n) trig.push_back(t - static_cast<int>(start));
            Transport t{playing, playing, ppq0 + static_cast<double>(start) * inc, true, bpm};
            const float* det = side != nullptr ? side->data() + start : nullptr;
            if (stepsPerSample != nullptr) {
                for (int i = 0; i < n; ++i) {  // amostra a amostra para registrar o passo (mesma conta, blocos de 1)
                    std::vector<int> tr1;
                    for (int x : trig) if (x == i) tr1.push_back(0);
                    Transport t1{playing, playing, ppq0 + static_cast<double>(start + static_cast<std::size_t>(i)) * inc, true, bpm};
                    stepsPerSample->push_back(e.process(out.data() + start + i, nullptr, 1, pat, p, t1, det ? det + i : nullptr, nullptr,
                                                        tr1.empty() ? nullptr : tr1.data(), static_cast<int>(tr1.size())));
                }
            } else {
                e.process(out.data() + start, nullptr, n, pat, p, t, det, nullptr, trig.empty() ? nullptr : trig.data(), static_cast<int>(trig.size()));
            }
        }
        return out;
    };
    auto noiseVec = [](std::size_t n, unsigned seed) {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> u(-1.0f, 1.0f);
        std::vector<float> v(n);
        for (auto& x : v) x = u(rng);
        return v;
    };
    auto maxAbsDiff = [](const std::vector<float>& a, const std::vector<float>& b) {
        double m = 0.0;
        for (std::size_t i = 0; i < a.size(); ++i) m = std::max(m, static_cast<double>(std::abs(a[i] - b[i])));
        return m;
    };
    // maior diferenca aceitando deslocamento de +-1 amostra (arredondamento do tempo numa fronteira)
    auto shiftTolerantMax = [](const std::vector<float>& a, const std::vector<float>& b) {
        double m = 0.0;
        for (std::size_t i = 1; i + 1 < a.size(); ++i) {
            const double d = std::min({std::abs(a[i] - b[i]), std::abs(a[i] - b[i - 1]), std::abs(a[i] - b[i + 1])});
            m = std::max(m, d);
        }
        return m;
    };
    auto maxJump = [](const std::vector<float>& v) {
        float m = 0.0f;
        for (std::size_t i = 1; i < v.size(); ++i) m = std::max(m, std::abs(v[i] - v[i - 1]));
        return m;
    };

    // ---------------- 12. compatibilidade: GATE com os padroes da v0.1 soa igual a v0.1, bit a bit
    {
        namespace v1 = epinox::shutter::v01;
        std::mt19937 rng(21);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        const auto in = noiseVec(48000 * 3, 99);
        bool allSame = true;
        for (int trial = 0; trial < 40; ++trial) {
            v1::Pattern op{};
            Pattern np = defaultPattern();
            for (int i = 0; i < 16; ++i) {
                const bool on = u(rng) > 0.4f;
                const float lv = u(rng);
                op[static_cast<std::size_t>(i)] = {on, lv};
                np[static_cast<std::size_t>(i)].on = on;
                np[static_cast<std::size_t>(i)].level = lv;
            }
            v1::Params opp{u(rng), u(rng), u(rng), static_cast<int>(u(rng) * 9.99f), static_cast<v1::Shape>(static_cast<int>(u(rng) * 4.99f))};
            Params npp;
            npp.amount = opp.amount; npp.smooth = opp.smooth; npp.mix = opp.mix; npp.rate = opp.rate;
            npp.shape = static_cast<Shape>(static_cast<int>(opp.shape));
            const double sr = trial % 3 == 0 ? 44100.0 : (trial % 3 == 1 ? 48000.0 : 96000.0);
            const int block = 1 + static_cast<int>(u(rng) * 1500);
            const double bpm = 70.0 + u(rng) * 110.0, ppq0 = u(rng) * 8.0 - 2.0;
            v1::GateEngine oe; oe.prepare(sr);
            Engine ne; ne.prepare(sr);
            std::vector<float> a = in, b = in;
            const double inc = bpm / 60.0 / sr;
            for (std::size_t s0 = 0; s0 < a.size(); s0 += static_cast<std::size_t>(block)) {
                const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), a.size() - s0));
                const bool playing = (s0 / 7000) % 5 != 3;
                oe.process(a.data() + s0, nullptr, n, op, opp, v1::Transport{playing, true, ppq0 + static_cast<double>(s0) * inc, true, bpm});
                ne.process(b.data() + s0, nullptr, n, np, npp, Transport{playing, true, ppq0 + static_cast<double>(s0) * inc, true, bpm});
            }
            allSame = allSame && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
        }
        EXPECT(allSame, "GATE v0.2+ identico a v0.1 (40 padroes, taxas, buffers e transportes aleatorios)");
        for (int k = 0; k < 10; ++k) {  // os 10 presets originais, com os dados da v0.1
            const auto& fp = kFactoryPresets[static_cast<std::size_t>(k)];
            v1::Pattern op{};
            for (int i = 0; i < 16; ++i) op[static_cast<std::size_t>(i)] = {fp.level[static_cast<std::size_t>(i)] > 0.0f, fp.level[static_cast<std::size_t>(i)] > 0.0f ? fp.level[static_cast<std::size_t>(i)] : 1.0f};
            const v1::Params opp{fp.amount / 100.0f, fp.smooth / 100.0f, fp.mix / 100.0f, fp.rate, static_cast<v1::Shape>(static_cast<int>(fp.shape))};
            v1::GateEngine oe; oe.prepare(48000.0);
            std::vector<float> a = in;
            for (std::size_t s0 = 0; s0 < a.size(); s0 += 512)
                oe.process(a.data() + s0, nullptr, static_cast<int>(std::min<std::size_t>(512, a.size() - s0)), op, opp,
                           v1::Transport{true, true, 0.0 + static_cast<double>(s0) * (128.0 / 60.0 / 48000.0), true, 128.0});
            const auto b = runV2(in, 48000.0, 512, presetPattern(fp), presetParams(fp), 128.0, 0.0, true);
            EXPECT(std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0, std::string("preset da v0.1 com o mesmo som: ") + fp.name);
            EXPECT(fp.mode == Mode::Gate && fp.length == 16 && fp.swing == 0.0f && fp.trigger == Trigger::Sync, "preset v0.1 continua GATE/16/sem swing");
        }
    }

    // ---------------- 13. todos os modos: MIX 0 / AMOUNT 0 = original bit a bit; independe do bloco; finito
    {
        const auto in = noiseVec(48000 * 2, 5);
        for (int m = 0; m < kNumModes; ++m) {
            Pattern pat = defaultPattern();
            for (int i = 0; i < kMaxSteps; ++i) {
                auto& s = pat[static_cast<std::size_t>(i)];
                s.on = (i % 3) != 1; s.level = 0.3f + 0.7f * static_cast<float>((i * 7) % 10) / 9.0f;
                s.gate = 0.2f + 0.8f * static_cast<float>(i % 5) / 4.0f; s.repeat = 1 + (i % 8); s.chance = (i % 4 == 3) ? 0.5f : 1.0f;
            }
            Params p; p.mode = static_cast<Mode>(m); p.length = 13; p.swing = 0.4f; p.shape = Shape::Bell; p.smooth = 0.2f;
            p.mix = 0.0f;
            auto o = runV2(in, 48000.0, 256, pat, p, 128.0, 0.0, true);
            EXPECT(std::memcmp(o.data(), in.data(), in.size() * sizeof(float)) == 0, std::string("MIX 0 = original no modo ") + kModeNames[static_cast<std::size_t>(m)]);
            p.mix = 1.0f; p.amount = 0.0f;
            o = runV2(in, 48000.0, 256, pat, p, 128.0, 0.0, true);
            EXPECT(std::memcmp(o.data(), in.data(), in.size() * sizeof(float)) == 0, std::string("AMOUNT 0 = original no modo ") + kModeNames[static_cast<std::size_t>(m)]);
            p.amount = 1.0f;
            const auto ref = runV2(in, 48000.0, 1, pat, p, 128.0, 0.0, true);
            bool fin = true;
            for (float x : ref) fin = fin && std::isfinite(x) && std::abs(x) <= 1.0001f;
            EXPECT(fin, std::string("finito e sem ganho acima de 1 no modo ") + kModeNames[static_cast<std::size_t>(m)]);
            for (int block : {7, 64, 512, 4096}) {
                const auto o2 = runV2(in, 48000.0, block, pat, p, 128.0, 0.0, true);
                EXPECT(maxAbsDiff(o2, ref) < 1e-5, std::string("independe do bloco no modo ") + kModeNames[static_cast<std::size_t>(m)] + " bloco " + std::to_string(block));
            }
        }
    }

    // ---------------- 14. LENGTH (polirritmia): o ciclo tem `length` passos
    for (int len : {1, 3, 5, 7, 12, 16, 24, 31, 32}) {
        std::set<int> seen;
        int maxStep = -1;
        for (int k = 0; k < len * 3; ++k) {
            const auto a = locate((k + 0.5) * 0.25, 0.25, len);
            seen.insert(a.step);
            maxStep = std::max(maxStep, a.step);
            EXPECT(a.step == k % len && a.cycle == k / len, "passo e volta com length " + std::to_string(len));
        }
        EXPECT(static_cast<int>(seen.size()) == len && maxStep == len - 1, "percorre exatamente length passos: " + std::to_string(len));
    }

    // ---------------- 15. SWING: o par de passos dura o mesmo; o passo par fica com 50..75%
    {
        for (float sw : {0.0f, 0.3f, 0.6f, 1.0f}) {
            const double split = 0.5 + 0.25 * sw;
            // fronteira entre passo 0 e 1 em split*0.5 batidas (1/16)
            const auto before = locate(split * 0.5 - 1e-6, 0.25, 16, sw), after = locate(split * 0.5 + 1e-6, 0.25, 16, sw);
            EXPECT(before.step == 0 && after.step == 1, "fronteira do swing " + std::to_string(sw));
            const auto pairEnd = locate(0.5 - 1e-7, 0.25, 16, sw), next = locate(0.5 + 1e-7, 0.25, 16, sw);
            EXPECT(pairEnd.step == 1 && next.step == 2, "o par continua durando 2 passos");
            EXPECT(std::abs(before.stepBeats - 0.25 * 2 * split) < 1e-12 && std::abs(after.stepBeats - 0.25 * 2 * (1 - split)) < 1e-12, "duracao dos passos com swing");
        }
        const auto last = locate(4 * 0.25 + 0.1, 0.25, 5, 1.0f);  // length impar: o 5o passo fica sem swing
        EXPECT(last.step == 4 && std::abs(last.phase - 0.4) < 1e-9, "ultimo passo de comprimento impar sem swing");
        for (double ppq = -3.0; ppq < 6.0; ppq += 0.00731) {
            const auto a = locate(ppq, 0.25, 11, 0.7f);
            EXPECT(a.step >= 0 && a.step < 11 && a.phase >= 0.0 && a.phase < 1.0, "faixa valida com swing");
        }
    }

    // ---------------- 16. CHANCE: deterministica por volta, proporcao proxima da pedida
    {
        int pass = 0, total = 0;
        for (std::int64_t c = 0; c < 4000; ++c)
            for (int s = 0; s < 16; ++s) { pass += chancePasses(0.3f, c, s); ++total; }
        const double ratio = static_cast<double>(pass) / total;
        EXPECT(ratio > 0.28 && ratio < 0.32, "chance 30% => ~30%: " + std::to_string(ratio));
        EXPECT(chancePasses(1.0f, 5, 3) && !chancePasses(0.0f, 5, 3), "chance 100% sempre, 0% nunca");
        bool same = true;
        for (int i = 0; i < 100; ++i) same = same && chancePasses(0.5f, i, 7) == chancePasses(0.5f, i, 7);
        EXPECT(same, "mesma volta + mesmo passo => mesmo resultado");
        // render duas vezes = igual; passos que nao passam ficam fechados
        Pattern pat{};
        for (auto& s : pat) { s.on = true; s.level = 1.0f; s.chance = 0.5f; }
        std::vector<float> dc(48000 * 4, 1.0f);
        Params p; p.smooth = 0.0f;
        const auto a = runV2(dc, 48000.0, 333, pat, p, 120.0, 0.0, true), b = runV2(dc, 48000.0, 1024, pat, p, 120.0, 0.0, true);
        EXPECT(shiftTolerantMax(a, b) < 1e-5, "chance igual em qualquer bloco (no maximo 1 amostra de deslocamento por fronteira)");
        int closed = 0, opened = 0;
        const int sps = 6000;  // 1/16 a 120 BPM
        for (int k = 0; k < 32; ++k) { const float mid = a[static_cast<std::size_t>(k * sps + sps / 2)]; closed += mid < 0.01f; opened += mid > 0.99f; }
        EXPECT(closed > 6 && opened > 6 && closed + opened == 32, "passos com 50% abrem e fecham: " + std::to_string(opened) + "/" + std::to_string(closed));
    }

    // ---------------- 17. SEQUENCER: REPEAT pulsos por passo, cada um aberto por GATE do tempo
    {
        for (int reps : {1, 2, 3, 4, 8}) {
            for (float gate : {0.25f, 0.5f, 0.9f}) {
                Pattern pat{};
                for (auto& s : pat) { s.on = true; s.level = 1.0f; s.repeat = reps; s.gate = gate; }
                std::vector<float> dc(48000, 1.0f);
                Params p; p.mode = Mode::Sequencer; p.smooth = 0.0f; p.rate = 2;  // 1/4: passo de 24000 amostras a 120 BPM
                const auto o = runV2(dc, 48000.0, 512, pat, p, 120.0, 0.0, true);
                // conta aberturas e mede fracao aberta no 1o passo
                int openings = 0, openSamples = 0;
                bool prevOpen = false;
                for (int i = 0; i < 24000; ++i) {
                    const bool op = o[static_cast<std::size_t>(i)] > 0.5f;
                    if (op && !prevOpen) ++openings;
                    openSamples += op;
                    prevOpen = op;
                }
                EXPECT(openings == reps, "REPEAT " + std::to_string(reps) + " => " + std::to_string(openings) + " pulsos");
                const double frac = static_cast<double>(openSamples) / 24000.0;
                EXPECT(std::abs(frac - gate) < 0.02, "GATE " + std::to_string(gate) + " => aberto " + std::to_string(frac));
            }
        }
    }

    // ---------------- 18. RHYTHM: o volume anda entre os niveis, sem cortes secos
    {
        Pattern pat{};
        for (int i = 0; i < kMaxSteps; ++i) { pat[static_cast<std::size_t>(i)].on = true; pat[static_cast<std::size_t>(i)].level = (i % 2) ? 0.2f : 1.0f; }
        std::vector<float> dc(48000 * 2, 1.0f);
        Params p; p.mode = Mode::Rhythm; p.shape = Shape::Bell; p.smooth = 0.0f;
        const auto o = runV2(dc, 48000.0, 512, pat, p, 120.0, 0.0, true);
        EXPECT(maxJump(o) < 0.002f, "RHYTHM Bell sem degrau: " + std::to_string(maxJump(o)));
        const float a = o[0 + 10], mid = o[3000], b = o[6000 - 10];
        EXPECT(a > 0.95f && mid > 0.5f && mid < 0.7f && b < 0.25f, "vai de 1,0 a 0,2 ao longo do passo");
        p.shape = Shape::Square;  // degraus: segura o nivel de cada passo
        const auto q = runV2(dc, 48000.0, 512, pat, p, 120.0, 0.0, true);
        EXPECT(std::abs(q[3000] - 1.0f) < 1e-3f && std::abs(q[9000] - 0.2f) < 1e-3f, "RHYTHM Square segura o nivel");
        EXPECT(maxJump(q) < 0.05f, "degraus suavizados (anti-clique)");
    }

    // ---------------- 19. STUTTER: o passo repete o seu comeco N vezes; desligado = som normal
    {
        const double sr = 48000.0, bpm = 120.0;
        const int sps = 24000;  // 1/4 a 120 BPM
        const auto in = noiseVec(static_cast<std::size_t>(sps) * 4, 77);
        for (int reps : {2, 3, 4, 8}) {
            Pattern pat{};
            for (int i = 0; i < kMaxSteps; ++i) { pat[static_cast<std::size_t>(i)].on = (i % 2) == 1; pat[static_cast<std::size_t>(i)].repeat = reps; }
            Params p; p.mode = Mode::Stutter; p.rate = 2; p.length = 4;
            const auto o = runV2(in, sr, 512, pat, p, bpm, 0.0, true);
            // passo 0 (desligado): som original (depois de 2 ms do inicio, ja passou a suavizacao)
            bool live = true;
            for (int i = 200; i < sps; ++i) live = live && o[static_cast<std::size_t>(i)] == in[static_cast<std::size_t>(i)];
            EXPECT(live, "passo desligado = original exato, reps " + std::to_string(reps));
            // passo 1 (ligado): a 1a fatia e o proprio som; as seguintes repetem a 1a (fora das janelas de 1 ms)
            const int slice = sps / reps, f = std::min(48, slice / 8);
            double err = 0.0;
            for (int r = 1; r < reps; ++r)
                for (int k = f + 2; k < slice - f - 2; ++k) {
                    const auto idx = static_cast<std::size_t>(sps + r * slice + k);
                    err = std::max(err, static_cast<double>(std::abs(o[idx] - in[static_cast<std::size_t>(sps + k)])));
                }
            EXPECT(err < 1e-5, "repeticao = comeco do passo, reps " + std::to_string(reps) + " err " + std::to_string(err));
            double firstErr = 0.0;
            for (int k = f + 2; k < slice - f - 2; ++k) firstErr = std::max(firstErr, static_cast<double>(std::abs(o[static_cast<std::size_t>(sps + k)] - in[static_cast<std::size_t>(sps + k)])));
            EXPECT(firstErr < 1e-5, "1a fatia e o som ao vivo");
        }
        // REPEAT 1 no STUTTER vale 2 (minimo)
        EXPECT(stutterRepeats(1) == 2 && stutterRepeats(5) == 5 && stutterRepeats(99) == 8, "repeticoes do stutter 2..8");
        // sem cliques: senoide grave, emendas com janela (degrau limitado pela propria senoide + janela)
        std::vector<float> sine(static_cast<std::size_t>(sr * 2));
        for (std::size_t i = 0; i < sine.size(); ++i) sine[i] = 0.8f * static_cast<float>(std::sin(2.0 * 3.141592653589793 * 110.0 * static_cast<double>(i) / sr));
        Pattern pat{};
        for (auto& s : pat) { s.on = true; s.repeat = 3; }
        Params p; p.mode = Mode::Stutter; p.rate = 4;
        const auto o = runV2(sine, sr, 512, pat, p, 128.0, 0.0, true);
        const float sineStep = 0.8f * 2.0f * 3.1416f * 110.0f / 48000.0f;  // maior degrau natural da senoide
        // emenda com janela de 1 ms (48 amostras): no pior caso troca 1,6 de amplitude em 48 amostras; um clique seria ~1
        EXPECT(maxJump(o) < sineStep + 1.6f / 48.0f + 1e-3f, "STUTTER sem clique nas emendas: " + std::to_string(maxJump(o)));
    }

    // ---------------- 20. TRIGGER MIDI: o padrao recomeca do passo 0 na amostra do note-on
    {
        std::vector<float> dc(48000, 1.0f);
        std::vector<int> steps;
        Params p; p.trigger = Trigger::Midi; p.rate = 4;
        const std::vector<int> notes{10000, 23456};
        runV2(dc, 48000.0, 777, defaultPattern(), p, 120.0, 0.0, true, notes, &steps);
        EXPECT(steps[10000] == 0 && steps[10000 + 5999] == 0 && steps[10000 + 6000] == 1, "note-on em 10000 => passo 0 ali, passo 1 6000 amostras depois");
        EXPECT(steps[23456] == 0 && steps[23456 + 6001] == 1, "segundo note-on reinicia de novo");
        // mesmo resultado com outra divisao em blocos
        const auto a = runV2(dc, 48000.0, 64, defaultPattern(), p, 120.0, 0.0, true, notes);
        const auto b = runV2(dc, 48000.0, 4096, defaultPattern(), p, 120.0, 0.0, true, notes);
        EXPECT(shiftTolerantMax(a, b) < 1e-5, "trigger MIDI independe do bloco");
    }

    // ---------------- 21. TRIGGER AUDIO: um ataque no sidechain reinicia o padrao; sensibilidade e hold-off
    {
        std::vector<float> dc(48000, 0.5f);
        std::vector<float> side(48000, 0.0f);
        for (int k : {5000, 5300, 20000}) for (int i = 0; i < 200; ++i) side[static_cast<std::size_t>(k + i)] = 0.9f * ((i % 2) ? 1.0f : -1.0f);
        Params p; p.trigger = Trigger::Audio; p.sens = 0.5f;
        std::vector<int> steps;
        runV2(dc, 48000.0, 256, defaultPattern(), p, 120.0, 1.3, true, {}, &steps, &side);  // comeca no passo 5
        EXPECT(steps[4999] != 0, "antes do ataque o padrao esta longe do passo 0");
        int at = -1;
        for (int i = 4995; i < 5050; ++i) if (steps[static_cast<std::size_t>(i)] == 0) { at = i; break; }
        EXPECT(at >= 5000 && at <= 5003, "ataque em 5000 => passo 0 em " + std::to_string(at) + " (atraso < 4 amostras)");
        {
            Engine e; e.prepare(48000.0);
            std::vector<float> buf(48000, 0.5f);
            e.process(buf.data(), nullptr, 48000, defaultPattern(), p, Transport{true, true, 1.3, true, 120.0}, side.data());
            EXPECT(e.triggerCount() == 2, "3 ataques, o 2o dentro do hold-off de 30 ms => 2 triggers: " + std::to_string(e.triggerCount()));
        }
        EXPECT(steps[20000 + 3] == 0 && steps[19990] != 0, "ataque em 20000 reinicia de novo");
        Params q = p; q.sens = 0.0f;  // -6 dBFS: um ataque de -12 dB nao dispara
        std::vector<float> weak(48000, 0.0f);
        for (int i = 0; i < 200; ++i) weak[static_cast<std::size_t>(8000 + i)] = 0.25f;
        Engine e; e.prepare(48000.0);
        std::vector<float> buf(48000, 0.5f);
        e.process(buf.data(), nullptr, 48000, defaultPattern(), q, Transport{true, true, 0.0, true, 120.0}, weak.data());
        EXPECT(e.triggerCount() == 0, "sensibilidade 0 ignora ataque fraco");
        q.sens = 1.0f;
        Engine e2; e2.prepare(48000.0);
        std::vector<float> buf2(48000, 0.5f);
        e2.process(buf2.data(), nullptr, 48000, defaultPattern(), q, Transport{true, true, 0.0, true, 120.0}, weak.data());
        EXPECT(e2.triggerCount() == 1, "sensibilidade 1 pega o ataque fraco");
        {   // ataques em semicolcheias a 120 BPM (125 ms): todos disparam
            std::vector<float> hats(48000, 0.0f);
            int expected = 0;
            for (int t = 1000; t + 100 < 48000; t += 6000, ++expected) for (int i = 0; i < 60; ++i) hats[static_cast<std::size_t>(t + i)] = 0.7f * std::exp(-i / 20.0f);
            Engine e4; e4.prepare(48000.0);
            std::vector<float> b4(48000, 0.5f);
            e4.process(b4.data(), nullptr, 48000, defaultPattern(), p, Transport{true, true, 0.0, true, 120.0}, hats.data());
            EXPECT(e4.triggerCount() == expected, "ataques a cada 125 ms: " + std::to_string(e4.triggerCount()) + "/" + std::to_string(expected));
        }
        // sem sidechain, detecta na propria entrada
        std::vector<float> self(48000, 0.0f);
        for (int i = 0; i < 100; ++i) self[static_cast<std::size_t>(30000 + i)] = 0.9f;
        Engine e3; e3.prepare(48000.0);
        e3.process(self.data(), nullptr, 48000, defaultPattern(), p, Transport{true, true, 0.0, true, 120.0});
        EXPECT(e3.triggerCount() == 1, "trigger pela propria entrada");
    }

    // ---------------- 22. novas formas (SHAPE): faixa e valores
    {
        EXPECT(std::abs(shapeGain(Shape::Triangle, 0.5) - 1.0f) < 1e-6f && shapeGain(Shape::Triangle, 0.0) < 1e-6f, "triangle");
        EXPECT(shapeGain(Shape::SoftSquare, 0.5) == 1.0f && shapeGain(Shape::SoftSquare, 0.0) < 1e-6f && shapeGain(Shape::SoftSquare, 0.06) > 0.4f, "soft square");
        EXPECT(std::abs(shapeGain(Shape::Swell, 0.5) - 0.25f) < 1e-6f, "swell");
        for (int s = 0; s < kNumShapes; ++s)
            for (double ph = 0.0; ph < 1.0; ph += 0.01) {
                const float e = rhythmEase(static_cast<Shape>(s), ph);
                EXPECT(e >= 0.0f && e <= 1.0001f, "rhythmEase em [0,1]");
            }
    }

    // ---------------- 23. automacao maluca em todos os modos, com sidechain e MIDI: finito, sem passar de 1x
    {
        std::mt19937 rng(8);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        for (double sr : {44100.0, 96000.0}) {
            Engine e; e.prepare(sr);
            std::vector<float> L(2048), R(2048), S(2048);
            double ppq = -1.0;
            bool ok = true;
            for (int b = 0; b < 400; ++b) {
                const int n = 1 + static_cast<int>(u(rng) * 2047);
                for (int i = 0; i < n; ++i) { L[static_cast<std::size_t>(i)] = (u(rng) - 0.5f) * 2.0f; R[static_cast<std::size_t>(i)] = (u(rng) - 0.5f) * 2.0f; S[static_cast<std::size_t>(i)] = u(rng) > 0.995f ? 1.0f : 0.0f; }
                Params p;
                p.amount = u(rng); p.smooth = u(rng); p.mix = u(rng); p.rate = static_cast<int>(u(rng) * 10); p.shape = static_cast<Shape>(static_cast<int>(u(rng) * 7.99f));
                p.mode = static_cast<Mode>(static_cast<int>(u(rng) * 3.99f)); p.length = 1 + static_cast<int>(u(rng) * 31.99f); p.swing = u(rng);
                p.trigger = static_cast<Trigger>(static_cast<int>(u(rng) * 2.99f)); p.sens = u(rng);
                Pattern pat{};
                for (auto& s : pat) { s.on = u(rng) > 0.3f; s.level = u(rng); s.gate = 0.05f + 0.95f * u(rng); s.repeat = 1 + static_cast<int>(u(rng) * 7.99f); s.chance = u(rng); }
                std::vector<int> mt;
                for (int i = 0; i < n; i += 1 + static_cast<int>(u(rng) * 600)) mt.push_back(i);
                const int st = e.process(L.data(), R.data(), n, pat, p, Transport{b % 7 != 0, true, ppq, true, 40.0 + u(rng) * 200.0}, S.data(), S.data(), mt.data(), static_cast<int>(mt.size()));
                ok = ok && st >= 0 && st < kMaxSteps;
                for (int i = 0; i < n; ++i) ok = ok && std::isfinite(L[static_cast<std::size_t>(i)]) && std::isfinite(R[static_cast<std::size_t>(i)]) && std::abs(L[static_cast<std::size_t>(i)]) <= 1.0001f;
                ppq += (b % 31 == 0) ? -2.5 : n * 140.0 / 60.0 / sr;
            }
            EXPECT(ok, "estresse dos 4 modos, sr " + std::to_string(static_cast<int>(sr)));
        }
    }

    // ---------------- 24. presets de fabrica (60)
    {
        std::set<std::string> names;
        int perMode[kNumModes] = {0, 0, 0, 0};
        for (const auto& fp : kFactoryPresets) {
            names.insert(fp.name);
            ++perMode[static_cast<int>(fp.mode)];
            EXPECT(fp.rate >= 0 && fp.rate < kNumRates && static_cast<int>(fp.shape) < kNumShapes && fp.length >= 1 && fp.length <= kMaxSteps, std::string("faixas ") + fp.name);
            EXPECT(fp.amount >= 0 && fp.amount <= 100 && fp.smooth >= 0 && fp.smooth <= 100 && fp.mix >= 0 && fp.mix <= 100 && fp.swing >= 0 && fp.swing <= 100 && fp.sens >= 0 && fp.sens <= 100, std::string("percentuais ") + fp.name);
            int on = 0;
            for (int i = 0; i < kMaxSteps; ++i) {
                const auto k = static_cast<std::size_t>(i);
                EXPECT(fp.level[k] >= 0 && fp.level[k] <= 1 && fp.gate[k] >= 0.05f && fp.gate[k] <= 1 && fp.chance[k] >= 0 && fp.chance[k] <= 1 && fp.repeat[k] >= 1 && fp.repeat[k] <= 8, std::string("passo ") + fp.name);
                if (i < fp.length) on += fp.level[k] > 0.0f;
            }
            EXPECT(on >= 1, std::string("algum passo ligado ") + fp.name);
            const auto in = noiseVec(48000 * 8, 3);
            std::vector<int> midi;
            for (int t = 1000; t < 48000 * 8; t += 24000) midi.push_back(t);
            std::vector<float> side(in.size(), 0.0f);
            for (int t = 2000; t < 48000 * 8 - 400; t += 22050) for (int i = 0; i < 300; ++i) side[static_cast<std::size_t>(t + i)] = 0.9f;
            const auto o = runV2(in, 48000.0, 512, presetPattern(fp), presetParams(fp), 128.0, 0.0, true, midi, nullptr, &side);
            bool fin = true;
            bool boosts = fp.echoMix > 0.0f || fp.band != Band::Full;  // eco, filtro ressonante e crossover (fase) podem passar do pico de entrada
            for (int k = 0; k < kMaxSteps; ++k) boosts = boosts || fp.cutoff[static_cast<std::size_t>(k)] < 1.0f;
            const float bound = boosts ? 6.0f : 1.0001f;
            for (float x : o) fin = fin && std::isfinite(x) && std::abs(x) <= bound;
            EXPECT(fin, std::string("preset finito: ") + fp.name);
            EXPECT(maxAbsDiff(o, in) > 0.05, std::string("preset muda o som de forma audivel: ") + fp.name);
        }
        EXPECT(names.size() == static_cast<std::size_t>(kNumFactoryPresets) && kNumFactoryPresets == 112, "112 presets com nomes unicos");
        for (int m = 0; m < kNumModes; ++m) EXPECT(perMode[m] >= 10, std::string("pelo menos 10 presets no modo ") + kModeNames[static_cast<std::size_t>(m)]);
        const char* expected[] = {"Techno Shutter", "Melodic Gate", "Rhythmic Flow", "Space Cut", "Minimal Pulse",
                                  "Progressive Motion", "Dark Groove", "Industrial Sequence", "Broken Rhythm", "Deep Stutter"};
        for (int i = 0; i < 10; ++i) EXPECT(std::string(kFactoryPresets[static_cast<std::size_t>(i)].name) == expected[i], std::string("preset original na mesma posicao: ") + expected[i]);
    }
