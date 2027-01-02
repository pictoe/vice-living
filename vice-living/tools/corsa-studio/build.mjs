import { build } from 'esbuild'
import { readFile, writeFile, mkdir } from 'node:fs/promises'
import { resolve } from 'node:path'
const input = process.argv[2] || '../room-viewer/rooms/pieces.js'
const read = (file) => readFile(file, 'utf8')
// Parse the data assignment without evaluating the viewer's JavaScript.
const source = await read(input).catch(() => {
  throw new Error('Provide rooms/pieces.js from RoomViewer.zip. See README.md.')
})
const catalog = JSON.parse(
  source
    .trim()
    .replace(/^window\.ROOM_PIECES\s*=\s*/, '')
    .replace(/;$/, ''),
)
if (typeof catalog !== 'string' || !catalog.trim()) throw Error('Empty Room Viewer catalog')
for (const row of catalog.trim().split(/\r?\n/)) {
  const [id, dept, kind, title, price, bounds] = row.split('|')
  const box = bounds?.split(',').map(Number)
  if (
    !id ||
    !dept ||
    !kind ||
    !title ||
    !Number.isFinite(+price) ||
    box?.length !== 6 ||
    !box.every(Number.isFinite)
  )
    throw Error('Invalid catalog entry: ' + id)
}
const result = await build({
  entryPoints: ['src/editor.js'],
  bundle: true,
  minify: true,
  write: false,
  loader: { '.txt': 'text' },
  plugins: [
    {
      name: 'room-catalog',
      setup(api) {
        api.onResolve({ filter: /^room-catalog$/ }, () => ({ path: resolve(input), namespace: 'catalog' }))
        api.onLoad({ filter: /.*/, namespace: 'catalog' }, () => ({ contents: catalog, loader: 'text' }))
      },
    },
  ],
})
const js = result.outputFiles[0].text.replace(/<\/script/gi, '<\\/script')
const css = await read('src/style.css')
const license = await read('node_modules/three/LICENSE')
const page = (await read('src/index.html'))
  .replace('<!-- STYLES -->', () => '<style>' + css + '</style>')
  .replace('<!-- SCRIPT -->', () => '<script>' + js + '</script>')
await mkdir('build', { recursive: true })
await writeFile('build/index.html', page + '\n<!-- Three.js\n' + license + '\n-->\n')
console.log('Built build/index.html with ' + catalog.trim().split('\n').length + ' catalog entries')
