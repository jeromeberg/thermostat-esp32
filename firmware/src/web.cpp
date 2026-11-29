#include "web.h"

#include <LittleFS.h>
#include <WebServer.h>

#include "api.h"
#include "network.h"

static const char* PORTAL_URL = "http://192.168.4.1/";

static WebServer server(HTTP_PORT);

static void redirectToPortal() {
    server.sendHeader("Location", PORTAL_URL, true);
    server.send(302, "text/plain", "");
}

static void sendFile(const char* path, const char* contentType) {
    File file = LittleFS.open(path, "r");
    if (!file) {
        server.send(
            404, "text/plain",
            "File missing. Upload the web UI with: pio run -t uploadfs");
        return;
    }

    server.streamFile(file, contentType);
    file.close();
}

static void serveUiFile(const char* uri, const char* path,
                        const char* contentType) {
    server.on(uri, HTTP_GET, [path, contentType]() {
        if (inSetupMode()) {
            redirectToPortal();
            return;
        }
        sendFile(path, contentType);
    });
}

static void handleRoot() {
    if (inSetupMode()) {
        sendFile("/setup.html", "text/html");
    } else {
        sendFile("/index.html", "text/html");
    }
}

static void handleNotFound() {
    if (inSetupMode()) {
        redirectToPortal();
        return;
    }
    server.send(404, "application/json", "{\"error\":\"not found\"}");
}

static void registerUiRoutes() {
    server.on("/", HTTP_GET, handleRoot);
    serveUiFile("/index.html", "/index.html", "text/html");
    serveUiFile("/schedule", "/index.html", "text/html");
    serveUiFile("/settings", "/index.html", "text/html");
    serveUiFile("/app.js", "/app.js", "application/javascript");
    serveUiFile("/style.css", "/style.css", "text/css");
}

void startWebServer(Thermostat& thermostat) {
    LittleFS.begin(true);
    registerUiRoutes();
    registerApiRoutes(server, thermostat);
    server.onNotFound(handleNotFound);
    server.begin();
}

void updateWeb() { server.handleClient(); }
