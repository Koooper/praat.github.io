# praat-wasm

Praat phonetic analysis library compiled to WebAssembly.

`praat-wasm` provides a JavaScript API modeled after Parselmouth, including:

- direct script execution (`run`)
- command-style calls (`call`)
- object wrappers (`Sound`, `Pitch`, `Formant`, `TextGrid`, and more)
- in-memory file I/O (Emscripten FS)
- worker support for off-main-thread processing

## Installation

Use a local tarball from the Node package artifact or run npm pack in wasm after compiling. The example uses the initial development build. The public unscoped npm package points to a different engine.

This is the headless core. PortAudio, eSpeak and Whisper are stubbed. Use trusted scripts and an isolated module with no host filesystem mounts. The WASM trust callback permits save and append requests to the in-memory filesystem. Other trust prompts retain the Praat default. Script version queries identify the native Praat version, independently of the wrapper package number.

```bash
npm install ./koooper-praat-wasm-7.0.402-beta1.tgz
```

## Quick Start (Direct API)

```js
import { createPraatWasm } from '@koooper/praat-wasm'

const praat = await createPraatWasm()

// Run a Praat script.
const result = praat.run('writeInfoLine: 42 + 58')
console.log(result.trim()) // 100

// Create and inspect a sound.
praat.run('Create Sound as pure tone: "tone", 1, 0, 0.5, 44100, 440, 0.2, 0.01, 0.01')
const sound = praat.list()[0]

const pitch = praat.call(sound, 'To Pitch...', 0, 75, 600)
const duration = praat.call(sound, 'Get total duration')

console.log(pitch.type, duration)
```

## Native selection commands

`praat.commandRegistry()` returns a snapshot of the actions registered by this build. The worker client exposes the same data through `await worker.commandRegistry()`. Read it once per build and reuse it when the selection changes.

```js
const { version, actions } = praat.commandRegistry()
const intensity = actions.find(action =>
  action.title === 'To Intensity...' && !action.hidden &&
  action.requirements.length === 1 && action.requirements[0].type === 'Sound')
console.log(version, intensity.fields)
```

Schema version 1 follows native registration order. Each entry has a build-local `id`, `title`, menu `depth`, `callback` name, selection `requirements`, visibility and API flags, and a deprecation year (zero for current commands). An empty callback marks a heading or separator. Match all selected objects to the required classes. A count of zero means one or more. The generic Data class matches any object.

The optional `fields` array describes declared FORM inputs in order, including labels, defaults and options where available. Headings, captions and comments take no argument. Numeric defaults can include parenthesized hints. Selection-dependent dialog updates are skipped. Read the registry to discover commands and use `call` or `run` to execute them. The registry also includes hidden aliases, GUI-only commands and actions that depend on unavailable services. It covers selection actions only.

## Load Audio from ArrayBuffer

```js
import { createPraatWasm } from '@koooper/praat-wasm'

const praat = await createPraatWasm()
const audioBytes = await fetch('/example.wav').then(r => r.arrayBuffer())

const sound = praat.readAudio(audioBytes, '/tmp/example.wav')
const sampleRate = praat.call(sound, 'Get sampling frequency')

console.log(sampleRate)
```

## TextGrid Example

```js
import { createPraatWasm } from '@koooper/praat-wasm'

const praat = await createPraatWasm()

const tg = praat.createTextGrid(0, 1.0, 'words phones', 'phones')
praat.call(tg, 'Insert boundary...', 1, 0.5)
praat.call(tg, 'Set interval text...', 1, 1, 'hello')

praat.select(tg.id)
praat.saveAsText('/tmp/example.TextGrid')

const bytes = praat.getFile('/tmp/example.TextGrid')
const text = new TextDecoder().decode(bytes)
console.log(text)
```

## Worker API

Use the worker client to run Praat operations off the main thread.

```js
import { createPraatWorker } from '@koooper/praat-wasm/worker-client'

// In your app, provide a same-origin URL to worker.mjs.
const worker = await createPraatWorker(new URL('/worker.mjs', window.location.origin))

const value = await worker.run('writeInfoLine: 2 * 21')
console.log(value.trim()) // 42

worker.destroy()
```

Use same-origin URLs for the worker and its WASM file.

## API Surface (High Level)

`createPraatWasm()` returns an instance with:

- `run(scriptText)`
- `call(objectOrCommand, ...args)`
- `list()`, `select(id)`, `removeAll()`, `removeSelected()`
- `readAudio(arrayBuffer, filename?)`
- `readFile(path)`, `writeFile(path, data)`, `getFile(path)`
- `createTextGrid(start, end, tierNames?, pointTierNames?)`
- `saveAsText(path)`, `saveAsBinary(path)`

Wrapped object classes include:

- `Sound`, `Pitch`, `Formant`, `Intensity`, `Harmonicity`
- `Spectrum`, `Spectrogram`, `MFCC`, `TextGrid`
- `PointProcess`, `LPC`, `Matrix`, `Table`

See type declarations in `js/praat-wasm.d.ts` for complete method signatures.

## Build and Test (Repository)

Use a fresh checkout with Emscripten 4.0.23 activated and Node 24. Run native and WASM builds in separate trees to avoid mixing object files. From the repository root:

```bash
node wasm/sync-version.mjs
make -f Makefile.wasm -j4
node wasm/test_smoke.mjs
node wasm/test_wrapper.mjs
node wasm/test_classes.mjs
node wasm/test_registry.mjs
node wasm/test_comprehensive.mjs
# Given a separate, same-revision native build:
node wasm/test-parity.mjs /path/to/praat_barren
```

Browser integration tests:

```bash
node docs/wasm-test/serve-test.mjs
node docs/wasm-test/run-browser-test.mjs
```

## License

GPL-3.0-or-later.
