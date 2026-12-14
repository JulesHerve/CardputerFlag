// Lets Node import the app's TypeScript: resolves "@/..." and extensionless imports, and
// stands in for the two data modules that need Metro's require().
import fs from "node:fs";
import { registerHooks } from "node:module";
import path from "node:path";
import { pathToFileURL } from "node:url";

export function loadApp(appDir) {
  const app = path.resolve(appDir);
  const src = path.join(app, "src");
  const assets = path.join(app, "assets", "packs");
  const json = (name) => JSON.parse(fs.readFileSync(path.join(assets, name), "utf8"));

  // The app's data/catalog.ts and data/directory.ts load JSON with Metro's require(), which Node
  // can't run, so these two modules are stood in for. Everything else is the app's real code.
  const fullCatalog = json("catalog.json");
  const catalog = {
    ...fullCatalog,
    sections: fullCatalog.sections
      .map((s) => ({ ...s, packs: s.packs.filter((p) => p.available) }))
      .filter((s) => s.packs.length > 0),
  };
  const directory = json("flag-directory.json");
  globalThis.__fh = { catalog, directory };
  const STUBS = {
    "@/data/catalog": `
      export const catalog = globalThis.__fh.catalog;
      export const catalogEntries = catalog.sections.flatMap((s) => s.packs);
      export const catalogEntry = (id) => catalogEntries.find((e) => e.id === id);
      export const packSizes = Object.fromEntries(catalogEntries.map((e) => [e.id, e.regionCount ?? 0]));`,
    "@/data/directory": `export const flagDirectory = globalThis.__fh.directory;`,
  };

  registerHooks({
    resolve(specifier, context, next) {
      if (specifier in STUBS) return { url: `fh-stub:${specifier}`, shortCircuit: true };
      let file = null;
      if (specifier.startsWith("@/")) file = path.join(src, specifier.slice(2));
      else if (specifier.startsWith(".") && context.parentURL?.includes("/flaggapp/src/")) {
        file = path.join(path.dirname(new URL(context.parentURL).pathname.replace(/^\/([A-Za-z]:)/, "$1")), specifier);
        file = decodeURIComponent(file);
      }
      if (file) {
        for (const candidate of [`${file}.ts`, path.join(file, "index.ts"), file]) {
          if (fs.existsSync(candidate) && fs.statSync(candidate).isFile()) {
            return { url: pathToFileURL(candidate).href, format: "module-typescript", shortCircuit: true };
          }
        }
      }
      return next(specifier, context);
    },
    load(url, context, next) {
      if (url.startsWith("fh-stub:")) return { format: "module", source: STUBS[url.slice(8)], shortCircuit: true };
      return next(url, context);
    },
  });

  const load = (name) => import(pathToFileURL(path.join(src, name)).href);
  return { app, src, assets, json, catalog, directory, load };
}
