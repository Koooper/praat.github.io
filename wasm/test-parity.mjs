import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {readFileSync} from 'node:fs'
import create from './dist/praat.mjs'

const native = execFileSync(process.argv[2] || './praat_barren', ['--run', 'wasm/parity.praat'], {encoding:'utf8'}).trim().split(/\s+/)
const p = await create({print:()=>{}})
p.praatInit()
const actual = p.executeScript(readFileSync('wasm/parity.praat', 'utf8')).trim().split(/\s+/)
const version = readFileSync('main/main_Praat.h','utf8').match(/#define\s+PRAAT_VERSION_STR\s+(\S+)/)[1]
assert.equal(actual.length, 6)
assert.equal(native.length, 6)
assert.equal(actual[0], version)
assert.equal(native[0], version)
for (const i of [1,2,3,4]) {
  assert.ok(Math.abs(Number(actual[i])-Number(native[i])) < 1e-6, 'Native mismatch: '+actual+' vs '+native)
}
assert.ok(Math.abs(Number(actual[2])-220)<0.01)
assert.equal(actual[5], 'ə')
assert.equal(actual[5], native[5])
p.executeScript('selectObject: 1\nSave as WAV file: "/tmp/roundtrip.wav"\n')
assert.equal(new TextDecoder().decode(p.FS.readFile('/tmp/roundtrip.wav').slice(0,4)), 'RIFF')
assert.throws(()=>p.executeScript('deleteFile: "/tmp/roundtrip.wav"\n'),/FULL-TRUST/)
console.log('Native:', native.join(' '), '\nWASM:', actual.join(' '))
