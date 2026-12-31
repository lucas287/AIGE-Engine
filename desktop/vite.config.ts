import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

// Electron loads the production build with file:// via BrowserWindow.loadFile.
// Relative asset URLs are required there; the default "/" base points at the
// filesystem root and leaves the packaged Launcher as a blank window.
export default defineConfig({
  base: "./",
  plugins: [react]
});
