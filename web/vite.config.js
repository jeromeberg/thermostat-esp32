import { defineConfig } from "vite";
import { mockApi } from "./mock-api.js";

export default defineConfig({
  plugins: [
    {
      name: "mock-api",
      configureServer(server) {
        server.middlewares.use(mockApi);
      },
      configurePreviewServer(server) {
        server.middlewares.use(mockApi);
      },
    },
  ],
  build: {
    outDir: "dist",
    emptyOutDir: true,
    assetsDir: "",
    // The firmware routes fixed paths (firmware/src/web.cpp), so no hashed names
    // and no module preload polyfill.
    modulePreload: false,
    rolldownOptions: {
      input: { app: "index.html", setup: "setup.html" },
      output: {
        entryFileNames: "[name].js",
        assetFileNames: (asset) =>
          asset.names.some((name) => name.endsWith(".css")) ? "style.css" : "[name][extname]",
      },
    },
  },
});
