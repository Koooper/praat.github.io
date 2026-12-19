import assert from 'node:assert/strict'
import { createPraatWasm } from './js/praat-wasm.mjs'

const praat = await createPraatWasm()
const {version, actions} = praat.commandRegistry()
assert.equal(version, 1)
assert(actions.length > 1000)
assert.deepEqual(praat.list(), [])
for (const [i, action] of actions.entries()) {
  assert.equal(action.id, i + 1)
  assert(Number.isInteger(action.depth) && action.depth >= 0)
  assert(action.requirements.length && action.requirements.length <= 4)
  for (const {type, count} of action.requirements) {
    assert(type && Number.isInteger(count) && count >= 0)
  }
  for (const field of action.fields || []) {
    assert.equal(typeof field.label, 'string')
    if (field.type === 'boolean') assert.equal(typeof field.default, 'boolean')
    if (field.type === 'stringarray') assert(Array.isArray(field.default))
    if (field.options) assert(field.options.every(option => typeof option === 'string'))
  }
}
const sound = title => actions.find(a => a.title === title && a.requirements.length === 1 && a.requirements[0].type === 'Sound')
assert(actions.some(a => !a.callback && a.title))
assert(actions.some(a => a.deprecated > 0 && a.hidden))
assert(actions.some(a => a.noApi))
assert(actions.some(a => a.requirements.length === 2 &&
  a.requirements.some(r => r.type === 'Sound') && a.requirements.some(r => r.type === 'TextGrid')))
assert.equal(sound('Get total duration').requirements[0].count, 1)
assert.equal(sound('Reverse').fields, undefined)
const intensity = sound('To Intensity...')
assert.equal(intensity.requirements[0].count, 0)
assert.deepEqual(intensity.fields.map(f => f.type), ['positive','real','boolean'])
assert.match(intensity.fields[1].default, /auto/)
assert.equal(intensity.fields[2].default, true)
const interpolation = sound('Get value at time...').fields.find(f => f.type === 'choice')
assert(interpolation.options.includes(interpolation.default))
assert(interpolation.options.includes('linear'))

// Reading metadata must leave objects, selection and later script calls intact.
praat.run('Create Sound as pure tone: "tone", 1, 0, 0.5, 44100, 440, 0.2, 0.01, 0.01')
const selected = praat.list()[0].id
assert.deepEqual(praat.commandRegistry().actions, actions)
assert.deepEqual(praat.list().map(obj => obj.id), [selected])
assert.equal(praat.call('Get total duration'), 0.5)
assert.equal(praat.call(intensity.title, 100, 0, true).type, 'Intensity')
console.log('PASS native command registry, ' + actions.length + ' entries, ' +
  actions.filter(action => action.fields).length + ' forms')
