// Motor de áudio: mixer, instrumentos, sequenciador com agendamento antecipado e exportação WAV.
import { store, patternLength, songLength } from './state.js';
import { EFFECTS, defaultsOf } from './plugins.js';

const LOOKAHEAD = 0.12;
const TICK_MS = 25;

function noiseBuffer(ctx) {
  const buf = ctx.createBuffer(1, ctx.sampleRate, ctx.sampleRate);
  const d = buf.getChannelData(0);
  for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
  return buf;
}
function driveCurve(amount) {
  const k = amount * 40, c = new Float32Array(1024);
  for (let i = 0; i < c.length; i++) {
    const x = (i / (c.length - 1)) * 2 - 1;
    c[i] = k ? ((1 + k) * x) / (1 + k * Math.abs(x)) : x;
  }
  return c;
}

/** Corda pulsada (Karplus-Strong), calculada uma vez por nota e reaproveitada. */
function pluckBuffer(g, freq, damping) {
  const key = `${freq.toFixed(2)}/${damping.toFixed(2)}`;
  let buf = g.plucks.get(key);
  if (buf) return buf;
  const rate = g.ctx.sampleRate, period = Math.max(2, Math.round(rate / freq));
  buf = g.ctx.createBuffer(1, rate * 2, rate);
  const d = buf.getChannelData(0);
  for (let i = 0; i < period; i++) d[i] = Math.random() * 2 - 1;
  const blend = 0.5 - damping * 0.45;
  for (let i = period; i < d.length; i++) d[i] = 0.996 * ((1 - blend) * d[i - period] + blend * d[i - period + 1]);
  if (g.plucks.size > 64) g.plucks.clear();
  g.plucks.set(key, buf);
  return buf;
}

/** Monta o grafo de áudio em qualquer contexto (tempo real ou offline). */
function buildGraph(ctx) {
  const g = { ctx, channels: new Map(), voices: new Set(), plucks: new Map(), noise: noiseBuffer(ctx), inserts: [] };
  const node = (type, props = {}) => {
    const n = ctx[`create${type}`]();
    for (const [k, v] of Object.entries(props)) {
      if (n[k] instanceof AudioParam) n[k].value = v; else n[k] = v;
    }
    return n;
  };
  g.node = node;

  const limiter = node('DynamicsCompressor', { threshold: -3, knee: 0, ratio: 20, attack: 0.002, release: 0.1 });
  limiter.connect(ctx.destination);
  store.project.mixer.forEach(() => {
    const s = {
      input: node('Gain'),
      low: node('BiquadFilter', { type: 'lowshelf', frequency: 150 }),
      mid: node('BiquadFilter', { type: 'peaking', frequency: 1000, Q: 0.8 }),
      high: node('BiquadFilter', { type: 'highshelf', frequency: 6000 }),
      pan: node('StereoPanner'), gain: node('Gain'),
      analyser: node('Analyser', { fftSize: 512 }),
      plugins: new Map(), chain: null,
    };
    s.low.connect(s.mid).connect(s.high).connect(s.pan).connect(s.gain).connect(s.analyser);
    g.inserts.push(s);
  });
  const master = g.inserts[0];
  master.gain.connect(limiter);
  g.inserts.slice(1).forEach((s) => s.gain.connect(master.input));
  syncGraph(g);
  return g;
}

/** Atualiza a cadeia de plugins de um insert; só reconecta quando ela muda. */
function syncPlugins(g, s, slots, bpm) {
  const active = slots.filter((slot) => slot.on && EFFECTS[slot.type]);
  const chain = active.map((slot) => slot.id).join();
  if (chain !== s.chain) {
    s.chain = chain;
    s.input.disconnect();
    const keep = new Set(active.map((slot) => slot.id));
    for (const [id, fx] of s.plugins) {
      if (keep.has(id)) fx.output.disconnect(fx.next);
      else { fx.dispose(); s.plugins.delete(id); }
    }
    let tail = s.input, owner = null;
    for (const slot of active) {
      let fx = s.plugins.get(slot.id);
      if (!fx) s.plugins.set(slot.id, (fx = EFFECTS[slot.type].create(g.ctx)));
      tail.connect(fx.input);
      if (owner) owner.next = fx.input;
      tail = fx.output;
      owner = fx;
    }
    tail.connect(s.low);
    if (owner) owner.next = s.low;
  }
  for (const slot of active) s.plugins.get(slot.id).set({ ...defaultsOf(slot.type), ...slot.params }, bpm);
}

