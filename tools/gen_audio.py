#!/usr/bin/env python3
"""Synthesize sound effects and a background-music loop for Dungeon Flicker,
and emit them as embedded byte arrays (src/audio_data.h) so the game is a
single self-contained .exe (no external audio files). Pure standard library."""
import wave, struct, math, os

SR = 22050  # sample rate

def build_pcm(nsamples):
    return [0.0] * nsamples

def mix(pcm, start, samples, gain=1.0):
    """Add samples (list of floats in -1..1) into pcm starting at `start`."""
    for i, s in enumerate(samples):
        idx = start + i
        if 0 <= idx < len(pcm):
            pcm[idx] += s * gain

def tone(freq, dur, vol=0.5, decay=0.0):
    """A sine tone with optional exponential decay; returns list of floats."""
    n = int(dur * SR)
    out = []
    for i in range(n):
        t = i / SR
        env = 1.0 if decay <= 0 else math.exp(-decay * t)
        out.append(vol * env * math.sin(2 * math.pi * freq * t))
    return out

def sweep(f0, f1, dur, vol=0.5):
    """Frequency sweep (whoosh)."""
    n = int(dur * SR)
    out = []
    for i in range(n):
        t = i / SR
        fr = f0 + (f1 - f0) * (i / n)
        ph = 2 * math.pi * (f0 * t + 0.5 * (f1 - f0) * t * t / dur)
        out.append(vol * math.sin(ph) * math.exp(-3.0 * t))
    return out

def noise(dur, vol=0.4, decay=6.0):
    import random
    rng = random.Random(7)
    n = int(dur * SR)
    out = []
    for i in range(n):
        t = i / SR
        out.append(vol * (rng.random() * 2 - 1) * math.exp(-decay * t))
    return out

def arpeggio(notes, dur, vol=0.4, decay=4.0):
    out = []
    seg = int(dur * SR / len(notes))
    for f in notes:
        n = seg
        out += [vol * math.exp(-decay * (i / SR)) * math.sin(2 * math.pi * f * (i / SR))
                for i in range(n)]
    return out

def to_wav(pcm):
    """Normalize to 16-bit PCM and return WAV bytes."""
    peak = max(1e-6, max(abs(s) for s in pcm))
    scale = min(1.0, 0.9 / peak)
    samples = [int(max(-32767, min(32767, s * scale * 32767))) for s in pcm]
    import io
    bio = io.BytesIO()
    w = wave.open(bio, 'wb')
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes(struct.pack('<%dh' % len(samples), *samples))
    w.close()
    return bio.getvalue()

# ---------------- sound effects ----------------
sfx = {}

def sfx_attack():
    p = build_pcm(int(0.20 * SR))
    mix(p, 0, sweep(900, 220, 0.14, 0.6))
    mix(p, int(0.13*SR), noise(0.06, 0.4, 8.0))
    mix(p, int(0.13*SR), tone(180, 0.06, 0.5, 30.0))
    return p

def sfx_hit():
    p = build_pcm(int(0.12 * SR))
    mix(p, 0, tone(140, 0.09, 0.7, 25.0))
    mix(p, 0, noise(0.05, 0.3, 10.0))
    return p

def sfx_coin():
    p = build_pcm(int(0.25 * SR))
    mix(p, 0, tone(1200, 0.05, 0.4, 15.0))
    mix(p, int(0.05*SR), tone(1600, 0.12, 0.4, 8.0))
    return p

def sfx_potion():
    p = build_pcm(int(0.45 * SR))
    notes = [523, 659, 784, 1046]
    mix(p, 0, arpeggio(notes, 0.4, 0.35, 3.5))
    return p

def sfx_stairs():
    p = build_pcm(int(0.6 * SR))
    notes = [880, 1108, 1318, 1760, 2093]
    mix(p, 0, arpeggio(notes, 0.55, 0.3, 3.0))
    return p

def sfx_victory():
    p = build_pcm(int(1.4 * SR))
    # fanfare C-E-G-C' repeated with rhythm
    seq = [262, 330, 392, 523, 523, 392, 330, 262]
    durs = [0.12,0.12,0.12,0.3,0.18,0.12,0.12,0.4]
    pos = 0
    for f, d in zip(seq, durs):
        mix(p, pos, tone(f, d, 0.4, 2.5))
        pos += int(d * SR)
    mix(p, int(0.05*SR), tone(131, 1.2, 0.3, 2.0))  # low root
    return p

