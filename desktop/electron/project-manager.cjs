const fs = require("node:fs");
const path = require("node:path");

const CONFIG = "project.aige";
function validProjectName(name) {
  if (typeof name !== "string" || name.length < 1 || name.length > 127 ||
      /[<>:"\/\\|?*\x00-\x1f]/.test(name) || /[. ]$/.test(name)) return false;
  const deviceName = name.split(".")[0].toUpperCase();
  return !/^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$/.test(deviceName);
}

function readProject(configPath) {
  const absolute = path.resolve(configPath);
  if (path.basename(absolute) !== CONFIG) throw new Error("Selecione o arquivo project.aige do projeto.");
  const root = path.dirname(absolute);
  if (!fs.existsSync(absolute) || !fs.statSync(absolute).isFile()) throw new Error("Arquivo project.aige não encontrado.");
  const lines = fs.readFileSync(absolute, "utf8").trimEnd().split(/\r?\n/);
  if (lines.length !== 3 || lines[0] !== "AIGE_PROJECT 1") throw new Error("Projeto AIGE inválido ou em versão não suportada.");
  const nameMatch = lines[1].match(/^name "((?:\\.|[^"])*)"$/);
  const sceneMatch = lines[2].match(/^default_scene "((?:\\.|[^"])*)"$/);
  if (!nameMatch || !sceneMatch) throw new Error("Projeto AIGE inválido ou em versão não suportada.");
  const unescape = value => value.replace(/\\(["\\])/g, "$1");
  const name = unescape(nameMatch[1]);
  const defaultScene = unescape(sceneMatch[1]);
  if (!validProjectName(name) || !defaultScene || path.isAbsolute(defaultScene) ||
      defaultScene.split(/[\\/]/).includes("..") || path.extname(defaultScene) !== ".aige") {
    throw new Error("O arquivo do projeto contém configurações inválidas.");
  }
  for (const folder of ["Assets", "Scenes", "Scripts"]) {
    const candidate = path.join(root, folder);
    if (!fs.existsSync(candidate) || !fs.statSync(candidate).isDirectory()) {
      throw new Error("Projeto incompleto: pasta " + folder + " não encontrada.");
    }
  }
  return { name, root, workspaceRoot: path.dirname(root), configPath: absolute, defaultScene };
}

function createProject({ parentDirectory, name }) {
  const projectName = typeof name === "string" ? name.trim() : "";
  if (!validProjectName(projectName)) throw new Error("Nome inválido. Evite caracteres especiais, nomes reservados do Windows e pontos ou espaços no final.");
  if (!parentDirectory || !path.isAbsolute(parentDirectory)) throw new Error("Escolha uma pasta de destino válida.");
  const root = path.join(path.resolve(parentDirectory), projectName);
  if (fs.existsSync(root)) {
    if (fs.existsSync(path.join(root, CONFIG))) throw new Error("Já existe um projeto AIGE com esse nome. Escolha outro nome.");
    throw new Error("A pasta de destino já existe. Escolha outro nome ou outra pasta para não misturar arquivos.");
  }
  fs.mkdirSync(root);
  for (const folder of ["Assets", "Scenes", "Scripts"]) fs.mkdirSync(path.join(root, folder), { recursive: true });
  const escaped = projectName.replace(/\\/g, "\\\\").replace(/"/g, '\\"');
  const configPath = path.join(root, CONFIG);
  fs.writeFileSync(configPath, 'AIGE_PROJECT 1\nname "' + escaped + '"\ndefault_scene "Scenes/Main.aige"\n', { flag: "wx", encoding: "utf8" });
  return readProject(configPath);
}

function createProjectManager({ fsImpl = fs, dialog, storagePath }) {
  function list() {
    let entries = [];
    try { entries = JSON.parse(fsImpl.readFileSync(storagePath, "utf8")); } catch {}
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
    fsImpl.mkdirSync(path.dirname(storagePath), { recursive: true });
    fsImpl.writeFileSync(storagePath, JSON.stringify(entries, null, 2), "utf8");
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
  return { list, openExisting, remember, createProject: args => remember(createProject(args)), createNew };
}

module.exports = { createProjectManager, readProject, createProject };
