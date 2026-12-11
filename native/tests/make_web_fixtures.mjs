// Gera os arquivos .zest de teste usando o código da própria versão web.
// Uso: node tests/make_web_fixtures.mjs <cópia de ../js com {"type":"module"}>
import { writeFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

const state = await import(pathToFileURL(resolve(process.argv[2], 'state.js')));
const out = (name, data) => writeFileSync(new URL(`fixtures/${name}`, import.meta.url), JSON.stringify(data));

out('web-demo.zest', { project: state.store.project, samples: [] });

// um segundo de projeto com tudo o que precisa de conversão
const p = structuredClone(state.store.project);
p.bpm = 97; p.swing = 0.35; p.masterPitch = -3;
const synth = p.channels[4];
Object.assign(synth, { color: '#123456', vol: 0.55, pan: -0.4 });
Object.assign(synth.params, { wave: 'triangle', cutoff: 1234, res: 7, attack: 0.05 });
p.channels[1].mute = true;
const sampler = state.makeChannel('sampler', 'apito', 5);
sampler.sampleId = 's1'; sampler.insert = 6;
p.channels.push(sampler);
const second = state.makePattern(2);
second.notes[sampler.id] = [{ start: 2, len: 3, key: 67, vel: 0.5, mute: true }, { start: 6, len: 1, key: 60, vel: 1 }];
second.notes['canal-que-nao-existe'] = [{ start: 0, len: 1, key: 60, vel: 1 }];
p.patterns.push(second);
p.clips = [{ id: 'a', pattern: second.id, track: 3, start: 32, len: 16 }, { id: 'b', pattern: 'sumiu', track: 0, start: 0, len: 16 }];
p.mutedTracks = [3];
Object.assign(p.mixer[3], { name: 'Pratos', vol: 0.4, pan: 0.5, mute: true, fx: { low: 6, mid: -3, high: 2 } });
p.mixer[2].slots = [
  { id: 'x', type: 'reverb', on: false, params: { size: 3.5, mix: 0.6 } },
  { id: 'y', type: 'delay', on: true, params: { time: 6, feedback: 0.5, mix: 0.2 } },
  { id: 'z', type: 'plugin-desconhecido', on: true, params: {} },
];

// WAV mono de 16 bits, 8000 amostras a 22050 Hz
const wav = Buffer.alloc(44 + 16000);
wav.write('RIFF', 0); wav.writeUInt32LE(36 + 16000, 4); wav.write('WAVEfmt ', 8);
wav.writeUInt32LE(16, 16); wav.writeUInt16LE(1, 20); wav.writeUInt16LE(1, 22);
wav.writeUInt32LE(22050, 24); wav.writeUInt32LE(44100, 28); wav.writeUInt16LE(2, 32); wav.writeUInt16LE(16, 34);
wav.write('data', 36); wav.writeUInt32LE(16000, 40);
for (let i = 0; i < 8000; i++) wav.writeInt16LE(Math.round(Math.sin(i / 10) * 20000), 44 + i * 2);
out('web-completo.zest', { project: p, samples: [{ id: 's1', name: 'apito.wav', dataUrl: `data:audio/wav;base64,${wav.toString('base64')}` }] });
console.log('ok');
