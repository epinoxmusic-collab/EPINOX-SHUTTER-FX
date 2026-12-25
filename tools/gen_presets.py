#!/usr/bin/env python3
"""Gera include/shutter/Presets.h (presets de fabrica do EPINOX SHUTTER FX). Rodar: python3 tools/gen_presets.py"""
import math, os

RATES = ["1/1","1/2","1/4","1/8","1/16","1/32","1/4T","1/8T","1/16T","1/32T"]
SHAPES = ["Square","RampDown","RampUp","Bell","ExpDecay","Triangle","SoftSquare","Swell"]
MODES = ["Gate","Stutter","Rhythm","Sequencer"]
TRIG = ["Sync","Audio","Midi"]
BANDS = ["Full","Low","Mid","High"]
ECHO_RATES = ["1/32","1/16","1/16D","1/8T","1/8","1/8D","1/4T","1/4","1/4D","1/2"]
EVOLVE_BARS = [2, 4, 8, 16]

def euclid(k, n):
    # distribuicao euclidiana (Bjorklund) de k pulsos em n passos, comecando no 1o passo
    pat = [1 if (i * k) % n < k else 0 for i in range(n)]
    return pat

def P(name, cat, mode="Gate", rate="1/16", shape="Square", amount=100, smooth=12, mix=100, length=16, swing=0,
      trigger="Sync", sens=50, level=None, gate=None, repeat=None, chance=None,
      # v1.2 (os padroes deixam o som da v1.1)
      cutoff=None, pan=None, pitch=None, reverse=None, shapes=None, band="Full", xlow=150, xhigh=2500, reso=30,
      evolve=0, evolvebars=8, echorate="1/8D", echofb=45, echomix=0, chain=None, alt=None):
    L = length
    def fill(v, default):
        if v is None: v = [default] * L
        v = list(v)
        assert len(v) == L, (name, len(v), L)
        # passos alem do comprimento repetem o padrao (aumentar o LENGTH depois repete o desenho)
        return [v[i % L] for i in range(32)]
    lv = fill(level, 1.0); gt = fill(gate, 1.0); rp = fill(repeat, 1); ch = fill(chance, 1.0)
    ct = fill(cutoff, 1.0); pn = fill(pan, 0.0); pt = fill(pitch, 0.0); rv = fill(reverse, 0)
    sh = fill([(-1 if x is None else SHAPES.index(x)) for x in shapes] if shapes else None, -1)
    al = fill(alt, 0.0) if alt is not None else [0.0] * 32
    for x in ct: assert 0 <= x <= 1, name
    for x in pn: assert -1 <= x <= 1, name
    for x in pt: assert -24 <= x <= 0, name
    for x in al: assert 0 <= x <= 1, name
    assert band in BANDS and echorate in ECHO_RATES and evolvebars in EVOLVE_BARS, name
    assert 0 <= echofb <= 95 and 0 <= echomix <= 100 and 0 <= reso <= 100 and 0 <= evolve <= 100, name
    chain = chain or "ABCD"
    assert 1 <= len(chain) <= 8 and all(c in "ABCD" for c in chain), name
    for x in lv: assert 0 <= x <= 1, name
    for x in gt: assert 0.05 <= x <= 1, name
    for x in rp: assert 1 <= x <= 8, name
    for x in ch: assert 0 <= x <= 1, name
    assert sum(1 for x in lv[:L] if x > 0) >= 1, name
    return dict(name=name, cat=cat, mode=mode, rate=RATES.index(rate), shape=shape, amount=amount, smooth=smooth,
                mix=mix, length=L, swing=swing, trigger=trigger, sens=sens, level=lv, gate=gt, repeat=rp, chance=ch,
                cutoff=ct, pan=pn, pitch=pt, reverse=rv, shapes=sh, band=band, xlow=xlow, xhigh=xhigh, reso=reso,
                evolve=evolve, evolvebars=EVOLVE_BARS.index(evolvebars), echorate=ECHO_RATES.index(echorate), echofb=echofb,
                echomix=echomix, chainon=chain != "ABCD" or alt is not None, chain=[ "ABCD".index(c) for c in chain ],
                hasalt=alt is not None, alt=al)