def sfx_defeat():
    p = build_pcm(int(1.6 * SR))
    seq = [392, 370, 349, 330, 311, 294]
    durs = [0.2,0.2,0.2,0.25,0.3,0.5]
    pos = 0
    for f, d in zip(seq, durs):
        mix(p, pos, tone(f, d, 0.4, 2.2))
        pos += int(d * SR)
    mix(p, int(0.05*SR), noise(0.4, 0.15, 3.0))
    return p

def sfx_sword():
    p = build_pcm(int(0.18 * SR))
    mix(p, 0, sweep(1500, 300, 0.15, 0.4))
    return p

def sfx_click():
    p = build_pcm(int(0.06 * SR))
    mix(p, 0, tone(800, 0.05, 0.4, 30.0))
    return p

# ---------------- background music (chiptune loop) ----------------
NOTE = {"C":261.63,"D":293.66,"E":329.63,"F":349.23,"G":392.00,"A":440.00,"B":493.88,
        "C4":261.63,"D4":293.66,"E4":329.63,"F4":349.23,"G4":392.00,"A4":440.00,"B4":493.88,
        "C5":523.25,"D5":587.33,"E5":659.25,"F5":698.46,"G5":783.99,"A5":880.00,"B5":987.77}

def music():
    """A calm minor-key dungeon loop (~24s). bass + melody + arp shimmer."""
    spb = 0.45            # seconds per beat
    bass_seq = ["A2","A2","C3","C3","G2","G2","E2","E2"]   # 8 beats * 3 bars
    bass_f = [130.81,130.81,196.0,196.0,98.0,98.0,82.41,82.41]
    mel_seq = [ "A4",None,"C5",None,"E5","A4","G4","E4",
                "C5",None,"E5",None,"G5","E5","C5","A4",
                "G4",None,"B4",None,"D5","B4","G4","E4"]
    melody = [NOTE[x] if x else None for x in mel_seq]
    mel_dur = [0.4]*24
    # shimmer: gentle high arpeggios
    shimmer = [NOTE["C5"],NOTE["E5"],NOTE["A5"],NOTE["E5"]]*6
    total_beats = 24
    dur = total_beats * spb
    p = build_pcm(int(dur * SR))
    # bass
    for b, f in enumerate(bass_f*3):
        start = int(b * spb * SR)
        mix(p, start, tone(f, spb*0.9, 0.30, 1.5), 1.0)
    # melody (bar = 8 beats)
    for m, f in enumerate(melody):
        if f is None: continue
        start = int(m * (spb) * SR)
        mix(p, start, tone(f, mel_dur[m], 0.16, 2.2), 1.0)
    # shimmer
    for s, f in enumerate(shimmer):
        start = int((s * 0.5 + 0.25) * SR)
        mix(p, start, tone(f, 0.25, 0.05, 4.0), 1.0)
    return p

# ---------------- build all ----------------
def build():
    out = {
        "attack":  to_wav(sfx_attack()),
        "hit":     to_wav(sfx_hit()),
        "coin":    to_wav(sfx_coin()),
        "potion":  to_wav(sfx_potion()),
        "stairs":  to_wav(sfx_stairs()),
        "victory": to_wav(sfx_victory()),
        "defeat":  to_wav(sfx_defeat()),
        "sword":   to_wav(sfx_sword()),
        "click":   to_wav(sfx_click()),
        "music":   to_wav(music()),
    }
    return out

def emit_header(out, path):
    lines = []
    lines.append("/* Generated by tools/gen_audio.py - do not edit. */")
    lines.append("#ifndef AUDIO_DATA_H")
    lines.append("#define AUDIO_DATA_H")
    lines.append("#include <windows.h>")
    lines.append("typedef struct { const char *name; const unsigned char *data; DWORD size; } AudioClip;")
    for name, wav in out.items():
        lines.append("static const unsigned char %s_data[] = {" % name)
        # 20 bytes per line
        for i in range(0, len(wav), 20):
            chunk = wav[i:i+20]
            lines.append("  " + ",".join("0x%02x" % b for b in chunk) + ",")
        lines.append("};")
    lines.append("static const AudioClip g_audio[] = {")
    for name in out:
        lines.append("    { \"%s\", %s_data, (DWORD)sizeof(%s_data) }," % (name, name, name))
    lines.append("};")
    lines.append("#define AUDIO_CLIP_COUNT %d" % len(out))
    lines.append("#endif")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")

if __name__ == "__main__":
    audio = build()
    total = sum(len(w) for w in audio.values())
    print("audio clips:", {k: len(v) for k, v in audio.items()})
    print("total audio bytes:", total)
    here = os.path.dirname(os.path.abspath(__file__))
    emit_header(audio, os.path.join(here, "..", "src", "audio_data.h"))
    print("wrote src/audio_data.h")