/** Copia volumes, panorama, efeitos e roteamento do projeto para o grafo. */
function syncGraph(g) {
  const p = store.project;
  p.mixer.forEach((m, i) => {
    const s = g.inserts[i];
    if (!s) return;
    s.gain.gain.value = m.mute ? 0 : m.vol * 1.25;
    s.pan.pan.value = m.pan;
    s.low.gain.value = m.fx.low;
    s.mid.gain.value = m.fx.mid;
    s.high.gain.value = m.fx.high;
    syncPlugins(g, s, m.slots, p.bpm);
  });
  for (const ch of p.channels) {
    let c = g.channels.get(ch.id);
    if (!c) {
      c = { input: g.node('Gain'), pan: g.node('StereoPanner'), target: null };
      c.input.connect(c.pan);
      g.channels.set(ch.id, c);
    }
    c.input.gain.value = ch.mute ? 0 : ch.vol;
    c.pan.pan.value = ch.pan;
    const target = g.inserts[ch.insert] || g.inserts[0];
    if (c.target !== target) {
      c.pan.disconnect();
      c.pan.connect(target.input);
      c.target = target;
    }
  }
}

function track(g, source, start, stop) {
  g.voices.add(source);
  source.onended = () => g.voices.delete(source);
  source.start(start);
  source.stop(stop);
}
function envGain(g, out, t, peak, decay) {
  const a = g.node('Gain');
  a.gain.setValueAtTime(peak, t);
  a.gain.exponentialRampToValueAtTime(0.001, t + decay);
  a.connect(out);
  return a;
}
function noiseHit(g, out, t, type, freq, peak, decay) {
  const src = g.node('BufferSource', { buffer: g.noise });
  const f = g.node('BiquadFilter', { type, frequency: freq });
  src.connect(f).connect(envGain(g, out, t, peak, decay));
  track(g, src, t, t + decay + 0.02);
}
function tone(g, out, t, wave, from, to, sweep, peak, decay) {
  const o = g.node('Oscillator', { type: wave });
  o.frequency.setValueAtTime(from, t);
  o.frequency.exponentialRampToValueAtTime(to, t + sweep);
  o.connect(envGain(g, out, t, peak, decay));
  track(g, o, t, t + decay + 0.02);
}