presets = [
    # ---- 10 originais da v0.1 (nao mudar: os testes comparam o som com a v0.1)
    P("Techno Shutter", "Techno", shape="Square", amount=100, smooth=6, level=[1,0,1,0,1,0,1,1,1,0,1,0,1,1,0,1]),
    P("Melodic Gate", "Melodic Techno", shape="Bell", amount=85, smooth=25, level=[1,.6,0,.8,1,0,.7,.5,1,.6,0,.9,1,0,.5,0]),
    P("Rhythmic Flow", "Progressive", rate="1/8", shape="RampDown", amount=80, smooth=15, level=[1,.8,.6,.9,1,.7,.5,.8,1,.8,.6,.9,1,.7,.5,.8]),
    P("Space Cut", "Ambient / Break", rate="1/4", shape="ExpDecay", amount=100, smooth=20, mix=80, level=[1,0,0,0,.8,0,0,0,1,0,0,0,.6,0,0,.4]),
    P("Minimal Pulse", "Minimal", shape="Square", amount=70, smooth=12, level=[1,0,0,1,0,0,1,0,0,1,0,0,1,0,0,0]),
    P("Progressive Motion", "Progressive House", shape="RampUp", amount=75, smooth=18, level=[.5,.7,1,.6,.5,.7,1,.6,.5,.7,1,.6,.6,.8,1,.4]),
    P("Dark Groove", "Dark Techno", shape="ExpDecay", amount=100, smooth=10, level=[1,0,.6,0,0,1,0,.5,1,0,.6,0,0,1,.4,.7]),
    P("Industrial Sequence", "Industrial", shape="Square", amount=100, smooth=3, level=[1,1,0,1,1,0,1,1,0,1,1,0,1,1,0,1]),
    P("Broken Rhythm", "Breaks", shape="RampDown", amount=100, smooth=8, level=[1,0,0,1,0,0,1,0,1,1,0,0,0,1,0,1]),
    P("Deep Stutter", "Stutter / Gate", rate="1/32", shape="Square", amount=90, smooth=5, level=[1,0,1,0,1,0,1,0,1,1,1,1,0,0,1,1]),

    # ---- GATE
    P("Offbeat Chop", "Techno", smooth=5, level=[0,0,1,0,0,0,1,0,0,0,1,0,0,0,1,1]),
    P("Trance Gate 16", "Trance", shape="SoftSquare", smooth=8, level=[1,1,0,1,1,0,1,1,0,1,1,0,1,1,0,1]),
    P("Warehouse Chop", "Techno", rate="1/32", smooth=4, length=32,
      level=[1,0,1,1,0,1,0,1, 1,0,1,0,1,1,0,1, 1,0,1,1,0,1,0,1, 1,1,0,1,0,1,1,0]),
    P("Dub Chord Gate", "Dub Techno", rate="1/8", shape="ExpDecay", smooth=20, mix=85,
      level=[1,0,0,.8,0,0,1,0,0,.7,0,0,1,0,.6,0]),
    P("Swing Gate", "House", smooth=6, swing=60, level=[1,0,1,1,1,0,1,0,1,0,1,1,1,0,1,.7]),
    P("Pluck Machine", "Melodic Techno", shape="ExpDecay", smooth=4, level=[1,.5,.8,.4,1,.6,.7,.3,1,.5,.9,.4,1,.6,.8,.5]),
    P("Long Breath", "Ambient", rate="1/4", shape="Bell", amount=85, smooth=60, mix=70, level=[1,.6,1,.8,1,.5,1,.7,1,.6,1,.8,1,.5,1,.9]),
    P("Half Time Cut", "Breaks", rate="1/8", shape="RampDown", smooth=10, level=[1,0,1,0,0,1,0,0,1,0,1,0,0,1,1,0]),
    P("Polymeter 7", "Polirritmia", smooth=6, length=7, level=[1,0,1,1,0,1,0]),
    P("Polymeter 5", "Polirritmia", shape="Triangle", smooth=10, length=5, level=[1,0,0,1,.7]),
    P("Triplet Gate", "Techno", rate="1/8T", smooth=7, length=12, level=[1,0,1,1,0,1,1,0,1,1,0,.7]),
    P("Sidechain Pump", "House", rate="1/4", shape="RampUp", amount=85, smooth=10, length=4, level=[1,1,1,1]),
    P("Kick Ducker", "Trigger Audio", rate="1/4", shape="RampUp", amount=90, smooth=8, length=1, trigger="Audio", sens=45, level=[1]),
    P("Chance Hats", "Minimal", smooth=4, level=[1,0,1,0,1,0,1,1,1,0,1,0,1,0,1,1],
      chance=[1,1,.6,1,1,1,.6,.5,1,1,.6,1,1,1,.6,.5]),

    # ---- STUTTER
    P("Stutter Roll", "Stutter", mode="Stutter", smooth=5, level=[0,0,0,1,0,0,0,0,0,0,0,1,0,0,1,1], repeat=[4]*16),
    P("Glitch Repeat", "Stutter", mode="Stutter", smooth=5, level=[1,0,0,1,0,1,0,0,1,0,0,1,0,1,1,0],
      repeat=[2,1,1,4,1,8,1,1,3,1,1,6,1,2,4,1], chance=[1,1,1,.7,1,.7,1,1,1,1,1,.7,1,1,.8,1]),
    P("Beat Repeat 1/8", "Stutter", mode="Stutter", rate="1/8", amount=100, level=[0,0,0,1,0,0,1,1], length=8, repeat=[2]*8),
    P("Build Roll", "Build-up", mode="Stutter", rate="1/4", length=16,
      level=[0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1], repeat=[2,2,2,2,2,2,2,2,4,4,4,4,8,8,8,8]),
    P("Vocal Chop Stutter", "Melodic Techno", mode="Stutter", rate="1/8", level=[1,0,0,1,0,1,0,0,1,0,0,1,0,0,1,0], repeat=[3]*16),
    P("Micro Stutter", "Glitch", mode="Stutter", rate="1/32", level=[1,0,.9,0,1,0,.9,1,1,0,.9,0,1,1,.9,0], repeat=[2]*16),
    P("Random Glitch", "Glitch", mode="Stutter", level=[1]*16, repeat=[6,2,4,8,3,6,2,4,6,8,2,4,3,6,8,2], chance=[.35]*16),
    P("Half Bar Repeat", "Stutter", mode="Stutter", rate="1/2", length=8, level=[0,0,0,1,0,0,1,1], repeat=[2]*8),
    P("Drop Fill", "Build-up", mode="Stutter", level=[0]*12+[1,1,1,1], repeat=[1]*12+[4,4,8,8]),
    P("MIDI Stutter", "Trigger MIDI", mode="Stutter", length=4, trigger="Midi", level=[1,0,1,1], repeat=[4,1,6,8]),

    # ---- RHYTHM
    P("Wave Motion", "Rhythm", mode="Rhythm", shape="Bell", amount=90,
      level=[round(0.55 + 0.45 * math.sin(2 * math.pi * i / 16), 2) for i in range(16)]),
    P("Breathing Pad", "Ambient", mode="Rhythm", rate="1/4", shape="Swell", amount=80, smooth=30, length=8, level=[1,.35,1,.35,1,.35,1,.5]),
    P("Accent Groove", "Techno", mode="Rhythm", shape="Square", amount=85, smooth=8, level=[1,.45,.7,.45,1,.45,.75,.5,1,.45,.7,.45,1,.5,.85,.6]),
    P("Rising Tide", "Build-up", mode="Rhythm", rate="1/8", shape="RampUp", length=32, level=[round(0.15 + 0.85 * i / 31, 2) for i in range(32)]),
    P("Falling Leaves", "Breakdown", mode="Rhythm", rate="1/8", shape="RampDown", length=16, level=[round(1.0 - 0.8 * i / 15, 2) for i in range(16)]),
    P("Pulse Wave", "Rhythm", mode="Rhythm", rate="1/8", shape="Triangle", amount=90, level=[1,.2]*8),
    P("Shuffle Flow", "House", mode="Rhythm", shape="Bell", amount=85, swing=55, level=[1,.4,.8,.3,1,.5,.7,.3,1,.4,.8,.3,1,.6,.9,.4]),
    P("Deep Sway", "Deep House", mode="Rhythm", rate="1/2", shape="Bell", amount=60, smooth=25, length=8, level=[1,.5,.8,.4,1,.6,.9,.3]),
    P("Choppy Motion", "Breaks", mode="Rhythm", shape="ExpDecay", amount=100, level=[1,0,.7,0,1,.4,0,.6,1,0,.8,0,0,1,.5,0]),
    P("Polyflow 6", "Polirritmia", mode="Rhythm", shape="Bell", length=6, level=[1,.3,.7,.3,.9,.2]),

    # ---- SEQUENCER
    P("Ratchet Run", "Sequencer", mode="Sequencer", level=[1,0,1,1,0,1,1,1,1,0,1,1,0,1,1,1],
      repeat=[1,1,2,1,1,3,1,4,1,1,2,1,1,3,2,4], gate=[.6]*16),
    P("Staccato Seq", "Sequencer", mode="Sequencer", smooth=4, level=[1,.7,1,.7]*4, gate=[.3]*16),
    P("Machine Gun", "Techno", mode="Sequencer", smooth=3, level=[1,0,0,0,1,0,0,0,1,0,0,0,1,1,1,1], repeat=[1]*12+[4,4,4,4], gate=[.8]*12+[.5]*4),
    P("Bouncing Ball", "Sequencer", mode="Sequencer", rate="1/4", length=8, level=[1,.9,.8,.7,.6,.5,.4,.3], repeat=[1,2,2,3,4,5,6,8], gate=[.5]*8),
    P("Morse Code", "Minimal", mode="Sequencer", smooth=5, level=[1,1,1,0,1,1,0,1,1,1,0,1,0,1,1,0],
      gate=[.2,.8,.2,1,.8,.2,1,.2,.8,.8,1,.2,1,.2,.8,1]),
    P("Techno Ratchet", "Techno", mode="Sequencer", smooth=4, level=[1,0,1,0,1,0,1,1,1,0,1,0,1,0,1,1], repeat=[1,1,1,1,1,1,1,2,1,1,1,1,1,1,2,3], gate=[.7]*16),
    P("Trap Hats Gate", "Trap", mode="Sequencer", rate="1/8", smooth=3, level=[1,1,1,1,1,1,1,1],
      length=8, repeat=[2,2,3,2,2,4,2,6], gate=[.5]*8, chance=[1,1,.8,1,1,.8,1,.7]),
    P("Minimal Clicks", "Minimal", mode="Sequencer", shape="ExpDecay", smooth=2, level=[1,0,.6,0,0,.8,0,.5,1,0,0,.6,0,.8,0,.4], gate=[.15]*16),
    P("Arp Gate", "Melodic Techno", mode="Sequencer", shape="Bell", smooth=10, level=[1,.6,.8,.5,1,.7,.9,.4,1,.6,.8,.5,1,.7,.9,.6], gate=[.7]*16),
    P("Broken Seq", "Breaks", mode="Sequencer", level=[1,0,1,1,0,1,1,0,1,1,0,1,0,1,1,1],
      repeat=[1,1,2,1,1,1,3,1,1,2,1,1,1,4,1,2], gate=[.6,1,.4,.8,1,.5,.6,1,.7,.4,1,.6,1,.5,.8,.4], chance=[1,1,.7,1,1,.8,.6,1,1,.7,1,.8,1,.6,1,.7]),
    P("Triplet Ratchet", "Techno", mode="Sequencer", level=[1,0,0,1,0,0,1,0,1,0,0,1,0,0,1,1], repeat=[3]*16, gate=[.6]*16),
    P("Euclid 5-16", "Polirritmia", mode="Sequencer", smooth=5, level=euclid(5, 16), gate=[.5]*16),
    P("Euclid 7-16", "Polirritmia", mode="Sequencer", smooth=5, level=euclid(7, 16), gate=[.6]*16),
    P("Euclid 3-8 Poly", "Polirritmia", mode="Sequencer", rate="1/8", length=8, level=euclid(3, 8), gate=[.7]*8, repeat=[1,1,1,1,1,1,2,1]),
    P("Long Gate Seq", "Progressive House", mode="Sequencer", rate="1/8", shape="SoftSquare", smooth=10, level=[1,1,0,1,1,0,1,1,0,1,1,0,1,1,1,0], gate=[.9]*16),
    P("Audio Retrigger Seq", "Trigger Audio", mode="Sequencer", length=4, trigger="Audio", sens=45, smooth=4, level=[1,.6,.8,.5], repeat=[1,2,1,3], gate=[.5]*4),
    # ---- TECHNO PACK (v1.1.0): 30 presets de techno - Melodic, Peak Time, Hard, Hypnotic, Minimal, Dub, Industrial, Acid
    # Melodic / Progressive
    P("MT Afterglow Gate", "Techno - Melodic", shape="Bell", amount=85, smooth=22, level=[1,.55,.8,0,1,.6,.85,0,1,.55,.8,0,1,.7,.9,.4]),
    P("MT Arp Breather", "Techno - Melodic", mode="Sequencer", shape="Bell", smooth=12, level=[1,.6,.9,.5,1,.7,.8,.5,1,.6,.9,.5,1,.8,1,.6], gate=[.75,.5,.7,.4]*4),
    P("MT Lead Pulse", "Techno - Melodic", rate="1/8", shape="SoftSquare", amount=80, smooth=14, length=8, level=[1,.7,1,.5,1,.8,.6,.9]),
    P("MT Swell Rider", "Techno - Melodic", mode="Rhythm", rate="1/4", shape="Swell", amount=75, smooth=28, length=8, level=[.4,.7,1,.6,.5,.8,1,.7]),
    P("Prog Triplet Drift", "Techno - Progressive", rate="1/8T", shape="Bell", amount=80, smooth=16, length=12, level=[1,.5,.8,1,.5,.7,1,.5,.8,1,.6,.9]),
    P("Prog Rolling Gate", "Techno - Progressive", shape="RampDown", amount=80, smooth=12, swing=20, level=[1,.6,.8,.6,1,.6,.8,.7,1,.6,.8,.6,1,.7,.9,.8]),
    # Peak Time / Hard
    P("PT Main Room Chop", "Techno - Peak Time", smooth=4, level=[1,0,1,1,0,1,1,0,1,0,1,1,0,1,1,1]),
    P("PT Rave Stab Gate", "Techno - Peak Time", shape="ExpDecay", smooth=3, level=[1,0,0,1,0,0,1,0,1,0,0,1,0,1,0,0]),
    P("PT Offbeat Pressure", "Techno - Peak Time", rate="1/8", smooth=4, length=8, level=[0,1,0,1,0,1,0,1]),
    P("PT Snare Roll Up", "Techno - Peak Time", mode="Stutter", level=[0]*8+[1,1,1,1,1,1,1,1], repeat=[1]*8+[2,2,2,2,4,4,8,8]),
    P("Hard Hammer 32", "Techno - Hard", rate="1/32", smooth=2, length=32,
      level=[1,1,0,1,1,0,1,0, 1,1,0,1,1,1,0,1, 1,1,0,1,1,0,1,0, 1,1,1,1,0,1,1,1]),
    P("Hard Ratchet Assault", "Techno - Hard", mode="Sequencer", smooth=2, level=[1,1,0,1,1,1,0,1,1,1,0,1,1,1,1,1],
      repeat=[1,2,1,1,3,1,1,4,1,2,1,1,3,2,4,8], gate=[.6]*16),
    P("Hard Schranz Gate", "Techno - Hard", smooth=1, level=[1,0,1,0,1,1,1,0,1,0,1,0,1,1,1,1], gate=[.5]*16),
    P("Hard Kick Duck", "Techno - Hard", rate="1/4", shape="RampUp", amount=100, smooth=4, length=1, trigger="Audio", sens=40, level=[1]),
    # Hypnotic / Minimal / Dub
    P("Hyp Loop 7 over 4", "Techno - Hypnotic", smooth=6, length=7, level=[1,0,.7,1,0,.8,0]),
    P("Hyp Tunnel Pulse", "Techno - Hypnotic", mode="Rhythm", shape="Triangle", amount=70, smooth=20, length=12, level=[1,.5,.7,.4,.9,.5,.7,.4,1,.5,.6,.3]),
    P("Hyp Ghost Steps", "Techno - Hypnotic", mode="Sequencer", smooth=5, level=euclid(5, 13) + [0,0,0], gate=[.4]*16,
      chance=[1,.8,.9,.7,1,.8,.9,.7,1,.8,.9,.7,1,1,1,1]),
    P("Hyp Mantra 3-8", "Techno - Hypnotic", mode="Sequencer", rate="1/8", length=8, smooth=6, level=euclid(3, 8), gate=[.8]*8),
    P("Min Tick Gate", "Techno - Minimal", shape="ExpDecay", smooth=2, level=[1,0,0,.6,0,0,.8,0,0,.5,0,0,1,0,.4,0], gate=[.2]*16),
    P("Min Skippy Chance", "Techno - Minimal", smooth=4, level=[1,0,1,.6,1,0,1,.6,1,0,1,.6,1,0,1,.6], chance=[1,1,.55,.7]*4),
    P("Min Click Glitch", "Techno - Minimal", mode="Stutter", rate="1/32", level=[1,0,0,0,0,1,0,0,0,0,1,0,0,0,1,1], repeat=[2,1,1,1,1,3,1,1,1,1,2,1,1,1,4,2]),
    P("Dub Chord Echo Gate", "Techno - Dub", rate="1/8", shape="ExpDecay", amount=90, smooth=24, mix=80, level=[1,0,0,.6,0,0,.8,0,0,.5,0,0,1,0,0,.4]),
    P("Dub Deep Sway", "Techno - Dub", mode="Rhythm", rate="1/4", shape="Bell", amount=60, smooth=35, mix=85, length=8, level=[1,.6,.9,.5,1,.7,.8,.4]),
    P("Dub Chain Pump", "Techno - Dub", rate="1/4", shape="RampUp", amount=70, smooth=16, mix=90, length=4, level=[1,.8,1,.8]),
    # Industrial / Acid
    P("Ind Factory Cut", "Techno - Industrial", smooth=1, length=12, level=[1,1,0,1,0,1,1,0,1,0,1,1]),
    P("Ind Metal Stutter", "Techno - Industrial", mode="Stutter", rate="1/16", level=[1,0,1,0,0,1,0,1,1,0,0,1,0,1,1,1],
      repeat=[3,1,2,1,1,4,1,2,6,1,1,3,1,2,4,8], chance=[1,1,.8,1,1,.8,1,1,.8,1,1,.8,1,1,.8,1]),
    P("Ind Broken Machine", "Techno - Industrial", mode="Sequencer", smooth=2, level=[1,0,1,1,0,0,1,1,0,1,0,1,1,0,1,1],
      repeat=[1,1,2,1,1,1,3,1,1,2,1,1,4,1,2,1], gate=[.3,1,.5,.8,1,1,.4,.6,1,.3,1,.7,.5,1,.4,.9]),
    P("Acid 303 Gate", "Techno - Acid", smooth=5, level=[1,.6,0,1,.7,0,1,1,.6,0,1,.8,0,1,.7,1], gate=[.7,.4,1,.9,.5,1,.6,.9,.4,1,.8,.5,1,.7,.4,.9]),
    P("Acid Squelch Seq", "Techno - Acid", mode="Sequencer", shape="ExpDecay", smooth=4, level=[1,1,0,1,1,0,1,1,1,0,1,1,0,1,1,1],
      repeat=[1,1,1,2,1,1,1,2,1,1,1,2,1,1,3,1], gate=[.5,.8,1,.4,.6,1,.5,.8,.4,1,.6,.5,1,.8,.4,.6]),
    P("Acid Swing Chop", "Techno - Acid", smooth=4, swing=45, level=[1,0,1,1,0,1,1,0,1,1,0,1,1,0,1,1]),

    # ---- v1.2: 22 presets que mostram os recursos novos (multibanda, filtro, pan, tape stop, eco, forma, evolve, cadeia)
    P("Band Hat Chopper", "Multibanda", band="High", xhigh=4500, smooth=3, level=[1,0,1,0,1,0,1,1,1,0,1,0,1,1,1,0]),
    P("Band Low Pump", "Multibanda", rate="1/4", shape="RampUp", band="Low", xlow=130, smooth=8, length=4, level=[1,1,1,1]),
    P("Band Mid Stutter", "Multibanda", mode="Stutter", band="Mid", xlow=250, xhigh=3500, level=[0,0,0,1,0,0,1,0,0,0,0,1,0,1,1,1], repeat=[3]*16),
    P("Band Highs Sequencer", "Multibanda", mode="Sequencer", band="High", xhigh=3000, smooth=3, level=[1,.7,1,.8]*4,
      repeat=[1,2,1,3,1,1,2,1,1,2,1,4,1,1,3,2], gate=[.5,.3,.6,.4]*4),
    P("Acid Filter Steps", "Filtro", smooth=4, reso=75, level=[1,.8,1,.9,1,.8,1,1,1,.8,1,.9,1,.8,1,1],
      cutoff=[.35,.5,.7,.42,.3,.62,.8,.45,.38,.55,.75,.4,.3,.68,.9,.5]),
    P("Filter Sweep Bar", "Filtro", mode="Rhythm", shape="Bell", smooth=40, reso=50, level=[1]*16,
      cutoff=[.25 + .75 * i / 15 for i in range(16)]),
    P("Resonant Stabs", "Filtro", mode="Sequencer", smooth=3, reso=70, level=[1,0,1,0,1,1,0,1,1,0,1,0,1,1,0,1], gate=[.4]*16,
      cutoff=[.35,.35,.6,.6]*4),
    P("Dub Filter Echo", "Filtro", rate="1/8", shape="ExpDecay", smooth=12, reso=40, level=[1,0,0,1,0,0,1,0,0,1,0,0,1,0,1,0],
      cutoff=[.5]*16, echorate="1/8D", echofb=60, echomix=45),
    P("Pan Ping Gate", "Pan", smooth=6, level=[1,0,1,1,0,1,1,0,1,0,1,1,0,1,1,1], pan=[-1,1]*8),
    P("Pan Spiral 12", "Pan", mode="Rhythm", shape="Triangle", smooth=25, length=12, level=[1,.7,.9,.6,1,.8,.9,.6,1,.7,.9,.8],
      pan=[math.sin(2 * math.pi * i / 12) for i in range(12)]),
    P("Wide Ghost Pan", "Pan", mode="Sequencer", smooth=4, level=[1,.6,.8,.5]*4, repeat=[1,2,1,1,3,1,1,2,1,1,2,1,1,3,1,2],
      gate=[.6,.35,.5,.3]*4, pan=[0,-.8,.6,-.4,.9,-.6,.3,-.9,0,.7,-.5,.8,-.3,.6,-.7,.4]),
    P("Tape Stop Fill", "Tape Stop", mode="Stutter", rate="1/4", length=4, level=[0,0,0,1], repeat=[4]*4, pitch=[0,0,0,-24]),
    P("Reverse Roll", "Tape Stop", mode="Stutter", rate="1/8", length=8, level=[0,0,0,1,0,0,1,1], repeat=[2,2,2,2,2,2,3,4],
      reverse=[0,0,0,1,0,0,1,1]),
    P("Pitch Dive Glitch", "Tape Stop", mode="Stutter", level=[1,0,0,1,0,1,0,0,1,0,0,1,0,1,1,0], repeat=[3,1,1,4,1,6,1,1,2,1,1,4,1,3,8,1],
      pitch=[-5,0,0,-12,0,-7,0,0,-3,0,0,-12,0,-5,-19,0], reverse=[0,0,0,0,0,1,0,0,0,0,0,1,0,0,0,0]),
    P("Echo Gate 1/8D", "Eco", smooth=5, level=[1,0,0,1,0,0,1,0,1,0,0,1,0,1,0,0], echorate="1/8D", echofb=55, echomix=50),
    P("Echo Stutter Tail", "Eco", mode="Stutter", level=[0,0,0,1,0,0,0,0,0,0,0,1,0,0,1,1], repeat=[4]*16, echorate="1/16", echofb=70, echomix=40),
    P("Echo Ghost Trails", "Eco", mode="Sequencer", smooth=4, level=[1,0,.7,0,1,0,.6,.5,1,0,.7,0,1,.5,0,.6], gate=[.3]*16,
      echorate="1/4T", echofb=65, echomix=55),
    P("Shape Shifter", "Forma", smooth=3, level=[1,.8,1,.7]*4,
      shapes=["Square","ExpDecay","RampUp","Bell","Square","ExpDecay","Swell","Triangle"]*2),
    P("Evolving Hypnosis", "Evolve", smooth=6, level=[1,0,.8,0,1,0,.7,.6,1,0,.8,0,1,.6,0,.7], evolve=60, evolvebars=4),
    P("Living Sequence", "Evolve", mode="Sequencer", smooth=4, level=[1,.6,.8,.5]*4, repeat=[1,1,2,1]*4, gate=[.6,.4,.7,.5]*4,
      evolve=45, evolvebars=8),
    P("Chain A-B Break", "Cadeia", smooth=5, level=[1,0,1,0,1,0,1,1,1,0,1,0,1,1,0,1], alt=[1,0,0,0,0,0,0,0,1,0,0,0,1,0,1,1],
      chain="AAAB"),
    P("Chain Build 8", "Cadeia", mode="Stutter", rate="1/8", length=8, level=[0,0,0,1,0,0,0,1], alt=[1,1,1,1,1,1,1,1],
      repeat=[2,2,2,2,4,4,8,8], chain="AAABAAAB"),

    # ---- MELODIC PACK (v1.2.1): 30 presets de melodic techno / progressive
    # Arps e leads
    P("MT Arp Glide", "Melodic - Arp", shape="SoftSquare", smooth=10, level=[1,.6,.85,.5]*4, pan=[-.35,.35]*8,
      echorate="1/8D", echofb=40, echomix=25),
    P("MT Arp Shimmer", "Melodic - Arp", mode="Sequencer", shape="Bell", smooth=8, level=[1,.7,.9,.6,1,.8,.9,.6,1,.7,.9,.6,1,.8,1,.7],
      repeat=[1,1,2,1]*4, gate=[.7,.5,.6,.5]*4, cutoff=[.75,.7,.85,.7]*4, reso=35, echorate="1/4T", echofb=45, echomix=30),
    P("MT Lead Breath", "Melodic - Lead", shape="Bell", amount=75, smooth=25, level=[1,.7,.9,.6,1,.8,.9,.5,1,.7,.9,.6,1,.8,1,.7],
      echorate="1/4", echofb=50, echomix=30),
    P("MT Lead Pulse Echo", "Melodic - Lead", rate="1/8", shape="SoftSquare", smooth=12, length=8, level=[1,.6,1,.7,1,.6,.9,.8],
      echorate="1/8D", echofb=55, echomix=35),
    P("MT Pluck Stairs", "Melodic - Arp", shape="ExpDecay", smooth=4, level=[1,.55,.75,.5,.9,.55,.75,.6,1,.55,.75,.5,.9,.6,.8,.7],
      cutoff=[.55,.6,.65,.7,.75,.8,.85,.9,.55,.6,.65,.7,.75,.8,.85,.95], reso=40),
    P("MT Neon Triplets", "Melodic - Arp", rate="1/8T", shape="Bell", smooth=10, length=12, level=[1,.6,.8]*4, pan=[-.5,0,.5]*4,
      echorate="1/8D", echofb=35, echomix=25),
    # Pads e acordes
    P("MT Pad Swell Gate", "Melodic - Pad", mode="Rhythm", rate="1/4", shape="Swell", smooth=40, mix=90, level=[.3,.7,1,.6,.4,.8,1,.5]*2),
    P("MT Chord Ripple", "Melodic - Pad", rate="1/8", shape="Bell", amount=70, smooth=30, level=[1,.6,.8,.5,1,.7,.9,.5,1,.6,.8,.5,1,.7,1,.6],
      pan=[-.4,.4]*8, echorate="1/4D", echofb=45, echomix=30),
    P("MT Wide Pad Pan", "Melodic - Pad", mode="Rhythm", rate="1/8", shape="Triangle", amount=60, smooth=45, level=[1,.8,.9,.7]*4,
      pan=[math.sin(2 * math.pi * i / 16) * .7 for i in range(16)]),
    P("MT Strings Tremolo", "Melodic - Pad", rate="1/16T", shape="Bell", amount=55, smooth=20, length=12, level=[1,.7,.85]*4),
    P("MT Chord Filter Wave", "Melodic - Pad", mode="Rhythm", rate="1/8", shape="Bell", amount=50, smooth=35, level=[1]*16,
      cutoff=[.45 + .5 * (0.5 + 0.5 * math.sin(2 * math.pi * i / 16)) for i in range(16)], reso=30),
    P("MT Air Pad Highs", "Melodic - Pad", rate="1/16", shape="SoftSquare", smooth=10, band="High", xhigh=3500,
      level=[1,.5,.8,.4,1,.6,.8,.4,1,.5,.8,.4,1,.6,.9,.5]),
    # Progressive
    P("Prog Rolling Chords", "Melodic - Progressive", shape="RampDown", amount=80, smooth=12, swing=15,
      level=[1,.6,.8,.7,1,.6,.8,.7,1,.6,.8,.7,1,.7,.9,.8], echorate="1/8D", echofb=30, echomix=20),
    P("Prog Night Pulse", "Melodic - Progressive", rate="1/8", shape="SoftSquare", amount=85, smooth=10, length=8,
      level=[1,.5,.8,.5,1,.6,.8,.4]),
    P("Prog Horizon Swell", "Melodic - Progressive", mode="Rhythm", rate="1/4", shape="Swell", amount=70, smooth=35, level=[.4,.7,1,.5,.5,.8,1,.6]*2,
      echorate="1/2", echofb=40, echomix=25),
    P("Prog Drive Sidechain", "Melodic - Progressive", rate="1/4", shape="RampUp", amount=75, smooth=10, length=4, level=[1]*4, band="Low", xlow=180),
    P("Prog Silk Sequencer", "Melodic - Progressive", mode="Sequencer", smooth=6, level=[1,.6,.8,.5]*4, repeat=[1,2,1,1]*4, gate=[.7,.5,.6,.4]*4,
      evolve=30, evolvebars=8),
    P("Prog Dawn Arp", "Melodic - Progressive", shape="ExpDecay", smooth=5, level=[1,0,.8,.6,1,0,.7,.6,1,0,.8,.6,1,.5,.9,.6],
      echorate="1/16D", echofb=45, echomix=30),
    # Breakdown / emocao
    P("MT Breakdown Echoes", "Melodic - Breakdown", rate="1/4", shape="ExpDecay", amount=90, smooth=20, mix=90,
      level=[1,0,0,.6,0,0,.8,0,1,0,0,.6,0,.5,0,0], echorate="1/4D", echofb=65, echomix=50),
    P("MT Heart Beat Gate", "Melodic - Breakdown", rate="1/8", shape="Bell", amount=80, smooth=25, level=[1,.6,0,0,1,.6,0,0,1,.6,0,0,1,.6,0,.3]),
    P("MT Tension Filter Rise", "Melodic - Breakdown", mode="Rhythm", shape="Bell", amount=40, smooth=40, length=32, level=[1]*32,
      cutoff=[.2 + .8 * i / 31 for i in range(32)], reso=55),
    P("MT Emotional Stutter", "Melodic - Breakdown", mode="Stutter", rate="1/8", level=[0,0,0,1,0,0,0,.8,0,0,0,1,0,0,1,1],
      repeat=[2,2,2,3,2,2,2,2,2,2,2,4,2,2,4,8], echorate="1/8D", echofb=50, echomix=35),
    P("MT Reverse Swell Fill", "Melodic - Breakdown", mode="Stutter", rate="1/4", length=4, level=[0,0,1,1], repeat=[2,2,2,4], reverse=[0,0,1,1],
      echorate="1/4", echofb=45, echomix=30),
    P("MT Drop Tape Stop", "Melodic - Breakdown", mode="Stutter", rate="1/2", length=4, level=[0,0,0,1], repeat=[2,2,2,4], pitch=[0,0,0,-12]),
    # Afterhours / hipnotico melodico
    P("MT Afterhours Mist", "Melodic - Afterhours", rate="1/8", shape="SoftSquare", amount=70, smooth=18, level=[1,.5,.8,.4,1,.6,.7,.4]*2,
      evolve=40, evolvebars=4, echorate="1/8D", echofb=50, echomix=25),
    P("MT Hypnotic Bells", "Melodic - Afterhours", shape="ExpDecay", smooth=4, length=7, level=[1,0,.7,1,0,.8,0],
      pan=[-.6,0,.6,-.3,0,.3,0], echorate="1/16D", echofb=55, echomix=30),
    P("MT Deep Mid Chops", "Melodic - Afterhours", mode="Sequencer", band="Mid", xlow=300, xhigh=4000, smooth=5,
      level=[1,.6,.8,.5]*4, repeat=[1,1,2,1,1,3,1,1]*2, gate=[.5,.4,.6,.3]*4),
    P("MT Shape Morph", "Melodic - Afterhours", smooth=6, level=[1,.7,.9,.6]*4,
      shapes=["Bell","SoftSquare","ExpDecay","Swell","Bell","Triangle","ExpDecay","SoftSquare"]*2),
    P("MT Polymeter Dream", "Melodic - Afterhours", shape="Bell", smooth=15, length=5, level=[1,.6,.9,.5,.8], echorate="1/4T", echofb=40, echomix=25),
    P("MT Starlight Chain", "Melodic - Afterhours", rate="1/8", shape="Bell", smooth=15, level=[1,.6,.8,.5,1,.7,.8,.5,1,.6,.8,.5,1,.7,.9,.6],
      alt=[1,0,0,0,.8,0,0,0,1,0,0,0,.8,0,.6,0], chain="AAAB", echorate="1/8D", echofb=45, echomix=25),
]

