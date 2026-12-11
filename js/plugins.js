// Plugins de efeito nativos. Cada um devolve { input, output, set(params, bpm), dispose() }.
export const MAX_SLOTS = 10;

const pct = (v) => `${Math.round(v * 100)}%`;
const db = (v) => `${v.toFixed(1)} dB`;
const hz = (v) => (v < 20 ? `${v.toFixed(2)} Hz` : `${v.toFixed(0)} Hz`);
const ms = (v) => `${(v * 1000).toFixed(0)} ms`;
const p = (key, label, min, max, def, format = pct) => ({ key, label, min, max, def, format });
const gainOf = (d) => 10 ** (d / 20);

/** Guarda os nós criados para poder desligar tudo quando o plugin sai da cadeia. */
function kit(ctx) {
  const nodes = [], oscs = [];
  const node = (type, props = {}) => {
    const n = ctx[`create${type}`]();
    for (const [k, v] of Object.entries(props)) {
      if (n[k] instanceof AudioParam) n[k].value = v; else n[k] = v;
    }
    nodes.push(n);
    return n;
  };
  const lfo = (target) => {
    const osc = node('Oscillator'), depth = node('Gain', { gain: 0 });
    osc.connect(depth).connect(target);
    osc.start();
    oscs.push(osc);
    return { osc, depth };
  };
  const dispose = () => {
    oscs.forEach((o) => o.stop());
    nodes.forEach((n) => n.disconnect());
  };
  /** Entrada com caminho seco e molhado. */
  const dryWet = () => {
    const input = node('Gain'), output = node('Gain'), dry = node('Gain'), wet = node('Gain');
    input.connect(dry).connect(output);
    wet.connect(output);
    return { input, output, wet, mix(v) { dry.gain.value = 1 - v * 0.5; wet.gain.value = v; } };
  };
  return { node, lfo, dispose, dryWet };
}

function curve(fn) {
  const c = new Float32Array(2048);
  for (let i = 0; i < c.length; i++) c[i] = fn((i / (c.length - 1)) * 2 - 1);
  return c;
}
function impulse(ctx, seconds) {
  const len = Math.floor(ctx.sampleRate * seconds);
  const buf = ctx.createBuffer(2, len, ctx.sampleRate);
  let seed = 1;
  const random = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  for (let c = 0; c < 2; c++) {
    const d = buf.getChannelData(c);
    for (let i = 0; i < len; i++) d[i] = (random() * 2 - 1) * (1 - i / len) ** 3;
  }
  return buf;
}