function playNote(g, ch, t, dur, key, vel) {
  const out = g.channels.get(ch.id)?.input;
  if (!out || ch.mute) return;
  const semis = key - 60 + store.project.masterPitch;
  const r = 2 ** (semis / 12);
  switch (ch.type) {
    case 'kick':
      tone(g, out, t, 'sine', 160 * r, 45 * r, 0.12, vel * 2.4, 0.4);
      break;
    case 'snare':
      tone(g, out, t, 'triangle', 220 * r, 120 * r, 0.1, vel * 1.1, 0.12);
      noiseHit(g, out, t, 'highpass', 1500 * r, vel * 1.1, 0.18);
      break;
    case 'hat':
      noiseHit(g, out, t, 'highpass', Math.min(18000, 7000 * r), vel * 2.2, 0.05);
      break;
    case 'clap':
      [0, 0.012, 0.024].forEach((d, i) => noiseHit(g, out, t + d, 'bandpass', 1300 * r, vel * 2.4, i === 2 ? 0.16 : 0.02));
      break;
    case 'sampler': {
      const sample = store.samples.get(ch.sampleId);
      if (!sample?.buffer) return;
      const src = g.node('BufferSource', { buffer: sample.buffer, playbackRate: r });
      const a = g.node('Gain', { gain: vel });
      src.connect(a).connect(out);
      track(g, src, t, t + sample.buffer.duration / r + 0.01);
      break;
    }
    case 'pluck': {
      const freq = 440 * 2 ** ((key + store.project.masterPitch - 69) / 12);
      const src = g.node('BufferSource', { buffer: pluckBuffer(g, freq, ch.params.damping) });
      const a = g.node('Gain', { gain: vel * 0.6 });
      a.gain.setValueAtTime(vel * 0.6, t + dur);
      a.gain.setTargetAtTime(0, t + dur, Math.max(0.005, ch.params.release / 2));
      src.connect(a).connect(out);
      track(g, src, t, t + Math.min(2, dur + ch.params.release * 3));
      break;
    }
    case 'fm': {
      const freq = 440 * 2 ** ((key + store.project.masterPitch - 69) / 12);
      const { ratio, amount, decay, release } = ch.params;
      const end = t + dur + release + 0.05;
      const carrier = g.node('Oscillator', { frequency: freq });
      const mod = g.node('Oscillator', { frequency: freq * ratio });
      const depth = g.node('Gain', { gain: 0 });
      depth.gain.setValueAtTime(freq * amount, t);
      depth.gain.setTargetAtTime(freq * amount * 0.15, t, Math.max(0.01, decay / 3));
      const amp = g.node('Gain', { gain: 0 });
      amp.gain.setValueAtTime(0, t);
      amp.gain.linearRampToValueAtTime(vel * 0.4, t + 0.005);
      amp.gain.setTargetAtTime(0, t + Math.max(dur, 0.01), Math.max(0.005, release / 4));
      mod.connect(depth).connect(carrier.frequency);
      carrier.connect(amp).connect(out);
      track(g, carrier, t, end);
      track(g, mod, t, end);
      break;
    }
    case 'bass808': {
      const freq = 440 * 2 ** ((key + store.project.masterPitch - 69) / 12);
      const o = g.node('Oscillator', { frequency: freq });
      o.frequency.setValueAtTime(freq * 3, t);
      o.frequency.exponentialRampToValueAtTime(freq, t + 0.04);
      const shaper = g.node('WaveShaper', { curve: driveCurve(ch.params.drive * 0.25) });
      o.connect(envGain(g, shaper, t, vel * 0.8, ch.params.length));
      shaper.connect(out);
      track(g, o, t, t + ch.params.length + 0.02);
      break;
    }
    default: {
      const p = ch.params;
      const freq = 440 * 2 ** ((key + store.project.masterPitch - 69) / 12);
      const attackEnd = t + p.attack;
      const sustain = vel * 0.35 * p.sustain;
      const hold = Math.max(dur, p.attack + 0.005);
      const amp = g.node('Gain', { gain: 0 });
      const filter = g.node('BiquadFilter', { type: 'lowpass', frequency: p.cutoff, Q: p.res });
      amp.gain.setValueAtTime(0, t);
      amp.gain.linearRampToValueAtTime(vel * 0.35, attackEnd);
      amp.gain.setTargetAtTime(sustain, attackEnd, Math.max(0.005, p.decay / 3));
      amp.gain.setTargetAtTime(0, t + hold, Math.max(0.005, p.release / 4));
      filter.connect(amp).connect(out);
      for (const d of [-p.detune, p.detune]) {
        const o = g.node('Oscillator', { type: p.wave, frequency: freq, detune: d });
        o.connect(filter);
        track(g, o, t, t + hold + p.release + 0.05);
      }
    }
  }
}

/** Agenda todas as notas que começam no passo [pos, pos+1). */
function scheduleStep(g, pos, time, stepDur, mode) {
  const p = store.project;
  const swing = Math.floor(pos) % 2 ? p.swing * stepDur * 0.5 : 0;
  const run = (pattern, local) => {
    for (const ch of p.channels) {
      for (const n of pattern.notes[ch.id] || []) {
        if (n.mute || n.start < local || n.start >= local + 1) continue;
        playNote(g, ch, time + (n.start - local) * stepDur + swing, n.len * stepDur, n.key, n.vel);
      }
    }
  };
  if (mode === 'pat') {
    const pat = p.patterns.find((x) => x.id === store.ui.patternId);
    run(pat, pos);
    return;
  }
  for (const clip of p.clips) {
    if (p.mutedTracks.includes(clip.track) || pos < clip.start || pos >= clip.start + clip.len) continue;
    const pat = p.patterns.find((x) => x.id === clip.pattern);
    if (pat) run(pat, (pos - clip.start) % patternLength(pat));
  }
}

const loopLength = (mode) => mode === 'pat'
  ? patternLength(store.project.patterns.find((x) => x.id === store.ui.patternId))
  : songLength();