assert len(presets) == 142, len(presets)
names = [p["name"] for p in presets]
assert len(set(names)) == len(names), "nomes repetidos"

def f(x):
    s = ("%.3f" % float(x)).rstrip("0").rstrip(".")
    return s + "f" if "." in s else s + ".0f"

out = []
out.append("// EPINOX SHUTTER FX - presets de fabrica. GERADO por tools/gen_presets.py (nao editar a mao). Sem JUCE.")
out.append("// level 0 = passo desligado. Os 10 primeiros sao os da v0.1 (mesmo som).")
out.append("#pragma once\n\n#include <array>\n#include <cstdint>\n\n#include \"Core.h\"\n\nnamespace epinox::shutter::core {\n")
out.append("struct FactoryPreset {\n    const char* name;\n    const char* category;\n    Mode mode;\n    int rate;\n    Shape shape;\n"
           "    float amount, smooth, mix;  // %\n    int length;\n    float swing;  // %\n    Trigger trigger;\n    float sens;  // %\n"
           "    std::array<float, kMaxSteps> level, gate, chance;\n    std::array<std::uint8_t, kMaxSteps> repeat;\n"
           "    // v1.2\n    std::array<float, kMaxSteps> cutoff, pan, pitch;\n    std::array<std::int8_t, kMaxSteps> reverse, stepShape;  // stepShape -1 = SHAPE geral\n"
           "    Band band;\n    float xLow, xHigh, reso, evolve;  // Hz, Hz, %, %\n    int evolveBars, echoRate;\n    float echoFeedback, echoMix;  // %\n"
           "    bool chainOn;\n    int chainLen;\n    std::array<std::int8_t, kMaxChain> chain;\n"
           "    bool hasAlt;  // padroes B e D com outro desenho (niveis em alt)\n    std::array<float, kMaxSteps> alt;\n};\n")
