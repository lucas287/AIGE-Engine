const fs = require("node:fs");
const path = require("node:path");

function createRuntimeManager({
  spawnImpl,
  repoRoot,
  platform = process.platform,
  existsSync = fs.existsSync,
  statSync = fs.statSync,
  executablePath,
  workingDirectory,
  env = process.env
}) {
  if (typeof spawnImpl !== "function") throw new TypeError("spawnImpl is required");
  const pathApi = platform === "win32" ? path.win32 : path;
  const root = pathApi.resolve(repoRoot);
  const candidates = platform === "win32"
    ? [
        pathApi.join(root, "engine", "build", "Release", "aige_runtime.exe"),
        path.join(root, "engine", "build", "aige_runtime.exe")
      ]
    : [
        path.join(root, "engine", "build", "aige_runtime"),
        path.join(root, "engine", "build", "aige_runtime.exe")
      ];
  const executable = executablePath || candidates.find((candidate) => existsSync(candidate)) || candidates[0];
  const runtimeWorkingDirectory = workingDirectory ? pathApi.resolve(workingDirectory) : root;
  let child = null;
  let lastError = "";

  function status() {
    return {
      running: Boolean(child && !child.exited),
      managed: Boolean(child && !child.exited),
      message: lastError || (child && !child.exited ? "Editor nativo da AIGE em execução." : "Editor nativo parado.")
    };
  }

  function start(projectConfigPath, taskId) {
    if (child && !child.exited) return { ...status(), alreadyRunning: true };
    lastError = "";
    if (!existsSync(executable)) {
      lastError = "Editor nativo não encontrado. Compile o alvo aige_runtime no projeto AIGE.";
      return { running: false, managed: false, message: lastError };
    }
    const args = [];
    if (projectConfigPath !== undefined && projectConfigPath !== null && projectConfigPath !== "") {
      const selectedProject = pathApi.resolve(String(projectConfigPath));
      let validProjectFile = false;
      try {
        validProjectFile = pathApi.basename(selectedProject).toLowerCase() === "project.aige" &&
          statSync(selectedProject).isFile();
      } catch {
        validProjectFile = false;
      }
      if (!pathApi.isAbsolute(String(projectConfigPath)) || !validProjectFile) {
        lastError = "Projeto inválido. Selecione um arquivo project.aige válido antes de abrir o Editor.";
        return { running: false, managed: false, message: lastError };
      }
      args.push("--project", selectedProject);
    }
    if (taskId !== undefined && taskId !== null && taskId !== "") {
      if (args.length === 0 || typeof taskId !== "string" || !/^task-[a-f0-9]{32}$/.test(taskId)) {
        lastError = "Identificador da tarefa inválido ou projeto não selecionado."; 
        return { running: false, managed: false, message: lastError };
      }
      args.push("--task", taskId);
    }
    try {
      const spawned = spawnImpl(executable, args, {
        cwd: runtimeWorkingDirectory,
        env: { ...env },
        windowsHide: false,
        stdio: "ignore"
      });
      const record = { process: spawned, exited: false };
      child = record;
      spawned.once("exit", () => { record.exited = true; });
      spawned.once("error", () => { record.exited = true; });
      return { running: true, managed: true, message: args.length ? "Editor nativo iniciado com o projeto selecionado." : "Editor nativo da AIGE iniciado." };
    } catch {
      lastError = "Não foi possível iniciar o Editor nativo da AIGE.";
      return { running: false, managed: false, message: lastError };
    }
  }

  function stop() {
    if (!child || child.exited) {
      child = null;
      lastError = "Nenhum Editor iniciado por este Launcher está ativo.";
      return { running: false, managed: false, message: lastError };
    }
    try {
      child.process.kill();
      child.exited = true;
      child = null;
      lastError = "Editor nativo encerrado pelo Launcher.";
      return { running: false, managed: false, message: lastError };
    } catch {
      lastError = "Não foi possível encerrar o Editor iniciado pelo Launcher.";
      return { ...status(), message: lastError };
    }
  }

  return { start, stop, status };
}

module.exports = { createRuntimeManager };
