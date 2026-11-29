#include "network.h"

#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <stdio.h>
#include <string.h>

#include "settings.h"

static const char* TZ_PARIS = "CET-1CEST,M3.5.0,M10.5.0/3";
static const char* NTP_SERVER_1 = "pool.ntp.org";
static const char* NTP_SERVER_2 = "time.google.com";

#define SETUP_AP_SSID "Thermostat"
#define SETUP_AP_PASS "setup123"
static const char* SETUP_QR_TEXT =
    "WIFI:T:WPA;S:" SETUP_AP_SSID ";P:" SETUP_AP_PASS ";;";
static constexpr uint16_t DNS_PORT = 53;

static constexpr unsigned long RETRY_INTERVAL_MS = 15000;
static constexpr unsigned long UNREACHABLE_AFTER_MS = 15000;
static constexpr unsigned long SETUP_CONNECT_TIMEOUT_MS = 20000;
static constexpr unsigned long SETUP_FAIL_GRACE_MS = 5000;
static constexpr unsigned long REBOOT_DELAY_MS = 3000;
static constexpr size_t MIN_WPA_PASS_LENGTH = 8;

static char hostname[DEVICE_NAME_SIZE] = "";
static WifiCredentials saved = {};
static bool credentialsSaved = false;
static NetworkState state = NetworkState::Connecting;
static unsigned long disconnectedSince = 0;
static unsigned long lastAttemptAt = 0;
static bool servicesStarted = false;
static volatile bool timeSynced = false;

static DNSServer dnsServer;
static WifiCredentials candidate = {};
static SetupStatus attemptStatus = SetupStatus::Idle;
static const char* attemptError = "";
static unsigned long attemptStartedAt = 0;
static bool rebootPending = false;
static unsigned long rebootRequestedAt = 0;

/** Runs in the lwIP task, not in loop(). */
static void onTimeSynced(struct timeval*) { timeSynced = true; }

static void connectToSaved() {
    WiFi.disconnect();
    WiFi.begin(saved.ssid, saved.pass);
    lastAttemptAt = millis();
}

static void startMdns() {
    if (MDNS.begin(hostname)) {
        MDNS.addService("http", "tcp", HTTP_PORT);
    }
}

static void startServices() {
    if (servicesStarted) {
        return;
    }

    sntp_set_time_sync_notification_cb(onTimeSynced);
    configTzTime(TZ_PARIS, NTP_SERVER_1, NTP_SERVER_2);
    startMdns();
    servicesStarted = true;
}

static void startStation() {
    WiFi.setHostname(hostname);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    state = NetworkState::Connecting;
    disconnectedSince = millis();
    connectToSaved();
}

static void copyHostname(const char* name) {
    snprintf(hostname, sizeof(hostname), "%s", name);
}

void setupNetwork(const char* name) {
    copyHostname(name);
    WiFi.persistent(false);
    credentialsSaved = loadWifiCredentials(saved);

    if (credentialsSaved) {
        startStation();
    } else {
        enterSetupMode();
    }
}

static void onStationConnected() {
    state = NetworkState::Connected;
    startServices();
}

static void onStationDisconnected() {
    unsigned long now = millis();

    if (state == NetworkState::Connected) {
        state = NetworkState::Connecting;
        disconnectedSince = now;
    }
    if (state == NetworkState::Connecting &&
        now - disconnectedSince >= UNREACHABLE_AFTER_MS) {
        state = NetworkState::Unreachable;
    }
    if (now - lastAttemptAt >= RETRY_INTERVAL_MS) {
        connectToSaved();
    }
}

static void updateStation() {
    if (WiFi.status() == WL_CONNECTED) {
        onStationConnected();
    } else {
        onStationDisconnected();
    }
}

static const char* failureMessage(wl_status_t status) {
    if (status == WL_NO_SSID_AVAIL) {
        return "Network not found";
    }
    return "Could not connect. Check the password";
}

