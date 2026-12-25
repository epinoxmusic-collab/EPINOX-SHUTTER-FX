    // ======== (incluido dentro do main de CoreTests.cpp) testes da v1.2 ========
    // BAND, FILTRO, PAN, PITCH/REVERSO, FORMA por passo, EVOLVE, CADEIA e performance por MIDI.
    {
        struct Run {
            std::vector<float> L, R;
            std::vector<int> bankAt;  // padrao tocando no fim de cada bloco
            int triggers = 0;
        };
        // roda o motor da v1.2 (estereo ou mono), blocos de `block`, eventos MIDI em amostras absolutas
        auto runV3 = [](const std::vector<float>& inL, const std::vector<float>* inR, double sr, int block, const Banks& banks, const Params& p,
                        double bpm, double ppq0, bool playing, std::vector<MidiEvent> events = {}) {
            Engine e;
            e.prepare(sr);
            Run r;
            r.L = inL;
            if (inR != nullptr) r.R = *inR;
            const double inc = bpm / 60.0 / sr;
            std::vector<MidiEvent> ev;
            for (std::size_t start = 0; start < r.L.size(); start += static_cast<std::size_t>(block)) {
                const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), r.L.size() - start));
                ev.clear();
                for (const auto& m : events)
                    if (m.sample >= static_cast<int>(start) && m.sample < static_cast<int>(start) + n)
                        ev.push_back(MidiEvent{m.sample - static_cast<int>(start), m.note, m.on});
                Transport t{playing, playing, ppq0 + static_cast<double>(start) * inc, true, bpm};
                e.process(r.L.data() + start, inR != nullptr ? r.R.data() + start : nullptr, n, banks, p, t, nullptr, nullptr,
                          ev.empty() ? nullptr : ev.data(), static_cast<int>(ev.size()));
                r.bankAt.push_back(e.activeBank());
            }
            r.triggers = e.triggerCount();
            return r;
        };
        auto oneBank = [](const Pattern& pat) {
            Banks b;
            b.bank = {&pat, &pat, &pat, &pat};
            return b;
        };
        auto sine = [](double hz, double sr, std::size_t n, float amp = 0.5f) {
            std::vector<float> v(n);
            for (std::size_t i = 0; i < n; ++i) v[i] = amp * static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * hz * static_cast<double>(i) / sr));
            return v;
        };
        auto rms = [](const std::vector<float>& v, std::size_t a, std::size_t b) {
            double s = 0.0;
            for (std::size_t i = a; i < b && i < v.size(); ++i) s += static_cast<double>(v[i]) * v[i];
            return std::sqrt(s / static_cast<double>(std::max<std::size_t>(1, b - a)));
        };
        auto dB = [](double a, double b) { return 20.0 * std::log10(std::max(a, 1e-12) / std::max(b, 1e-12)); };
        Pattern allOn{}, allOffP{};
        for (auto& s : allOn) { s.on = true; s.level = 1.0f; }
        for (auto& s : allOffP) s.on = false;
        const double sr = 48000.0;
        const std::size_t N = 48000;

        // ---- BAND: com AMOUNT 0 a soma das faixas tem o mesmo volume em todas as frequencias (passa-tudo)
        for (int band = 1; band < kNumBands; ++band) {
            for (double hz : {40.0, 150.0, 700.0, 2500.0, 9000.0}) {
                Params p;
                p.band = static_cast<Band>(band);
                p.amount = 0.0f;
                const auto in = sine(hz, sr, N);
                const auto o = runV3(in, nullptr, sr, 512, oneBank(allOffP), p, 120.0, 0.0, true);
                const double d = dB(rms(o.L, N / 2, N), rms(in, N / 2, N));
                EXPECT(std::abs(d) < 0.1, std::string("BAND ") + kBandNames[static_cast<std::size_t>(band)] + " com AMOUNT 0: volume igual em " + std::to_string(hz) + " Hz (" + std::to_string(d) + " dB)");
            }
        }
        // ---- BAND: passos desligados cortam so a faixa escolhida
        {
            struct Case { Band band; double hz; bool cut; };
            const Case cases[] = {{Band::Low, 50.0, true},   {Band::Low, 6000.0, false}, {Band::Low, 1000.0, false},
                                  {Band::Mid, 900.0, true},  {Band::Mid, 40.0, false},   {Band::Mid, 10000.0, false},
                                  {Band::High, 8000.0, true}, {Band::High, 60.0, false}, {Band::High, 600.0, false}};
            for (const auto& c : cases) {
                Params p;
                p.band = c.band;
                const auto in = sine(c.hz, sr, N);
                const auto o = runV3(in, nullptr, sr, 512, oneBank(allOffP), p, 120.0, 0.0, true);
                const double d = dB(rms(o.L, N / 2, N), rms(in, N / 2, N));
                const std::string what = std::string(kBandNames[static_cast<std::size_t>(static_cast<int>(c.band))]) + " " + std::to_string(c.hz) + " Hz: " + std::to_string(d) + " dB";
                if (c.cut) EXPECT(d < -24.0, "BAND corta a faixa escolhida (" + what + ")");
                else EXPECT(std::abs(d) < 1.0, "BAND deixa o resto passar (" + what + ")");
            }
            // Full volta a ser bit a bit o caminho antigo
            Params p;
            const auto in = noiseVec(N, 11);
            const auto a = runV3(in, nullptr, sr, 512, oneBank(defaultPattern()), p, 128.0, 0.0, true);
            const auto b = runV2(in, sr, 512, defaultPattern(), p, 128.0, 0.0, true);
            EXPECT(a.L == b, "BAND Full = mesmo som da v1.1, bit a bit");
        }

        // ---- FILTRO por passo
        {
            Pattern f = allOn;
            for (auto& s : f) s.cutoff = 0.2f;  // ~ 140 Hz
            Params p;
            p.reso = 0.0f;
            const auto hi = sine(5000.0, sr, N), lo = sine(50.0, sr, N);
            const auto oh = runV3(hi, nullptr, sr, 512, oneBank(f), p, 120.0, 0.0, true);
            const auto ol = runV3(lo, nullptr, sr, 512, oneBank(f), p, 120.0, 0.0, true);
            EXPECT(dB(rms(oh.L, N / 2, N), rms(hi, N / 2, N)) < -40.0, "FILTRO 0.2 corta 5 kHz");
            EXPECT(std::abs(dB(rms(ol.L, N / 2, N), rms(lo, N / 2, N))) < 1.5, "FILTRO 0.2 deixa 50 Hz passar");
            p.mix = 0.0f;
            const auto om = runV3(hi, nullptr, sr, 512, oneBank(f), p, 120.0, 0.0, true);
            EXPECT(om.L == hi, "FILTRO com MIX 0 = som original, bit a bit");
            // passos alternados aberto/fechado: o corte segue o passo
            Pattern alt = allOn;
            for (int i = 0; i < kMaxSteps; ++i) alt[static_cast<std::size_t>(i)].cutoff = i % 2 == 0 ? 1.0f : 0.15f;
            Params q;
            q.smooth = 0.0f;
            const auto oa = runV3(hi, nullptr, sr, 512, oneBank(alt), q, 120.0, 0.0, true);
            const std::size_t stepS = 6000;  // 1/16 a 120 BPM
            const double open = rms(oa.L, 4 * stepS + 1000, 5 * stepS - 200), shut = rms(oa.L, 5 * stepS + 1500, 6 * stepS - 200);
            EXPECT(std::abs(dB(open, rms(hi, 0, N))) < 1.0 && dB(shut, open) < -30.0, "FILTRO muda a cada passo (aberto / fechado): " + std::to_string(dB(open, rms(hi, 0, N))) + " / " + std::to_string(dB(shut, open)));
            // ressonancia: com RESO alto o som perto do corte fica mais forte
            Pattern rz = allOn;
            for (auto& s : rz) s.cutoff = 0.55f;
            const double fc = cutoffHz(0.55);
            const auto near = sine(fc, sr, N);
            Params r0, r1;
            r0.reso = 0.0f;
            r1.reso = 0.9f;
            const auto a0 = runV3(near, nullptr, sr, 512, oneBank(rz), r0, 120.0, 0.0, true);
            const auto a1 = runV3(near, nullptr, sr, 512, oneBank(rz), r1, 120.0, 0.0, true);
            EXPECT(dB(rms(a1.L, N / 2, N), rms(a0.L, N / 2, N)) > 9.0, "RESO realca o corte do FILTRO");
            bool fin = true;
            for (float x : a1.L) fin = fin && std::isfinite(x);
            EXPECT(fin, "FILTRO com RESO alto continua estavel");
            // de volta ao aberto: o filtro desliga sozinho e o som volta a ser o original
            Engine e;
            e.prepare(sr);
            std::vector<float> buf = noiseVec(N, 5), ref = buf;
            const double inc = 120.0 / 60.0 / sr;
            Banks bf = oneBank(f), bo = oneBank(allOn);
            for (std::size_t s0 = 0; s0 < N; s0 += 512) {
                const int n = static_cast<int>(std::min<std::size_t>(512, N - s0));
                e.process(buf.data() + s0, nullptr, n, s0 < N / 4 ? bf : bo, Params{}, Transport{true, true, static_cast<double>(s0) * inc, true, 120.0}, nullptr,
                          nullptr, nullptr, 0);
            }
            bool same = true;
            for (std::size_t i = N / 2; i < N; ++i) same = same && buf[i] == ref[i];
            EXPECT(same, "FILTRO desliga sozinho quando todos os passos voltam ao aberto (som original exato)");
        }

        // ---- PAN por passo
        {
            Pattern pr = allOn, pl = allOn;
            for (auto& s : pr) s.pan = 1.0f;
            for (auto& s : pl) s.pan = -0.5f;
            const auto in = noiseVec(N, 21);
            const auto o1 = runV3(in, &in, sr, 512, oneBank(pr), Params{}, 120.0, 0.0, true);
            EXPECT(rms(o1.L, N / 2, N) < 1e-4 && std::abs(dB(rms(o1.R, N / 2, N), rms(in, N / 2, N))) < 0.01, "PAN +100%: so a direita");
            const auto o2 = runV3(in, &in, sr, 512, oneBank(pl), Params{}, 120.0, 0.0, true);
            EXPECT(std::abs(dB(rms(o2.R, N / 2, N), rms(in, N / 2, N)) - dB(0.5, 1.0)) < 0.05 && std::abs(dB(rms(o2.L, N / 2, N), rms(in, N / 2, N))) < 0.01,
                   "PAN -50%: direita a metade, esquerda inteira");
            const auto o3 = runV3(in, nullptr, sr, 512, oneBank(pr), Params{}, 120.0, 0.0, true);
            EXPECT(o3.L == in, "PAN em faixa mono: nada muda");
            Params m0;
            m0.mix = 0.0f;
            const auto o4 = runV3(in, &in, sr, 512, oneBank(pr), m0, 120.0, 0.0, true);
            EXPECT(o4.L == in && o4.R == in, "PAN com MIX 0 = som original, bit a bit");
        }

        // ---- STUTTER: PITCH desce nas repeticoes e REVERSO toca ao contrario
        {
            Pattern st = allOffP;
            st[0].on = true;
            st[0].repeat = 2;
            st[0].pitch = -12.0f;
            Params p;
            p.mode = Mode::Stutter;
            p.rate = 2;  // 1/4: passo de 24000 amostras a 120 BPM, repeticoes de 12000
            p.length = 4;
            const auto in = sine(400.0, sr, N);
            const auto o = runV3(in, nullptr, sr, 512, oneBank(st), p, 120.0, 0.0, true);
            auto crossings = [&](std::size_t a, std::size_t b) {
                int c = 0;
                for (std::size_t i = a + 1; i < b; ++i) c += (o.L[i - 1] < 0.0f) != (o.L[i] < 0.0f);
                return c;
            };
            const int c1 = crossings(1000, 11000), c2 = crossings(13000, 23000);
            EXPECT(c1 > 150 && std::abs(c2 * 2 - c1) <= 6, "PITCH -12: a 2a repeticao toca uma oitava abaixo (" + std::to_string(c1) + " / " + std::to_string(c2) + ")");
            // REVERSO: rampa crescente vira decrescente na 2a repeticao
            Pattern rv = allOffP;
            rv[0].on = true;
            rv[0].repeat = 2;
            rv[0].reverse = true;
            std::vector<float> ramp(N);
            for (std::size_t i = 0; i < N; ++i) ramp[i] = static_cast<float>(i % 24000) / 24000.0f;
            const auto orv = runV3(ramp, nullptr, sr, 512, oneBank(rv), p, 120.0, 0.0, true);
            EXPECT(orv.L[13000] > orv.L[22000] + 0.3f, "REVERSO: a 2a repeticao toca o trecho de tras para a frente");
            EXPECT(std::abs(orv.L[5000] - ramp[5000]) < 1e-6f, "REVERSO: a 1a repeticao e o proprio som");
            // sem PITCH/REVERSO = mesmo som da v1.1
            Pattern plain = rv;
            plain[0].reverse = false;
            const auto a = runV3(ramp, nullptr, sr, 512, oneBank(plain), p, 120.0, 0.0, true);
            const auto b = runV2(ramp, sr, 512, plain, p, 120.0, 0.0, true);
            EXPECT(a.L == b, "STUTTER sem PITCH/REVERSO = v1.1 bit a bit");
        }

        // ---- FORMA por passo
        {
            Pattern sh = allOn;
            sh[1].shape = static_cast<int>(Shape::RampDown);
            Params p;
            p.smooth = 0.0f;
            p.rate = 2;
            std::vector<float> dc(N, 0.5f);
            const auto o = runV3(dc, nullptr, sr, 512, oneBank(sh), p, 120.0, 0.0, true);
            EXPECT(std::abs(o.L[12000] - 0.5f) < 1e-3f, "FORMA -1: passo 1 segue o SHAPE geral (Square)");
            EXPECT(o.L[24000 + 2000] > o.L[24000 + 12000] + 0.15f && o.L[24000 + 12000] > o.L[24000 + 22000] + 0.15f, "FORMA Ramp Down so no passo 2");
            EXPECT(stepShape(sh[0], Shape::Bell) == Shape::Bell && stepShape(sh[1], Shape::Bell) == Shape::RampDown, "stepShape");
        }

        // ---- EVOLVE
        {
            Step s;
            s.on = true;
            s.level = 0.8f;
            const Step same = evolvedStep(s, 3, 5, 0.0f);
            EXPECT(same.on == s.on && same.level == s.level, "EVOLVE 0 = passo intacto");
            int changed = 0;
            for (int per = 0; per < 40; ++per)
                for (int i = 0; i < 16; ++i) {
                    const Step a = evolvedStep(s, i, per, 0.6f), b = evolvedStep(s, i, per, 0.6f);
                    EXPECT(a.on == b.on && a.level == b.level, "EVOLVE deterministico");
                    changed += (a.on != s.on || a.level != s.level);
                }
            EXPECT(changed > 40 && changed < 600, "EVOLVE muda alguns passos, nao todos (" + std::to_string(changed) + "/640)");
            EXPECT(evolvePeriod(31.9, 0) == 3 && evolvePeriod(32.0, 0) == 4 && evolvePeriod(-0.5, 2) == -1, "EVOLVE: periodo de 2 compassos");
            Params p;
            p.evolve = 0.8f;
            p.evolveBars = 0;  // 2 compassos
            const auto in = noiseVec(48000 * 20, 9);
            const auto a = runV3(in, nullptr, sr, 512, oneBank(defaultPattern()), p, 128.0, 0.0, true);
            const auto b = runV3(in, nullptr, sr, 37, oneBank(defaultPattern()), p, 128.0, 0.0, true);
            EXPECT(a.L == b.L, "EVOLVE: mesmo som em qualquer tamanho de bloco");
            Params p0;
            const auto c = runV3(in, nullptr, sr, 512, oneBank(defaultPattern()), p0, 128.0, 0.0, true);
            // compassos 0-1 (periodo 0) e periodos seguintes diferem do padrao original em algum lugar
            const std::size_t bar = static_cast<std::size_t>(4.0 * 60.0 / 128.0 * sr);
            bool differs = false;
            for (std::size_t i = 2 * bar; i < 8 * bar; ++i) differs = differs || a.L[i] != c.L[i];
            EXPECT(differs, "EVOLVE muda o padrao com o tempo");
        }

        // ---- CADEIA: um padrao por compasso
        {
            Banks b;
            b.bank = {&allOn, &allOffP, &allOn, &allOffP};
            b.chainOn = true;
            b.chainLen = 3;
            b.chain = {0, 1, 1, 0, 0, 0, 0, 0};  // A B B
            EXPECT(chainBankAt(b, 0.0) == 0 && chainBankAt(b, 4.0) == 1 && chainBankAt(b, 11.9) == 1 && chainBankAt(b, 12.0) == 0 && chainBankAt(b, -1.0) == 1,
                   "chainBankAt");
            std::vector<float> dc(48000 * 8, 0.5f);
            Params p;
            const auto o = runV3(dc, nullptr, sr, 480, b, p, 120.0, 0.0, true);  // 1 compasso = 96000 amostras
            EXPECT(rms(o.L, 1000, 95000) > 0.49 && rms(o.L, 97000, 191000) < 1e-3 && rms(o.L, 289000, 383000) > 0.49, "CADEIA: A, B, B, A ...");
            EXPECT(o.bankAt[10] == 0 && o.bankAt[300] == 1, "CADEIA: padrao tocando informado");
            b.chainOn = false;
            b.selected = 1;
            const auto off = runV3(dc, nullptr, sr, 480, b, p, 120.0, 0.0, true);
            EXPECT(rms(off.L, 1000, 383000) < 1e-3, "CADEIA desligada: toca o padrao selecionado");
        }

        // ---- MIDI: notas C5-D#5 escolhem o padrao; outras reiniciam; C6-F6 nao reiniciam
        {
            Banks b;
            b.bank = {&allOn, &allOffP, &allOn, &allOn};
            std::vector<float> dc(N, 0.5f);
            const auto o = runV3(dc, nullptr, sr, 512, b, Params{}, 120.0, 0.0, true, {MidiEvent{24000, kBankNoteFirst + 1, true}});
            EXPECT(rms(o.L, 1000, 23900) > 0.49 && rms(o.L, 25000, N) < 1e-3, "nota C#5 troca para o padrao B na amostra certa");
            EXPECT(o.bankAt.back() == 1, "padrao escolhido por nota informado");
            Engine e;
            e.prepare(sr);
            std::vector<float> buf(512, 0.5f);
            Params pm;
            pm.trigger = Trigger::Midi;
            MidiEvent ev[2] = {{10, kHoldNoteFirst, true}, {20, kBankNoteFirst, true}};
            e.process(buf.data(), nullptr, 512, b, pm, Transport{true, true, 0.0, true, 120.0}, nullptr, nullptr, ev, 2);
            EXPECT(e.triggerCount() == 0, "notas reservadas nao reiniciam o padrao");
            MidiEvent ev2[1] = {{5, 36, true}};
            e.process(buf.data(), nullptr, 512, b, pm, Transport{true, true, 0.01, true, 120.0}, nullptr, nullptr, ev2, 1);
            EXPECT(e.triggerCount() == 1, "nota C1 (kick) reinicia o padrao no TRIGGER MIDI");
            e.clearBankOverride();
            EXPECT(e.bankOverride() == -1, "escolher outro padrao na interface solta a nota");
        }

        // ---- STUTTER de performance: segurando C6 (1/4) o trecho se repete; soltando, volta o som
        {
            const auto in = noiseVec(N * 2, 31);
            const int press = 10000, release = 70000;
            const auto o = runV3(in, &in, sr, 256, oneBank(allOn), Params{}, 120.0, 0.0, true,
                                 {MidiEvent{press, kHoldNoteFirst, true}, MidiEvent{release, kHoldNoteFirst, false}});
            const int slice = 24000;  // 1/4 a 120 BPM
            double maxd = 0.0, maxFirst = 0.0;
            for (int i = 200; i < slice - 200; ++i) {
                maxd = std::max(maxd, static_cast<double>(std::abs(o.L[static_cast<std::size_t>(press + slice + i)] - o.L[static_cast<std::size_t>(press + i)])));
                maxFirst = std::max(maxFirst, static_cast<double>(std::abs(o.L[static_cast<std::size_t>(press + i)] - in[static_cast<std::size_t>(press + i)])));
            }
            EXPECT(maxFirst < 1e-6, "performance: a 1a passada e o proprio som");
            EXPECT(maxd < 1e-5, "performance: a 2a passada repete a 1a (dif " + std::to_string(maxd) + ")");
            bool back = true;
            for (int i = release + 2000; i < release + 20000; ++i) back = back && o.L[static_cast<std::size_t>(i)] == in[static_cast<std::size_t>(i)];
            EXPECT(back, "performance: soltando a tecla o som volta exatamente ao original");
        }


        // ---- ECHO: RATE sincronizado e FEEDBACK
        {
            Params p;
            p.echoMix = 1.0f;
            p.echoFeedback = 0.5f;
            p.echoRate = 4;  // 1/8 = 12000 amostras a 120 BPM
            std::vector<float> imp(60000, 0.0f);
            imp[1000] = 1.0f;
            const auto o = runV3(imp, nullptr, sr, 512, oneBank(allOn), p, 120.0, 0.0, true);
            EXPECT(std::abs(o.L[13000] - 1.0f) < 1e-3f, "ECHO: 1a repeticao exatamente 1/8 depois");
            double s2 = 0.0, s3 = 0.0;
            for (int i = 24990; i < 25600; ++i) s2 += o.L[static_cast<std::size_t>(i)];
            for (int i = 36990; i < 37800; ++i) s3 += o.L[static_cast<std::size_t>(i)];
            EXPECT(std::abs(s2 - 0.5) < 0.05 && std::abs(s3 - 0.25) < 0.05, "ECHO: cada volta cai pelo FEEDBACK (" + std::to_string(s2) + ", " + std::to_string(s3) + ")");
            double between = 0.0;
            for (int i = 2000; i < 12900; ++i) between = std::max(between, static_cast<double>(std::abs(o.L[static_cast<std::size_t>(i)])));
            EXPECT(between < 1e-6, "ECHO: nada entre as repeticoes");
            Params p0 = p;
            p0.echoFeedback = 0.0f;
            const auto o0 = runV3(imp, nullptr, sr, 512, oneBank(allOn), p0, 120.0, 0.0, true);
            double tail = 0.0;
            for (int i = 14000; i < 60000; ++i) tail = std::max(tail, static_cast<double>(std::abs(o0.L[static_cast<std::size_t>(i)])));
            EXPECT(std::abs(o0.L[13000] - 1.0f) < 1e-3f && tail < 1e-6, "ECHO com FEEDBACK 0: uma repeticao so");
            // rate muda o tempo
            Params p2 = p;
            p2.echoRate = 7;  // 1/4
            const auto o2 = runV3(imp, nullptr, sr, 512, oneBank(allOn), p2, 120.0, 0.0, true);
            EXPECT(std::abs(o2.L[25000] - 1.0f) < 1e-3f, "ECHO RATE 1/4: 24000 amostras");
            // passos fechados ficam com o rastro do eco
            const auto in = noiseVec(N, 41);
            Pattern half = allOn;
            for (int i = 0; i < kMaxSteps; ++i) half[static_cast<std::size_t>(i)].on = i % 2 == 0;
            Params pg;
            pg.echoMix = 0.6f;
            pg.echoRate = 1;  // 1/16: o eco do passo aberto cai no passo fechado
            const auto og = runV3(in, nullptr, sr, 512, oneBank(half), pg, 120.0, 0.0, true);
            Params pn;
            const auto on = runV3(in, nullptr, sr, 512, oneBank(half), pn, 120.0, 0.0, true);
            EXPECT(rms(on.L, 6000 * 5 + 800, 6000 * 6 - 100) < 1e-3 && rms(og.L, 6000 * 5 + 800, 6000 * 6 - 100) > 0.15, "ECHO preenche os passos fechados");
            // FEEDBACK maximo: estavel
            Params pf = p;
            pf.echoFeedback = 1.0f;  // limitado a 0,95
            const auto big = runV3(noiseVec(48000 * 20, 2), nullptr, sr, 512, oneBank(allOn), pf, 174.0, 0.0, true);
            float mx = 0.0f;
            bool fin = true;
            for (float x : big.L) { fin = fin && std::isfinite(x); mx = std::max(mx, std::abs(x)); }
            EXPECT(fin && mx < 30.0f, "ECHO com FEEDBACK no maximo continua estavel (pico " + std::to_string(mx) + ")");
            // MIX 0 = som original
            Params pm = p;
            pm.mix = 0.0f;
            const auto om = runV3(in, nullptr, sr, 512, oneBank(allOn), pm, 120.0, 0.0, true);
            EXPECT(om.L == in, "ECHO com MIX 0 = som original, bit a bit");
        }

        // ---- presets: os 90 da v1.1 ficam neutros nos recursos novos (mesmo som); os 22 da v1.2 usam os recursos
        {
            for (int i = 0; i < kNumFactoryPresets; ++i) {
                const auto& fp = kFactoryPresets[static_cast<std::size_t>(i)];
                bool neutral = fp.band == Band::Full && fp.echoMix == 0.0f && fp.evolve == 0.0f && !fp.chainOn && !fp.hasAlt;
                for (int k = 0; k < kMaxSteps; ++k) {
                    const auto kk = static_cast<std::size_t>(k);
                    neutral = neutral && fp.cutoff[kk] == 1.0f && fp.pan[kk] == 0.0f && fp.pitch[kk] == 0.0f && fp.reverse[kk] == 0 && fp.stepShape[kk] == -1;
                }
                if (i < 90) EXPECT(neutral, std::string("preset da v1.1 sem recurso novo: ") + fp.name);
                else if (i < 112) EXPECT(!neutral, std::string("preset da v1.2 usa um recurso novo: ") + fp.name);
                const Params pp = presetParams(fp);
                EXPECT(pp.echoRate >= 0 && pp.echoRate < kNumEchoRates && pp.evolveBars >= 0 && pp.evolveBars < 4 && fp.chainLen >= 1 && fp.chainLen <= kMaxChain,
                       std::string("preset com valores validos: ") + fp.name);
            }
            // preset com CADEIA: B tem outro desenho e a cadeia alterna
            int idx = -1;
            for (int i = 0; i < kNumFactoryPresets; ++i)
                if (std::string(kFactoryPresets[static_cast<std::size_t>(i)].name) == "Chain A-B Break") idx = i;
            EXPECT(idx >= 0, "preset Chain A-B Break existe");
            if (idx >= 0) {
                const auto& fp = kFactoryPresets[static_cast<std::size_t>(idx)];
                const Pattern a = presetPattern(fp, 0), b = presetPattern(fp, 1);
                bool differ = false;
                for (int k = 0; k < 16; ++k) differ = differ || a[static_cast<std::size_t>(k)].on != b[static_cast<std::size_t>(k)].on;
                EXPECT(differ && fp.chainOn && fp.chainLen == 4 && fp.chain[3] == 1, "CADEIA do preset: A A A B");
            }
        }

        // ---- tudo junto: o mesmo som em qualquer tamanho de bloco, sempre finito
        {
            std::mt19937 rng(77);
            std::uniform_real_distribution<float> u(0.0f, 1.0f);
            for (int trial = 0; trial < 12; ++trial) {
                std::array<Pattern, 4> pats{};
                for (auto& pt : pats)
                    for (auto& s : pt) {
                        s.on = u(rng) < 0.6f;
                        s.level = 0.2f + 0.8f * u(rng);
                        s.gate = 0.1f + 0.9f * u(rng);
                        s.repeat = 1 + static_cast<int>(u(rng) * 7.99f);
                        s.chance = u(rng) < 0.7f ? 1.0f : u(rng);
                        s.cutoff = u(rng) < 0.5f ? 1.0f : u(rng);
                        s.pan = u(rng) < 0.5f ? 0.0f : 2.0f * u(rng) - 1.0f;
                        s.pitch = u(rng) < 0.5f ? 0.0f : -24.0f * u(rng);
                        s.reverse = u(rng) < 0.3f;
                        s.shape = static_cast<int>(u(rng) * 9.0f) - 1;
                    }
                Banks b;
                b.bank = {&pats[0], &pats[1], &pats[2], &pats[3]};
                b.selected = trial % 4;
                b.chainOn = trial % 3 == 0;
                b.chainLen = 1 + trial % kMaxChain;
                for (int i = 0; i < kMaxChain; ++i) b.chain[static_cast<std::size_t>(i)] = (i * 7 + trial) % 4;
                Params p;
                p.mode = static_cast<Mode>(trial % kNumModes);
                p.band = static_cast<Band>((trial / 2) % kNumBands);
                p.rate = trial % kNumRates;
                p.length = 3 + trial * 2;
                p.swing = trial % 2 ? 0.4f : 0.0f;
                p.reso = u(rng);
                p.evolve = trial % 2 ? 0.0f : 0.7f;
                p.evolveBars = trial % 4;
                p.smooth = u(rng) * 0.5f;
                p.trigger = trial % 5 == 4 ? Trigger::Midi : Trigger::Sync;
                p.echoMix = trial % 3 == 1 ? 0.0f : 0.5f * u(rng);
                p.echoFeedback = 0.9f * u(rng);
                p.echoRate = trial % kNumEchoRates;
                std::vector<MidiEvent> ev;
                for (int k = 0; k < 20; ++k) {
                    const int at = 3000 + k * 9000;
                    const int kind = k % 4;
                    const int note = kind == 0 ? kBankNoteFirst + (k % 4) : (kind == 1 ? kHoldNoteFirst + (k % kNumHoldNotes) : 60);
                    ev.push_back(MidiEvent{at, note, true});
                    if (kind == 1) ev.push_back(MidiEvent{at + 7000, note, false});
                }
                std::sort(ev.begin(), ev.end(), [](const MidiEvent& x, const MidiEvent& y) { return x.sample < y.sample; });
                const auto inL = noiseVec(48000 * 4, 100 + static_cast<unsigned>(trial)), inR = noiseVec(48000 * 4, 200 + static_cast<unsigned>(trial));
                const auto a = runV3(inL, &inR, sr, 512, b, p, 126.0, 0.25, true, ev);
                const auto c = runV3(inL, &inR, sr, 1, b, p, 126.0, 0.25, true, ev);
                const auto d = runV3(inL, &inR, sr, 37, b, p, 126.0, 0.25, true, ev);
                double md = 0.0;
                bool fin = true;
                for (std::size_t i = 0; i < a.L.size(); ++i) {
                    md = std::max({md, static_cast<double>(std::abs(a.L[i] - c.L[i])), static_cast<double>(std::abs(a.R[i] - d.R[i]))});
                    fin = fin && std::isfinite(a.L[i]) && std::isfinite(a.R[i]) && std::abs(a.L[i]) < 8.0f;
                }
                EXPECT(md < 1e-5, "v1.2: mesmo som com blocos de 512, 37 e 1 (teste " + std::to_string(trial) + ", dif " + std::to_string(md) + ")");
                EXPECT(fin, "v1.2: saida finita (teste " + std::to_string(trial) + ")");
            }
        }
    }
