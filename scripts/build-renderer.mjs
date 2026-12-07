// Bundles the renderer (UI + Monaco editor) into dist/renderer with esbuild.
//   node scripts/build-renderer.mjs [--watch] [--dev]
import * as esbuild from 'esbuild';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const out = path.join(root, 'dist', 'renderer');
const watch = process.argv.includes('--watch');
const dev = watch || process.argv.includes('--dev');
const monaco = path.join(root, 'node_modules', 'monaco-editor', 'esm', 'vs');

fs.mkdirSync(out, { recursive: true });
fs.copyFileSync(path.join(root, 'src', 'renderer', 'index.html'), path.join(out, 'index.html'));

const common = {
  bundle: true,
  minify: !dev,
  sourcemap: dev ? 'inline' : false,
  target: 'chrome130',
  logLevel: 'info',
};

const workers = {
  'editor.worker': path.join(monaco, 'editor', 'editor.worker.js'),
  'json.worker': path.join(monaco, 'language', 'json', 'json.worker.js'),
  'css.worker': path.join(monaco, 'language', 'css', 'css.worker.js'),
  'html.worker': path.join(monaco, 'language', 'html', 'html.worker.js'),
  'ts.worker': path.join(monaco, 'language', 'typescript', 'ts.worker.js'),
};

const builds = [
  {
    ...common,
    entryPoints: { app: path.join(root, 'src', 'renderer', 'app.js') },
    outdir: out,
    format: 'esm',
    loader: { '.ttf': 'file', '.woff': 'file', '.woff2': 'file', '.svg': 'file' },
  },
  {
    ...common,
    entryPoints: workers,
    outdir: out,
    format: 'iife',
  },
];

if (watch) {
  for (const b of builds) {
    const ctx = await esbuild.context(b);
    await ctx.watch();
  }
  console.log('Watching renderer sources …');
} else {
  await Promise.all(builds.map((b) => esbuild.build(b)));
}