static void failSetupAttempt(wl_status_t status) {
    attemptStatus = SetupStatus::Failed;
    attemptError = failureMessage(status);
    WiFi.disconnect();
}

static void completeSetupAttempt() {
    saveWifiCredentials(candidate);
    attemptStatus = SetupStatus::Connected;
    rebootPending = true;
    rebootRequestedAt = millis();
}

static bool isFailureStatus(wl_status_t status) {
    return status == WL_NO_SSID_AVAIL || status == WL_CONNECT_FAILED;
}

static void updateSetupAttempt() {
    if (attemptStatus != SetupStatus::Connecting) {
        return;
    }

    wl_status_t status = WiFi.status();
    unsigned long elapsed = millis() - attemptStartedAt;

    if (status == WL_CONNECTED) {
        completeSetupAttempt();
    } else if (elapsed >= SETUP_CONNECT_TIMEOUT_MS ||
               (elapsed >= SETUP_FAIL_GRACE_MS && isFailureStatus(status))) {
        failSetupAttempt(status);
    }
}

static void rebootIfDue() {
    if (rebootPending && millis() - rebootRequestedAt >= REBOOT_DELAY_MS) {
        ESP.restart();
    }
}

static void updateSetup() {
    dnsServer.processNextRequest();
    updateSetupAttempt();
    rebootIfDue();
}

void updateNetwork() {
    if (state == NetworkState::Setup) {
        updateSetup();
    } else {
        updateStation();
    }
}

void setNetworkHostname(const char* name) {
    copyHostname(name);
    WiFi.setHostname(hostname);

    if (servicesStarted) {
        MDNS.end();
        startMdns();
    }
}

NetworkState networkState() { return state; }

bool inSetupMode() { return state == NetworkState::Setup; }

bool isTimeValid() { return timeSynced; }

LocalTime localTimeNow() {
    time_t now = time(nullptr);
    struct tm local;
    localtime_r(&now, &local);

    LocalTime result;
    result.unix = static_cast<uint32_t>(now);
    // tm_wday counts from Sunday; the schedule counts from Monday.
    result.weekday = static_cast<uint8_t>((local.tm_wday + 6) % 7);
    result.minute = static_cast<uint16_t>(local.tm_hour * 60 + local.tm_min);
    result.second = static_cast<uint8_t>(local.tm_sec > 59 ? 59 : local.tm_sec);
    return result;
}

void enterSetupMode() {
    WiFi.disconnect();
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(SETUP_AP_SSID, SETUP_AP_PASS);

    dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
    dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());

    attemptStatus = SetupStatus::Idle;
    attemptError = "";
    state = NetworkState::Setup;
}

void cancelSetupMode() {
    if (credentialsSaved) {
        ESP.restart();
    }
}

static bool isValidNetwork(const char* ssid, const char* pass) {
    size_t ssidLength = strlen(ssid);
    size_t passLength = strlen(pass);
    bool passOk = passLength == 0 || (passLength >= MIN_WPA_PASS_LENGTH &&
                                      passLength < WIFI_PASS_SIZE);
    return ssidLength > 0 && ssidLength < WIFI_SSID_SIZE && passOk;
}

bool startSetupConnection(const char* ssid, const char* pass) {
    if (state != NetworkState::Setup || !isValidNetwork(ssid, pass)) {
        return false;
    }

    snprintf(candidate.ssid, sizeof(candidate.ssid), "%s", ssid);
    snprintf(candidate.pass, sizeof(candidate.pass), "%s", pass);

    WiFi.disconnect();
    WiFi.begin(candidate.ssid, candidate.pass);
    attemptStatus = SetupStatus::Connecting;
    attemptError = "";
    attemptStartedAt = millis();
    return true;
}

SetupStatus setupStatus() { return attemptStatus; }

const char* setupError() { return attemptError; }

const char* setupQrText() { return SETUP_QR_TEXT; }
