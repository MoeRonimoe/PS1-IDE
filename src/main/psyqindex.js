'use strict';
// Extracts functions, macros and types from the PSYQ headers for completion and hover help.
const fs = require('fs');
const fsp = fs.promises;
const path = require('path');

const cache = new Map();

const KEYWORDS = new Set(['if', 'while', 'for', 'switch', 'return', 'sizeof', 'defined', 'else', 'do']);

function stripComments(src) {
  return src.replace(/\/\*[\s\S]*?\*\//g, ' ').replace(/\/\/[^\n]*/g, ' ');
}

/** Comment directly above a line (PSYQ headers rarely have them, ps1lib headers do). */
function parseHeader(text, header) {
  const functions = [];
  const macros = [];
  const types = [];
  const code = stripComments(text).replace(/\\\r?\n/g, ' ');

  // function prototypes: "extern int FntPrint(...);" or "void ResetGraph(int mode);"
  const fnRe = /(?:^|[;}\n])\s*(?:extern\s+)?((?:const\s+|unsigned\s+|signed\s+|struct\s+|static\s+)*[A-Za-z_]\w*(?:\s*\*+\s*|\s+))([A-Za-z_]\w*)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*;/g;
  let m;
  while ((m = fnRe.exec(code))) {
    const name = m[2];
    const ret = m[1].replace(/\s+/g, ' ').trim();
    if (KEYWORDS.has(name) || ret === 'return' || ret === 'typedef' || /^(else|return)\b/.test(ret)) continue;
    const params = m[3].replace(/\s+/g, ' ').trim();
    functions.push({ name, ret, params, header });
  }

  // macros with or without arguments
  const macroRe = /^[ \t]*#[ \t]*define[ \t]+([A-Za-z_]\w*)(\([^)]*\))?[ \t]*(.*)$/gm;
  while ((m = macroRe.exec(code))) {
    const name = m[1];
    if (/^_+[A-Z_]*_H_*$/.test(name)) continue; // include guards
    macros.push({ name, params: m[2] || null, value: (m[3] || '').trim().slice(0, 120), header });
  }

  // typedef struct { ... } NAME;  and  typedef unsigned short u_short;
  // (PSn00bSDK: "typedef struct __attribute__((packed)) _PADTYPE { ... } PADTYPE;")
  const typeRe = /typedef\s+(?:struct|union|enum)?\s*(?:__attribute__\s*\(\([^()]*\)\)\s*)?\w*\s*\{[^{}]*(?:\{[^{}]*(?:\{[^{}]*\}[^{}]*)*\}[^{}]*)*\}\s*([A-Za-z_]\w*)\s*;|typedef\s+[^;{}()]+?\b([A-Za-z_]\w*)\s*;/g;
  while ((m = typeRe.exec(code))) {
    const name = m[1] || m[2];
    if (name) types.push({ name, header });
  }
  // PSn00bSDK declares its GPU primitives through macros: _DEF_PRIM(TILE, ...), _DEF_ALIAS(SPRT, ...)
  const primRe = /^[ \t]*_DEF_(PRIM|ALIAS)\(\s*([A-Za-z_]\w*)/gm;
  while ((m = primRe.exec(code))) {
    types.push({ name: m[2], header });
    if (m[1] === 'PRIM') types.push({ name: m[2] + '_T', header });
  }
  return { functions, macros, types };
}

async function indexPsyq(includeDir) {
  if (cache.has(includeDir)) return cache.get(includeDir);
  const result = { functions: [], macros: [], types: [], includeDir };
  const seen = new Set();
  async function rec(dir, prefix) {
    let entries;
    try {
      entries = await fsp.readdir(dir, { withFileTypes: true });
    } catch {
      return;
    }
    for (const e of entries) {
      const full = path.join(dir, e.name);
      if (e.isDirectory()) await rec(full, prefix + e.name + '/');
      else if (/\.h$/i.test(e.name)) {
        const header = prefix + e.name;
        const r = parseHeader(await fsp.readFile(full, 'latin1'), header);
        for (const kind of ['functions', 'macros', 'types']) {
          for (const item of r[kind]) {
            const key = kind + ':' + item.name;
            if (seen.has(key)) continue;
            seen.add(key);
            result[kind].push(item);
          }
        }
      }
    }
  }
  await rec(includeDir, '');
  cache.set(includeDir, result);
  return result;
}

module.exports = { indexPsyq, parseHeader };
