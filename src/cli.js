#!/usr/bin/env node
'use strict';
// Command-line front end for the PS1 IDE build system (useful for CI and scripting).
const path = require('path');
const { Settings } = require('./main/settings');
const { Toolchain } = require('./main/toolchain');
const { Builder } = require('./main/builder');
const project = require('./main/project');
const { formatBytes } = require('./main/util');
const i18n = require('./main/i18n');
const { tr, trn, trMark } = i18n;

const RESOURCES = path.join(__dirname, '..', 'resources');

const HELP = trMark(`PS1 IDE - Kommandozeile

  ps1ide status                         Toolchain-Status anzeigen
  ps1ide install <komponente|all>       Komponente herunterladen (gcc, psyq, psn00bsdk,
                                        mkpsxiso, psxavenc, pcsxredux, gdb)
  ps1ide install <komponente> --archive <datei.zip> [--force]
                                        Aus einem selbst besorgten Archiv installieren
  ps1ide set-path <komponente> <pfad>   Eigene Installation verwenden ("-" = zuruecksetzen)
  ps1ide export-offline <ordner>        Alle geladenen Archive + Pruefsummen in einen Ordner sichern
  ps1ide import-offline <ordner>        Toolchain aus so einem Ordner installieren (ohne Internet)
  ps1ide mirrors [url ...]              Eigene Download-Spiegel anzeigen/setzen ("-" = keine)
  ps1ide templates                      Projektvorlagen auflisten
  ps1ide new <ordner> <name> [vorlage] [--sdk psyq|psn00bsdk]
                                        Neues Projekt anlegen (Vorlagen mit beiden SDKs: Standard PSYQ)
  ps1ide build <projekt> [--release] [--no-disc] [--force]
  ps1ide clean <projekt>
  ps1ide update-lib <projekt> [--check]  ps1lib-Kopie im Projekt auf den Stand der IDE bringen
                                        (alte Dateien landen in .ps1lib-backup/)
  ps1ide self-update [--check] [--branch <zweig>]
                                        IDE aus dem GitHub-Repository aktualisieren
`);

