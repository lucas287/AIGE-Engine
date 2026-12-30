const fs = require("node:fs");
const path = require("node:path");

const CONFIG = "project.aige";
const NAME = /^[^\\s]{1,127}$/;

function readProject(configPath) {
  const absolute = path.resolve(configPath);
  if (path.basename(absolute) !== CONFIG) throw new Error("Selecione o arquivo project.aige do projeto.");
  const root = path.dirname(absolute);
  if (!fs.existsSync(absolute) || !fs.statSync(absolute).isFile()) throw new Error("Arquivo project.aige não encontrado.");
  const source = fs.readFileSync(absolute, "utf8");
  const match = source.match(/^AIGE_PROJECT 1\\s*\\nname "((?:[^"\\\\]|\\\\.)*)"\\s*\\ndefault_scene "((?:[^"\\\\]|\\\\.)*)"\\s*$/);
  if (!match) throw new Error("Projeto AIGE inválido ou em versão não suportada.");
  const name = match[1].replace(/\\\\(["\\\\])/g, "$1");
  const defaultScene = match[2].replace(/\\\\(["\\\\])/g, "$1");
  if (!NAME.test(name) || !defaultScene || path.isAbsolute(defaultScene) || defaultScene.split(/[\\\\/]/).includes("..") || path.extname(defaultScene) !== ".aige") {
    throw new Error("O arquivo do projeto contém configurações inválidas.");
  }
  for (const folder of ["Assets", "Scenes", "Scripts"]) {
    if (!fs.existsSync(path.join(root, folder)) || !fs.statSync(path.join(root, folder)).isDirectory()) {
      throw new Error("Projeto incompleto: pasta " + folder + " não encontrada.");
    }
  }
  return { name, root, configPath: absolute, defaultScene };
}

function createProject({ parentDirectory, name }) {
  if (typeof name !== "string" || !NAME.test(name.trim())) throw new Error("O nome deve ter de 1 a 127 caracteres, sem espaços.");
  if (!parentDirectory || !path.isAbsolute(parentDirectory)) throw new Error("Escolha uma pasta de destino válida.");
  const root = path.join(path.resolve(parentDirectory), name.trim());
  if (fs.existsSync(path.join(root, CONFIG))) throw new Error("Já existe um projeto AIGE nessa pasta.");
  fs.mkdirSync(root, { recursive: true });
  for (const folder of ["Assets", "Scenes", "Scripts"]) fs.mkdirSync(path.join(root, folder), { recursive: true });
  const configPath = path.join(root, CONFIG);
  const escaped = name.trim().replace(/\\/g, "\\\\").replace(/"/g, '\\"');
  fs.writeFileSync(configPath, 'AIGE_PROJECT 1\\nname "' + escaped + '"\\ndefault_scene "Scenes/Main.aige"\\n', { flag: "wx", encoding: "utf8" });
  return readProject(configPath);
}

function createProjectManager({ fsImpl = fs, dialog, storagePath }) {
  const projectsFile = storagePath;
  function list() {
    let entries = [];
    try { entries = JSON.parse(fsImpl.readFileSync(projectsFile, "utf8")); } catch {}
    if (!Array.isArray(entries)) entries = [];
    const valid = [];
    for (const item of entries) {
      try {
        const project = readProject(item);
        if (!valid.some(p => p.configPath === project.configPath)) valid.push(project);
      } catch {}
    }
    return valid.slice(0, 20);
  }
  function remember(project) {
    const entries = [project.configPath, ...list().map(item => item.configPath).filter(item => item !== project.configPath)].slice(0, 20);
    fsImpl.mkdirSync(path.dirname(projectsFile), { recursive: true });
    fsImpl.writeFileSync(projectsFile, JSON.stringify(entries, null, 2), "utf8");
    return project;
  }
  async function openExisting() {
    const result = await dialog.showOpenDialog({ title: "Abrir projeto AIGE", properties: ["openFile"], filters: [{ name: "Projeto AIGE", extensions: ["aige"] }] });
    if (result.canceled || !result.filePaths?.[0]) return { canceled: true };
    return remember(readProject(result.filePaths[0]));
  }
  async function createNew() {
    const folder = await dialog.showOpenDialog({ title: "Escolher pasta para o novo projeto", properties: ["openDirectory", "createDirectory"] });
    if (folder.canceled || !folder.filePaths?.[0]) return { canceled: true };
    return { needsName: true, parentDirectory: folder.filePaths[0] };
  }
  return { list, openExisting, remember, createProject: (args) => remember(createProject(args)) , createNew };
}

module.exports = { createProjectManager, readProject, createProject };
