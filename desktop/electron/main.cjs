const { app, BrowserWindow } = require("electron");
function createWindow() {
  const win = new BrowserWindow({
    width: 1500, height: 950, minWidth: 1100, minHeight: 700,
    backgroundColor: "#101116",
    webPreferences: { contextIsolation: true, nodeIntegration: false }
  });
  win.loadURL(process.env.VITE_DEV_SERVER_URL || "http://127.0.0.1:5173");
}
app.whenReady().then(createWindow);
app.on("window-all-closed", () => { if (process.platform !== "darwin") app.quit(); });