export const engine = {
  graph: null, playing: false, timer: null,
  pos: 0, nextTime: 0, startPos: 0, queue: [], load: 0,

  /** O navegador só libera áudio após um gesto do usuário. */
  ensure() {
    if (!this.graph) this.graph = buildGraph(new AudioContext({ latencyHint: 'interactive' }));
    if (this.graph.ctx.state === 'suspended') this.graph.ctx.resume();
    return this.graph;
  },
  sync() { if (this.graph) syncGraph(this.graph); },

  play() {
    const g = this.ensure();
    this.sync();
    this.playing = true;
    this.pos = this.startPos % loopLength(store.ui.mode);
    this.nextTime = g.ctx.currentTime + 0.05;
    this.queue = [];
    this.timer = setInterval(() => this.tick(), TICK_MS);
    this.tick();
  },
  tick() {
    const g = this.graph, mode = store.ui.mode;
    const began = performance.now();
    // Se a aba ficou parada, não dispara de uma vez tudo o que ficou para trás.
    if (this.nextTime < g.ctx.currentTime - 0.2) this.nextTime = g.ctx.currentTime;
    while (this.nextTime < g.ctx.currentTime + LOOKAHEAD) {
      const stepDur = 60 / store.project.bpm / 4;
      if (this.pos >= loopLength(mode)) this.pos = 0;
      scheduleStep(g, this.pos, this.nextTime, stepDur, mode);
      if (store.ui.metronome && this.pos % 4 === 0) {
        tone(g, g.ctx.destination, this.nextTime, 'square', this.pos % 16 ? 1000 : 1600, 900, 0.02, 0.15, 0.04);
      }
      this.queue.push({ time: this.nextTime, pos: this.pos, dur: stepDur });
      this.pos++;
      this.nextTime += stepDur;
    }
    this.load = this.load * 0.9 + ((performance.now() - began) / TICK_MS) * 0.1;
  },
  stop() {
    clearInterval(this.timer);
    this.playing = false;
    this.queue = [];
    this.graph?.voices.forEach((v) => { try { v.stop(); } catch { /* já parou */ } });
    this.graph?.voices.clear();
  },
  toggle() { if (this.playing) this.stop(); else this.play(); },
  seek(step) {
    this.startPos = Math.max(0, Math.floor(step));
    if (this.playing) { this.stop(); this.play(); }
  },
  /** Posição audível atual, em passos (fracionária). */
  position() {
    if (!this.playing) return this.startPos;
    const now = this.graph.ctx.currentTime;
    while (this.queue.length > 1 && this.queue[1].time <= now) this.queue.shift();
    const q = this.queue[0];
    return q ? q.pos + Math.min(1, Math.max(0, (now - q.time) / q.dur)) : 0;
  },
  preview(ch, key = 60, vel = 0.8, dur = 0.25) {
    const g = this.ensure();
    this.sync();
    playNote(g, ch, g.ctx.currentTime + 0.005, dur, key, vel);
  },
  level(i) {
    const a = this.graph?.inserts[i]?.analyser;
    if (!a) return 0;
    const d = (this.buf ||= new Float32Array(a.fftSize));
    a.getFloatTimeDomainData(d);
    let peak = 0;
    for (let k = 0; k < d.length; k++) peak = Math.max(peak, Math.abs(d[k]));
    return peak;
  },
  async decode(arrayBuffer) { return this.ensure().ctx.decodeAudioData(arrayBuffer); },

  async renderWav(mode) {
    const rate = 44100, stepDur = 60 / store.project.bpm / 4, length = loopLength(mode);
    const ctx = new OfflineAudioContext(2, Math.ceil((length * stepDur + 2) * rate), rate);
    const g = buildGraph(ctx);
    for (let pos = 0; pos < length; pos++) scheduleStep(g, pos, pos * stepDur, stepDur, mode);
    return encodeWav(await ctx.startRendering());
  },
};

function encodeWav(buf) {
  const ch = buf.numberOfChannels, len = buf.length * ch * 2;
  const view = new DataView(new ArrayBuffer(44 + len));
  const str = (o, s) => [...s].forEach((c, i) => view.setUint8(o + i, c.charCodeAt(0)));
  str(0, 'RIFF'); view.setUint32(4, 36 + len, true); str(8, 'WAVEfmt ');
  view.setUint32(16, 16, true); view.setUint16(20, 1, true); view.setUint16(22, ch, true);
  view.setUint32(24, buf.sampleRate, true); view.setUint32(28, buf.sampleRate * ch * 2, true);
  view.setUint16(32, ch * 2, true); view.setUint16(34, 16, true);
  str(36, 'data'); view.setUint32(40, len, true);
  const data = Array.from({ length: ch }, (_, c) => buf.getChannelData(c));
  let o = 44;
  for (let i = 0; i < buf.length; i++) {
    for (let c = 0; c < ch; c++, o += 2) {
      const v = Math.max(-1, Math.min(1, data[c][i]));
      view.setInt16(o, v < 0 ? v * 0x8000 : v * 0x7fff, true);
    }
  }
  return new Blob([view], { type: 'audio/wav' });
}