async function main(argv) {
  const [cmd, ...args] = argv;
  const flags = new Set(args.filter((a) => a.startsWith('--')));
  const valueOf = (flag) => (args.indexOf(flag) >= 0 ? args[args.indexOf(flag) + 1] || null : null);
  const archive = valueOf('--archive');
  // flags followed by a value: that value is no positional argument
  const valueAt = new Set(['--archive', '--branch', '--sdk'].map((f) => args.indexOf(f) + 1).filter((i) => i > 0));
  const pos = args.filter((a, i) => !a.startsWith('--') && !valueAt.has(i));
  const settings = new Settings();
  // language: PS1IDE_LANG, else the IDE setting, else the system's
  i18n.setLanguage(i18n.resolve(settings.get('language')));
  const toolchain = new Toolchain(settings);

  switch (cmd) {
    case 'status': {
      console.log(tr('Datenordner: {path}', { path: settings.dataDir }) + '\n');
      for (const c of await toolchain.status()) {
        const mark = c.found ? '✓' : c.required ? '✗' : '–';
        console.log(`${mark} ${c.name.padEnd(28)} ${c.found ? `${c.path}  [${c.source}]` : c.error || tr('nicht gefunden')}`);
        if (c.version) console.log(`    ${c.version}`);
      }
      return 0;
    }
    case 'install': {
      const ids = pos[0] === 'all' ? toolchain.components().map((c) => c.id) : pos;
      if (!ids.length) throw new Error(tr('Welche Komponente? (oder "all")'));
      if (archive) {
        const r = await toolchain.installFromArchive(ids[0], path.resolve(archive), { force: flags.has('--force') });
        const params = { id: ids[0], from: r.installedFrom, path: r.path };
        console.log(r.verified
          ? tr('{id}: installiert aus {from} (Prüfsumme bekannt) → {path}', params)
          : tr('{id}: installiert aus {from} (unbekannte Prüfsumme) → {path}', params));
        return 0;
      }
      for (const id of ids) {
        process.stdout.write(`${id}: `);
        let last = '';
        const r = await toolchain.install(id, {
          onProgress: (p) => {
            let line = '';
            if (p.phase === 'download' && p.total) line = tr('Download {percent} %', { percent: Math.floor((p.received / p.total) * 100) });
            else if (p.phase === 'extract') line = tr('Entpacken …');
            if (line && line !== last) {
              last = line;
              process.stdout.write(`\r${id}: ${line}      `);
            }
          },
        });
        console.log('\r' + tr('{id}: installiert → {path}', { id, path: r.path }) + '                ');
      }
      return 0;
    }
    case 'set-path': {
      const [id, p] = pos;
      const r = toolchain.setCustomPath(id, p === '-' ? null : path.resolve(p));
      console.log(r.found ? `${id} → ${r.path}` : `${id}: ${r.error || tr('nicht gefunden')}`);
      return r.found || p === '-' ? 0 : 1;
    }
    case 'export-offline': {
      if (!pos[0]) throw new Error(tr('Aufruf: {usage}', { usage: tr('export-offline <ordner>') }));
      const m = await toolchain.exportOffline(path.resolve(pos[0]));
      for (const c of m.components) console.log(`${c.id.padEnd(10)} ${c.file}  ${formatBytes(c.size)}`);
      console.log(trn('{n} Archiv gesichert in {path}', '{n} Archive gesichert in {path}', m.components.length, { path: path.resolve(pos[0]) }));
      return 0;
    }
    case 'import-offline': {
      if (!pos[0]) throw new Error(tr('Aufruf: {usage}', { usage: tr('import-offline <ordner>') }));
      const results = await toolchain.importOffline(path.resolve(pos[0]));
      for (const r of results) console.log(`${r.ok ? '✓' : '–'} ${r.name.padEnd(12)} ${r.message}`);
      return results.some((r) => r.ok) ? 0 : 1;
    }
    case 'mirrors': {
      if (pos.length) settings.set('downloadMirrors', pos[0] === '-' ? [] : pos);
      const list = toolchain.mirrors();
      console.log(list.length ? list.join('\n') : tr('Keine eigenen Download-Spiegel eingetragen.'));
      return 0;
    }
    case 'templates': {
      for (const t of (await project.listTemplates(RESOURCES)).map((x) => i18n.localize('templates', x.id, x, ['name', 'description']))) {
        console.log(`${t.id.padEnd(20)} ${t.name} [${t.sdks.map((s) => project.SDK_NAMES[s] || s).join(', ')}] - ${t.description}`);
      }
      return 0;
    }
    case 'new': {
      const [parent, name, template] = pos;
      if (!parent || !name) throw new Error(tr('Aufruf: {usage}', { usage: tr('new <ordner> <name> [vorlage] [--sdk psyq|psn00bsdk]') }));
      const p = await project.createProject({ resourcesDir: RESOURCES, parentDir: path.resolve(parent), name, template: template || 'psyq-hello', sdk: valueOf('--sdk') || undefined });
      console.log(tr('Projekt angelegt: {path}', { path: p.dir }));
      return 0;
    }
    case 'update-lib': {
      const dir = path.resolve(pos[0] || '.');
      await project.loadProject(dir);
      const status = await project.libStatus(RESOURCES, dir);
      if (!status.length) {
        console.log(tr('ps1lib ist aktuell.'));
        return 0;
      }
      for (const s of status) console.log(`  ${s.file.padEnd(10)} ${s.state === 'modified' ? tr('im Projekt geändert') : tr('veraltet')}`);
      if (flags.has('--check')) return 0;
      const res = await project.updateLib(RESOURCES, dir);
      console.log(tr('Aktualisiert: {list}', { list: res.updated.join(', ') }));
      if (res.backup) console.log(tr('Alte Dateien gesichert in {path}', { path: res.backup }));
      if (res.added.length) console.log(tr('Ergänzt: {list}', { list: res.added.join(', ') }));
      return 0;
    }
    case 'self-update': {
      const { Updater } = require('./main/updater');
      const updater = new Updater({ appDir: path.join(__dirname, '..'), settings });
      const b = args.indexOf('--branch');
      if (b >= 0 && args[b + 1]) updater.setOptions({ branch: args[b + 1] });
      const res = await updater.check();
      const cur = res.current;
      const short = (sha) => (sha ? sha.slice(0, 7) : tr('unbekannt'));
      const mode = cur.mode === 'git' ? tr('Git-Arbeitskopie') : cur.mode === 'archive' ? tr('Ordner ohne Git') : cur.mode;
      console.log(tr('Installiert: {version} @ {commit} ({mode})', { version: cur.version, commit: short(cur.commit), mode }));
      if (res.upToDate) {
        console.log(tr('Die IDE ist auf dem neuesten Stand.'));
        if (res.reason) console.log(res.reason);
        return 0;
      }
      const latest = tr('Neu: {commit} vom {date}', { commit: short(res.latest.commit), date: res.latest.date });
      console.log(res.behind ? `${latest} (${trn('{n} Änderung', '{n} Änderungen', res.behind)})` : latest);
      for (const c of res.commits.slice(0, 20)) console.log(`  ${short(c.sha)}  ${c.message}`);
      if (res.reason) console.log(`\n${res.reason}`);
      if (flags.has('--check')) return 0;
      if (!res.canInstall) return 1;
      const done = await updater.install({ log: (t) => process.stdout.write(t) });
      console.log(tr('Aktualisiert auf {commit}.', { commit: short(done.commit) }));
      console.log(done.depsChanged
        ? tr('Die npm-Abhängigkeiten haben sich geändert: start.cmd installiert sie beim nächsten Start (oder "npm install").')
        : tr('start.cmd baut die Oberfläche beim nächsten Start neu.'));
      return 0;
    }
    case 'build':
    case 'clean': {
      const p = await project.loadProject(path.resolve(pos[0] || '.'));
      const builder = new Builder({ toolchain, resourcesDir: RESOURCES });
      if (cmd === 'clean') {
        await builder.clean(p);
        console.log(tr('build/ gelöscht.'));
        return 0;
      }
      if (flags.has('--force')) await builder.clean(p);
      const res = await builder.build(p, {
        buildConfig: flags.has('--release') ? 'release' : 'debug',
        disc: !flags.has('--no-disc'),
        log: (t) => process.stdout.write(t),
      });
      if (res.ok && res.stats.exeSize) console.log(`EXE: ${formatBytes(res.stats.exeSize)}`);
      const errors = res.diagnostics.filter((d) => d.severity === 'error').length;
      const warnings = res.diagnostics.filter((d) => d.severity === 'warning').length;
      console.log(`${trn('{n} Fehler', '{n} Fehler', errors)}, ${trn('{n} Warnung', '{n} Warnungen', warnings)}`);
      return res.ok ? 0 : 1;
    }
    default:
      console.log(tr(HELP));
      return cmd ? 1 : 0;
  }
}

main(process.argv.slice(2)).then(
  (code) => process.exit(code),
  (err) => {
    console.error(tr('Fehler: {message}', { message: err.message }));
    process.exit(2);
  },
);