out.append("inline constexpr int kNumFactoryPresets = %d;\n" % len(presets))
out.append("inline constexpr std::array<FactoryPreset, kNumFactoryPresets> kFactoryPresets{{")
for p in presets:
    out.append('    {"%s", "%s", Mode::%s, %d, Shape::%s, %s, %s, %s, %d, %s, Trigger::%s, %s,' % (
        p["name"], p["cat"], p["mode"], p["rate"], p["shape"], f(p["amount"]), f(p["smooth"]), f(p["mix"]), p["length"],
        f(p["swing"]), p["trigger"], f(p["sens"])))
    out.append("     {" + ", ".join(f(x) for x in p["level"]) + "},")
    out.append("     {" + ", ".join(f(x) for x in p["gate"]) + "},")
    out.append("     {" + ", ".join(f(x) for x in p["chance"]) + "},")
    out.append("     {" + ", ".join(str(int(x)) for x in p["repeat"]) + "},")
    out.append("     {" + ", ".join(f(x) for x in p["cutoff"]) + "},")
    out.append("     {" + ", ".join(f(x) for x in p["pan"]) + "},")
    out.append("     {" + ", ".join(f(x) for x in p["pitch"]) + "},")
    out.append("     {" + ", ".join(str(int(x)) for x in p["reverse"]) + "},")
    out.append("     {" + ", ".join(str(int(x)) for x in p["shapes"]) + "},")
    ch = p["chain"] + [0] * (8 - len(p["chain"]))
    out.append("     Band::%s, %s, %s, %s, %s, %d, %d, %s, %s, %s, %d, {%s}, %s," % (
        p["band"], f(p["xlow"]), f(p["xhigh"]), f(p["reso"]), f(p["evolve"]), p["evolvebars"], p["echorate"], f(p["echofb"]),
        f(p["echomix"]), "true" if p["chainon"] else "false", len(p["chain"]), ", ".join(str(x) for x in ch), "true" if p["hasalt"] else "false"))
    out.append("     {" + ", ".join(f(x) for x in p["alt"]) + "}},")