export const EFFECTS = {
  reverb: {
    name: 'Zest Reverb',
    params: [p('size', 'Tamanho', 0.2, 6, 2, (v) => `${v.toFixed(1)} s`), p('mix', 'Mix', 0, 1, 0.3)],
    create(ctx) {
      const k = kit(ctx), io = k.dryWet(), conv = k.node('Convolver');
      io.input.connect(conv).connect(io.wet);
      let size = null;
      return { ...io, dispose: k.dispose, set(v) {
        const s = Math.round(v.size * 10) / 10;
        if (s !== size) { size = s; conv.buffer = impulse(ctx, s); }
        io.mix(v.mix);
      } };
    },
  },
  delay: {
    name: 'Zest Delay',
    params: [p('time', 'Tempo', 1, 16, 3, (v) => `${Math.round(v)} passos`), p('feedback', 'Feedback', 0, 0.9, 0.35), p('mix', 'Mix', 0, 1, 0.3)],
    create(ctx) {
      const k = kit(ctx), io = k.dryWet(), line = ctx.createDelay(10), fb = k.node('Gain');
      io.input.connect(line).connect(io.wet);
      line.connect(fb).connect(line);
      return { ...io, dispose() { line.disconnect(); k.dispose(); }, set(v, bpm) {
        line.delayTime.value = Math.min(10, Math.round(v.time) * (60 / bpm / 4));
        fb.gain.value = v.feedback;
        io.mix(v.mix);
      } };
    },
  },
  compressor: {
    name: 'Zest Compressor',
    params: [p('threshold', 'Threshold', -60, 0, -24, db), p('ratio', 'Ratio', 1, 20, 4, (v) => `${v.toFixed(1)}:1`),
      p('attack', 'Ataque', 0.001, 0.2, 0.01, ms), p('release', 'Release', 0.02, 1, 0.2, ms), p('gain', 'Ganho', 0, 24, 0, db)],
    create(ctx) {
      const k = kit(ctx), c = k.node('DynamicsCompressor'), g = k.node('Gain');
      c.connect(g);
      return { input: c, output: g, dispose: k.dispose, set(v) {
        c.threshold.value = v.threshold; c.ratio.value = v.ratio; c.attack.value = v.attack; c.release.value = v.release;
        g.gain.value = gainOf(v.gain);
      } };
    },
  },
  limiter: {
    name: 'Zest Limiter',
    params: [p('gain', 'Ganho', 0, 24, 0, db), p('ceiling', 'Teto', -24, 0, -1, db)],
    create(ctx) {
      const k = kit(ctx), g = k.node('Gain'), c = k.node('DynamicsCompressor', { knee: 0, ratio: 20, attack: 0.001, release: 0.08 });
      g.connect(c);
      return { input: g, output: c, dispose: k.dispose, set(v) { g.gain.value = gainOf(v.gain); c.threshold.value = v.ceiling; } };
    },
  },
  filter: {
    name: 'Zest Filter',
    params: [p('type', 'Tipo', 0, 2, 0, (v) => ['Passa-baixa', 'Passa-banda', 'Passa-alta'][Math.round(v)]),
      p('cutoff', 'Cutoff', 40, 18000, 2000, hz), p('res', 'Ressonância', 0.1, 20, 1, (v) => v.toFixed(1))],
    create(ctx) {
      const k = kit(ctx), f = k.node('BiquadFilter');
      return { input: f, output: f, dispose: k.dispose, set(v) {
        f.type = ['lowpass', 'bandpass', 'highpass'][Math.round(v.type)];
        f.frequency.value = v.cutoff; f.Q.value = v.res;
      } };
    },
  },
  distortion: {
    name: 'Zest Distortion',
    params: [p('drive', 'Drive', 0, 1, 0.4), p('tone', 'Tom', 500, 18000, 8000, hz), p('mix', 'Mix', 0, 1, 1)],
    create(ctx) {
      const k = kit(ctx), io = k.dryWet(), s = k.node('WaveShaper', { oversample: '2x' }), f = k.node('BiquadFilter');
      io.input.connect(s).connect(f).connect(io.wet);
      let drive = null;
      return { ...io, dispose: k.dispose, set(v) {
        if (v.drive !== drive) {
          drive = v.drive;
          const a = drive * 60;
          s.curve = curve((x) => ((1 + a) * x) / (1 + a * Math.abs(x)));
        }
        f.frequency.value = v.tone;
        io.mix(v.mix);
      } };
    },
  },
  bitcrusher: {
    name: 'Zest Crusher',
    params: [p('bits', 'Bits', 1, 12, 4, (v) => `${Math.round(v)} bits`), p('mix', 'Mix', 0, 1, 1)],
    create(ctx) {
      const k = kit(ctx), io = k.dryWet(), s = k.node('WaveShaper');
      io.input.connect(s).connect(io.wet);
      let bits = null;
      return { ...io, dispose: k.dispose, set(v) {
        const b = Math.round(v.bits);
        if (b !== bits) { bits = b; const n = 2 ** (b - 1); s.curve = curve((x) => Math.round(x * n) / n); }
        io.mix(v.mix);
      } };
    },
  },
  chorus: {
    name: 'Zest Chorus',
    params: [p('rate', 'Velocidade', 0.05, 6, 1.2, hz), p('depth', 'Profundidade', 0, 1, 0.5), p('mix', 'Mix', 0, 1, 0.5)],
    create(ctx) {
      const k = kit(ctx), io = k.dryWet(), d = k.node('Delay'), lfo = k.lfo(d.delayTime);
      d.delayTime.value = 0.02;
      io.input.connect(d).connect(io.wet);
      return { ...io, dispose: k.dispose, set(v) { lfo.osc.frequency.value = v.rate; lfo.depth.gain.value = v.depth * 0.008; io.mix(v.mix); } };
    },
  },
  flanger: {
    name: 'Zest Flanger',
    params: [p('rate', 'Velocidade', 0.05, 5, 0.3, hz), p('depth', 'Profundidade', 0, 1, 0.7), p('feedback', 'Feedback', 0, 0.9, 0.5), p('mix', 'Mix', 0, 1, 0.5)],
    create(ctx) {
      const k = kit(ctx), io = k.dryWet(), d = k.node('Delay'), fb = k.node('Gain'), lfo = k.lfo(d.delayTime);
      d.delayTime.value = 0.004;
      io.input.connect(d).connect(io.wet);
      d.connect(fb).connect(d);
      return { ...io, dispose: k.dispose, set(v) {
        lfo.osc.frequency.value = v.rate; lfo.depth.gain.value = v.depth * 0.003; fb.gain.value = v.feedback; io.mix(v.mix);
      } };
    },
  },
  phaser: {
    name: 'Zest Phaser',
    params: [p('rate', 'Velocidade', 0.05, 5, 0.5, hz), p('depth', 'Profundidade', 0, 1, 0.7), p('mix', 'Mix', 0, 1, 0.7)],
    create(ctx) {
      const k = kit(ctx), io = k.dryWet();
      const stages = [350, 700, 1400, 2800].map((frequency) => k.node('BiquadFilter', { type: 'allpass', frequency }));
      const lfos = stages.map((s) => k.lfo(s.frequency));
      stages.reduce((from, to) => from.connect(to), io.input).connect(io.wet);
      return { ...io, dispose: k.dispose, set(v) {
        lfos.forEach((l, i) => { l.osc.frequency.value = v.rate; l.depth.gain.value = v.depth * 250 * 2 ** i; });
        io.mix(v.mix);
      } };
    },
  },
  tremolo: {
    name: 'Zest Tremolo',
    params: [p('rate', 'Velocidade', 0.5, 20, 6, hz), p('depth', 'Profundidade', 0, 1, 0.6)],
    create(ctx) {
      const k = kit(ctx), g = k.node('Gain'), lfo = k.lfo(g.gain);
      return { input: g, output: g, dispose: k.dispose, set(v) {
        lfo.osc.frequency.value = v.rate; g.gain.value = 1 - v.depth / 2; lfo.depth.gain.value = v.depth / 2;
      } };
    },
  },
  autopan: {
    name: 'Zest AutoPan',
    params: [p('rate', 'Velocidade', 0.05, 10, 1, hz), p('depth', 'Largura', 0, 1, 0.8)],
    create(ctx) {
      const k = kit(ctx), pan = k.node('StereoPanner'), lfo = k.lfo(pan.pan);
      return { input: pan, output: pan, dispose: k.dispose, set(v) { lfo.osc.frequency.value = v.rate; lfo.depth.gain.value = v.depth; } };
    },
  },
};

export const defaultsOf = (type) => Object.fromEntries(EFFECTS[type].params.map((x) => [x.key, x.def]));
