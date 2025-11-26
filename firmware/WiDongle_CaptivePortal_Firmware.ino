// ============================================================================
// File: WiDongle_CaptivePortal_Firmware.ino
// Device: ESP32-S3-WROOM-1U
// Purpose: Implements a Captive Portal for easy Wi-Fi configuration.
// ============================================================================

#include <WiFi.h>
#include <WiFiClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>

// --- USER CONFIGURATION ---
// 1. Storage Keys
#define PREF_APP_NAME           "wifi_config"
#define PREF_KEY_SSID           "ssid"
#define PREF_KEY_PASS           "pass"

// 2. Access Point Settings (Used when configuring)
const char *AP_SSID = "WiDongle_Config";
const char *AP_PASS = "12345678"; // Must be at least 8 characters
const IPAddress AP_LOCAL_IP(192, 168, 4, 1);
const IPAddress AP_GATEWAY(192, 168, 4, 1);
const IPAddress AP_SUBNET(255, 255, 255, 0);

// 3. Status LED (IO36, Active-LOW)
#define LED_PIN 36

// --- OBJECTS ---
Preferences preferences;
DNSServer dnsServer;
WebServer webServer(80);

// --- GLOBAL VARIABLES ---
String saved_ssid = "";
String saved_pass = "";

// --- UTILITY FUNCTIONS ---

// Active-LOW LED control
void setLED(bool on) {
    digitalWrite(LED_PIN, on ? LOW : HIGH);
}

// Loads credentials from flash
void loadCredentials() {
    preferences.begin(PREF_APP_NAME, false);
    saved_ssid = preferences.getString(PREF_KEY_SSID, "");
    saved_pass = preferences.getString(PREF_KEY_PASS, "");
    preferences.end();
}

// Saves new credentials to flash
void saveCredentials(String ssid, String pass) {
    preferences.begin(PREF_APP_NAME, false);
    preferences.putString(PREF_KEY_SSID, ssid);
    preferences.putString(PREF_KEY_PASS, pass);
    preferences.end();
}

// --- CAPTIVE PORTAL HANDLERS ---

// Handles the main page and all requests (forcing the redirect)
void handleRoot() {
    // Check if the user is submitting credentials
    if (webServer.hasArg("ssid") && webServer.hasArg("password")) {
        String ssid = webServer.arg("ssid");
        String pass = webServer.arg("password");
        
        saveCredentials(ssid, pass);
        
        String html = "<h1>Configuration Saved!</h1>";
        html += "<p>Connecting to " + ssid + "... Please unplug and re-plug the device to restart.</p>";
        webServer.send(200, "text/html", html);
        
        delay(100);
        ESP.restart();
    } else {
        // Serve the main configuration form
        String html = "<h1>WiDongle Setup</h1>";
        html += "<form method='get'>";
        html += "  <p>Enter your local Wi-Fi credentials:</p>";
        html += "  <label>SSID:</label><br><input type='text' name='ssid' required><br><br>";
        html += "  <label>Password:</label><br><input type='password' name='password'><br><br>";
        html += "  <input type='submit' value='Connect'>";
        html += "</form>";
        webServer.send(200, "text/html", html);
    }
}

// Handles the DNS requests, redirecting everything to the AP's IP
void handleDNS() {
    dnsServer.processNextRequest();
}

// --- CONNECTION LOGIC ---

// Attempts to connect to Wi-Fi using saved credentials
bool checkWiFiAndConnect() {
    if (saved_ssid.length() == 0) {
        Serial.println("No saved credentials found.");
        return false;
    }

    Serial.printf("Attempting to connect to: %s\n", saved_ssid.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.begin(saved_ssid.c_str(), saved_pass.c_str());

    // Blink the LED rapidly while connecting
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 40) { // 40 * 500ms = 20 seconds timeout
        delay(500);
        setLED(attempts % 2 == 0); // Blink
        Serial.print(".");
        attempts++;
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nSUCCESS! Wi-Fi Connected.");
        Serial.print("IP Address: ");
        Serial.println(WiFi.localIP());
        setLED(false); // Connected: LED OFF
        return true;
    } else {
        Serial.println("\nFAIL. Could not connect to saved network.");
        setLED(true); // Failed: LED solid ON
        return false;
    }
}

// Starts the Access Point and Web Server for configuration
void startCaptivePortal() {
    Serial.println("Starting Captive Portal...");
    
    // 1. Configure Access Point (AP)
    WiFi.softAPConfig(AP_LOCAL_IP, AP_GATEWAY, AP_SUBNET);
    WiFi.softAP(AP_SSID, AP_PASS);

    Serial.print("Access Point started: ");
    Serial.println(AP_SSID);
    Serial.print("AP IP: ");
    Serial.println(WiFi.softAPIP());

    // 2. Start DNS Server (Essential for Captive Portal)
    dnsServer.start(53, "*", AP_LOCAL_IP);

    // 3. Configure Web Server Handlers
    webServer.on("/", handleRoot);
    webServer.on("/connect", handleRoot); // Handle form submission
    webServer.onNotFound(handleRoot); // All other requests redirect to handleRoot

    webServer.begin();
    Serial.println("HTTP Server started.");
    
    // Indicate configuration mode (e.g., fast short blink)
    setLED(true); // LED ON initially
}

// --- SETUP AND LOOP ---

void setup() {
    // 1. Initialize Native USB Serial and LED
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, HIGH); 
    Serial.println("\n--- WiDongle Booting ---");

    // 2. Load and Check Credentials
    loadCredentials();

    if (!checkWiFiAndConnect()) {
        // If connection failed or no credentials found, start the configuration portal
        startCaptivePortal();
    }
}

void loop() {
    // If successfully connected to Wi-Fi (STA mode)
    if (WiFi.status() == WL_CONNECTED) {
        // **Mode: USB Tethering (RNDIS) Ready**
        
        // OPTIONAL: Implement network code here (e.g., data logging, filtering).
        // Since RNDIS bridging is complex, the Wi-Fi connection is the 'ready' state.
        
        // Blink slowly to confirm operational status
        static unsigned long last_blink = 0;
        if (millis() - last_blink > 5000) { // Blink every 5 seconds
            setLED(true); // ON
            delay(100);
            setLED(false); // OFF
            last_blink = millis();
        }
    } else {
        // **Mode: Configuration Portal Active**
        
        // Process web and DNS requests
        handleDNS();
        webServer.handleClient();
        
        // Blink rapidly to confirm configuration mode
        static unsigned long last_blink = 0;
        if (millis() - last_blink > 200) { 
            setLED(!digitalRead(LED_PIN)); // Toggle LED
            last_blink = millis();
        }
    }
}