out.append("}};\n")
out.append("""// bank: 0-3 (A-D). Com hasAlt, os padroes B e D usam os niveis de alt (o resto igual).
inline Pattern presetPattern(const FactoryPreset& fp, int bank = 0) noexcept {
    Pattern p{};
    const bool useAlt = fp.hasAlt && (bank % 2) == 1;
    for (int i = 0; i < kMaxSteps; ++i) {
        const auto k = static_cast<std::size_t>(i);
        const float v = useAlt ? fp.alt[k] : fp.level[k];
        p[k].on = v > 0.0f;
        p[k].level = v > 0.0f ? v : 1.0f;
        p[k].gate = fp.gate[k];
        p[k].repeat = fp.repeat[k];
        p[k].chance = fp.chance[k];
        p[k].cutoff = fp.cutoff[k];
        p[k].pan = fp.pan[k];
        p[k].pitch = fp.pitch[k];
        p[k].reverse = fp.reverse[k] != 0;
        p[k].shape = fp.stepShape[k];
    }
    return p;
}

inline Params presetParams(const FactoryPreset& fp) noexcept {
    Params r;
    r.amount = fp.amount / 100.0f;
    r.smooth = fp.smooth / 100.0f;
    r.mix = fp.mix / 100.0f;
    r.rate = fp.rate;
    r.shape = fp.shape;
    r.mode = fp.mode;
    r.length = fp.length;
    r.swing = fp.swing / 100.0f;
    r.trigger = fp.trigger;
    r.sens = fp.sens / 100.0f;
    r.band = fp.band;
    r.xLow = fp.xLow;
    r.xHigh = fp.xHigh;
    r.reso = fp.reso / 100.0f;
    r.evolve = fp.evolve / 100.0f;
    r.evolveBars = fp.evolveBars;
    r.echoRate = fp.echoRate;
    r.echoFeedback = fp.echoFeedback / 100.0f;
    r.echoMix = fp.echoMix / 100.0f;
    return r;
}

}  // namespace epinox::shutter::core
""")
here = os.path.dirname(os.path.abspath(__file__))
open(os.path.join(here, "..", "include", "shutter", "Presets.h"), "w").write("\n".join(out))
from collections import Counter
print("presets:", len(presets), Counter(p["mode"] for p in presets))
