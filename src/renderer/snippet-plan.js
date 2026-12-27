// Where the pieces of a snippet go in a source file: missing #includes, the globals (also those of
// the snippets it builds on, see "requires") and the one-time setup. Plain text logic without
// Monaco, so test/snippet-plan.test.js can check it in Node.

export function expandPlaceholders(text) {
  // ${1:default} -> default, $0 / ${1} -> ''
  let prev;
  do {
    prev = text;
    text = text.replace(/\$\{\d+:([^{}]*)\}/g, '$1');
  } while (text !== prev);
  return text.replace(/\$\{\d+\}|\$\d+/g, '');
}

/** The snippet and the ones it builds on, base first. */
export function snippetChain(snippet, all) {
  const chain = [];
  for (let c = snippet; c && !chain.includes(c); c = c.requires ? (all || []).find((x) => x.id === c.requires) : null) chain.unshift(c);
  return chain;
}

/** ps1lib modules of the snippet and of the ones it builds on. */
export function chainModules(snippet, all) {
  return [...new Set(snippetChain(snippet, all).flatMap((c) => c.modules || []))];
}

// last line (0-based) of a globals block that starts at line `first`
function blockEnd(lines, first, block) {
  if (block.every((l, i) => lines[first + i] === l)) return first + block.length - 1;
  // edited by the user: look for a distinctive line near the end of the block
  for (let j = block.length - 1; j > 0; j--) {
    const l = block[j].trim();
    if (l.length < 12 || block.filter((b) => b.trim() === l).length > 1) continue;
    for (let i = first + 1; i < lines.length; i++) {
      if (lines[i].trim() === l) return Math.min(i + block.length - 1 - j, lines.length - 1);
    }
  }
  // not found: everything up to main() counts as globals
  for (let i = first + 1; i < lines.length; i++) if (/^\s*(int|void)\s+main\s*\(/.test(lines[i])) return i - 1;
  return first;
}

/**
 * Plan the insertion of `snippet` into the file text.
 * Returns { inserts: [{ after, text }], setup, added }: `after` = number of lines the text goes
 * after (0 = top of the file), `setup` = one-time setup code (also of added base snippets),
 * `added` = ids of base snippets whose globals were missing and are inserted as well.
 */
export function planSnippet(text, snippet, all, headers) {
  const lines = text.split('\n');
  let lastInclude = 0;
  lines.forEach((l, i) => {
    if (/^\s*#\s*include\b/.test(l)) lastInclude = i + 1;
  });
  const at = new Map();
  const put = (after, t) => {
    if (!at.has(after)) at.set(after, []);
    at.get(after).push(t);
  };
  const chain = snippetChain(snippet, all);
  const includes = [];
  for (const m of chainModules(snippet, all)) {
    const hdr = headers && headers[m];
    if (hdr && !text.includes(hdr)) includes.push(`#include "${hdr}"`);
  }
  if (includes.length) put(lastInclude, includes.join('\n'));
  // each block of globals goes after the globals it builds on, so the file compiles top to bottom
  let after = lastInclude;
  const added = [];
  const setups = [];
  for (const c of chain) {
    const own = c === snippet;
    let present = false;
    if (c.globals) {
      const block = expandPlaceholders(c.globals).split('\n');
      const first = lines.findIndex((l) => l.includes(block[0]));
      if (first >= 0) {
        after = Math.max(after, blockEnd(lines, first, block) + 1);
        present = true;
      } else {
        put(after, '\n' + block.join('\n'));
      }
    }
    if (own) {
      if (c.setup && snippet.context !== 'file') setups.push(expandPlaceholders(c.setup));
    } else if (c.globals && !present) {
      // a base snippet that is not in the file yet: its globals and setup come along
      added.push(c.id);
      if (c.setup) setups.push(expandPlaceholders(c.setup));
    }
  }
  const inserts = [...at.entries()].sort((a, b) => a[0] - b[0]).map(([a, t]) => ({ after: a, text: t.join('\n') + '\n' }));
  return { inserts, setup: setups.length ? setups.join('\n') : null, added };
}
