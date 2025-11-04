/**
 * @file sketch_nov03a.ino
 * @brief ESP8266 WiFi Configuration and Control System
 * @version 1.0.0
 * @date 2025-11-03
 * 
 * @description
 * Production-grade WiFi management system for ESP8266 (NodeMCU) with:
 * - Persistent credential storage in EEPROM
 * - Automatic fallback to AP mode on connection failure
 * - Web-based configuration portal
 * - LED control interface
 * - Connection monitoring and auto-recovery
 */

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <EEPROM.h>

// ============================================================================
// CONFIGURATION CONSTANTS
// ============================================================================

// Hardware Configuration
#define LED_PIN LED_BUILTIN
#define SERIAL_BAUD_RATE 115200

// Relay Pin Configuration
#define RELAY_1_PIN D1
#define RELAY_2_PIN D2
#define RELAY_3_PIN D5
#define RELAY_4_PIN D6
#define RELAY_COUNT 4

// EEPROM Memory Layout
#define EEPROM_SIZE 128
#define EEPROM_SSID_ADDR 0
#define EEPROM_SSID_MAX_LENGTH 32
#define EEPROM_PASS_ADDR 32
#define EEPROM_PASS_MAX_LENGTH 64
#define EEPROM_FLAG_ADDR 96
#define EEPROM_VALID_FLAG 0x42
#define EEPROM_RELAY_STATES_ADDR 97
#define EEPROM_RELAY_FLAG_ADDR 101
#define EEPROM_RELAY_VALID_FLAG 0x52

// Network Configuration
#define WIFI_CONNECT_TIMEOUT_MS 20000UL
#define AP_MODE_TIMEOUT_MS 120000UL
#define CONFIG_TEST_TIMEOUT_MS 10000UL
#define WIFI_RECONNECT_DELAY_MS 500

// Access Point Configuration
#define AP_SSID "DeviceConfig"
#define AP_PASSWORD ""  // Open network for easy configuration

// Server Configuration
#define HTTP_SERVER_PORT 80

// Default WiFi Credentials (Fallback)
const char* const DEFAULT_SSID = "Airtel_AirFiver_9794";
const char* const DEFAULT_PASSWORD = "Dkp123@x";

// ============================================================================
// GLOBAL VARIABLES
// ============================================================================

ESP8266WebServer server(HTTP_SERVER_PORT);

// Runtime State
static unsigned long systemStartTime = 0;
static unsigned long apModeStartTime = 0;
static bool isAPMode = false;

// WiFi Credentials
static String currentSSID;
static String currentPassword;

// Relay States
static bool relayStates[RELAY_COUNT] = {false, false, false, false};
static const uint8_t relayPins[RELAY_COUNT] = {RELAY_1_PIN, RELAY_2_PIN, RELAY_3_PIN, RELAY_4_PIN};
static const char* relayNames[RELAY_COUNT] = {"Relay 1", "Relay 2", "Relay 3", "Relay 4"};

// ============================================================================
// FUNCTION DECLARATIONS
// ============================================================================

// Credential Management
void loadCredentialsFromEEPROM();
void saveCredentialsToEEPROM(const String& ssid, const String& password);

// Network Operations
void connectToWiFi();
void startConfigurationAP();

// Web Server Handlers
void initializeWebServer();
void handleRootPage();
void handleToggleLED();
void handleConfigPage();
void handleSaveConfig();
void handleNotFound();

// HTML Generators
String generateHTMLHeader(const char* title);
String generateHTMLFooter();

// Hardware Control
void setLEDState(bool on);
bool getLEDState();
void blinkLED(uint8_t times, uint16_t delayMs);

// Relay Control
void initializeRelays();
void setRelayState(uint8_t relayIndex, bool state);
bool getRelayState(uint8_t relayIndex);
void toggleRelay(uint8_t relayIndex);
void setAllRelays(bool state);
void loadRelayStatesFromEEPROM();
void saveRelayStatesToEEPROM();

// ============================================================================
// ARDUINO CORE FUNCTIONS
// ============================================================================

/**
 * @brief System initialization
 * Initializes serial communication, hardware, loads credentials,
 * connects to WiFi, and starts the web server
 */
void setup()
{
  systemStartTime = millis();
  
  // Initialize serial communication
  Serial.begin(SERIAL_BAUD_RATE);
  delay(1500); // Allow serial to stabilize
  Serial.println(F("\n\n=== ESP8266 WiFi Configuration System ==="));
  Serial.println(F("Version: 1.0.0"));
  Serial.println(F("Starting initialization...\n"));

  // Initialize hardware
  pinMode(LED_PIN, OUTPUT);
  setLEDState(false); // LED off initially
  
  // Initialize relays
  initializeRelays();

  // Load saved credentials or use defaults
  loadCredentialsFromEEPROM();

  // Connect to WiFi
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  connectToWiFi();

  // Start web server
  initializeWebServer();
  
  Serial.println(F("Initialization complete!\n"));
}

// ============================================================================
// CREDENTIAL MANAGEMENT
// ============================================================================

/**
 * @brief Load WiFi credentials from EEPROM
 * Falls back to default credentials if EEPROM is uninitialized
 */
void loadCredentialsFromEEPROM()
{
  Serial.println(F("Loading credentials..."));
  
  EEPROM.begin(EEPROM_SIZE);
  
  // Check if EEPROM contains valid data
  if (EEPROM.read(EEPROM_FLAG_ADDR) == EEPROM_VALID_FLAG)
  {
    // Read SSID
    char ssidBuffer[EEPROM_SSID_MAX_LENGTH + 1];
    for (uint8_t i = 0; i < EEPROM_SSID_MAX_LENGTH; ++i)
    {
      ssidBuffer[i] = EEPROM.read(EEPROM_SSID_ADDR + i);
    }
    ssidBuffer[EEPROM_SSID_MAX_LENGTH] = '\0';
    currentSSID = String(ssidBuffer);

    // Read Password
    char passwordBuffer[EEPROM_PASS_MAX_LENGTH + 1];
    for (uint8_t i = 0; i < EEPROM_PASS_MAX_LENGTH; ++i)
    {
      passwordBuffer[i] = EEPROM.read(EEPROM_PASS_ADDR + i);
    }
    passwordBuffer[EEPROM_PASS_MAX_LENGTH] = '\0';
    currentPassword = String(passwordBuffer);
    
    Serial.println(F("✓ Loaded credentials from EEPROM"));
    Serial.print(F("  SSID: "));
    Serial.println(currentSSID);
  }
  else
  {
    // Use default credentials
    currentSSID = String(DEFAULT_SSID);
    currentPassword = String(DEFAULT_PASSWORD);
    Serial.println(F("⚠ No valid EEPROM data found, using defaults"));
    Serial.print(F("  Default SSID: "));
    Serial.println(currentSSID);
  }
}

/**
 * @brief Save WiFi credentials to EEPROM
 * @param ssid WiFi network name (max 32 chars)
 * @param password WiFi password (max 64 chars)
 */
void saveCredentialsToEEPROM(const String& ssid, const String& password)
{
  Serial.println(F("Saving credentials to EEPROM..."));
  
  // Write SSID
  for (uint8_t i = 0; i < EEPROM_SSID_MAX_LENGTH; ++i)
  {
    char c = (i < ssid.length()) ? ssid[i] : '\0';
    EEPROM.write(EEPROM_SSID_ADDR + i, c);
  }
  
  // Write Password
  for (uint8_t i = 0; i < EEPROM_PASS_MAX_LENGTH; ++i)
  {
    char c = (i < password.length()) ? password[i] : '\0';
    EEPROM.write(EEPROM_PASS_ADDR + i, c);
  }
  
  // Write validation flag
  EEPROM.write(EEPROM_FLAG_ADDR, EEPROM_VALID_FLAG);
  
  if (EEPROM.commit())
  {
    Serial.println(F("✓ Credentials saved successfully"));
  }
  else
  {
    Serial.println(F("✗ Failed to save credentials"));
  }
}

// ============================================================================
// NETWORK OPERATIONS
// ============================================================================

/**
 * @brief Attempt to connect to WiFi network
 * Falls back to AP mode if connection fails
 */
void connectToWiFi()
{
  Serial.println(F("\n--- Connecting to WiFi ---"));
  Serial.print(F("SSID: "));
  Serial.println(currentSSID);
  
  WiFi.begin(currentSSID.c_str(), currentPassword.c_str());
  
  unsigned long connectStart = millis();
  uint8_t dotCount = 0;
  
  while (WiFi.status() != WL_CONNECTED)
  {
    if (dotCount % 10 == 0)
    {
      Serial.print(F("\nConnecting"));
    }
    Serial.print(F("."));
    dotCount++;
    
    delay(WIFI_RECONNECT_DELAY_MS);

    // Check for timeout
    if (millis() - connectStart > WIFI_CONNECT_TIMEOUT_MS)
    {
      Serial.println(F("\n✗ Connection timeout!"));
      Serial.println(F("Starting configuration AP mode..."));
      startConfigurationAP();
      return;
    }
  }
  
  // Successfully connected
  setLEDState(true); // LED on to indicate connection
  Serial.println(F("\n✓ WiFi Connected!"));
  Serial.print(F("  IP Address: "));
  Serial.println(WiFi.localIP());
  Serial.print(F("  Signal Strength: "));
  Serial.print(WiFi.RSSI());
  Serial.println(F(" dBm"));
  Serial.print(F("  MAC Address: "));
  Serial.println(WiFi.macAddress());
}

/**
 * @brief Start Access Point mode for configuration
 * Creates an open WiFi network for device configuration
 */
void startConfigurationAP()
{
  Serial.println(F("\n--- Starting Configuration AP ---"));
  
  WiFi.mode(WIFI_AP_STA);
  
  bool apStarted = WiFi.softAP(AP_SSID, AP_PASSWORD);
  
  if (apStarted)
  {
    IPAddress apIP = WiFi.softAPIP();
    Serial.println(F("✓ AP Mode Active"));
    Serial.print(F("  Network Name: "));
    Serial.println(AP_SSID);
    Serial.print(F("  IP Address: http://"));
    Serial.println(apIP);
    Serial.print(F("  Timeout: "));
    Serial.print(AP_MODE_TIMEOUT_MS / 1000);
    Serial.println(F(" seconds"));
    
    // Set AP mode state
    isAPMode = true;
    apModeStartTime = millis();
    
    // Visual indication of AP mode
    blinkLED(3, 150);
  }
  else
  {
    Serial.println(F("✗ Failed to start AP"));
  }
}

// ============================================================================
// HTML GENERATION
// ============================================================================

/**
 * @brief Generate HTML page header
 * @param title Page title
 * @return HTML header string
 */
String generateHTMLHeader(const char* title)
{
  String html;
  html.reserve(512); // Pre-allocate memory for efficiency
  
  html = F("<!DOCTYPE html><html lang='en'><head>");
  html += F("<meta charset='utf-8'>");
  html += F("<meta name='viewport' content='width=device-width,initial-scale=1'>");
  html += F("<title>");
  html += title;
  html += F("</title>");
  html += F("<style>");
  html += F("*{margin:0;padding:0;box-sizing:border-box}");
  html += F("body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;");
  html += F("background:#f5f5f5;padding:20px;line-height:1.6}");
  html += F(".card{background:#fff;padding:20px;border-radius:8px;");
  html += F("box-shadow:0 2px 8px rgba(0,0,0,0.1);max-width:600px;margin:0 auto}");
  html += F("h2{color:#333;margin-bottom:20px;padding-bottom:10px;border-bottom:2px solid #007bff}");
  html += F("label{display:block;margin:15px 0 5px;font-weight:600;color:#555}");
  html += F("input[type='text'],input[type='password']{width:100%;padding:10px;");
  html += F("border:1px solid #ddd;border-radius:4px;font-size:14px}");
  html += F("input[type='submit'],.btn{background:#007bff;color:#fff;padding:12px 24px;");
  html += F("border:none;border-radius:4px;cursor:pointer;font-size:14px;");
  html += F("text-decoration:none;display:inline-block;margin-top:10px}");
  html += F("input[type='submit']:hover,.btn:hover{background:#0056b3}");
  html += F(".info{background:#e9ecef;padding:10px;border-radius:4px;margin:10px 0}");
  html += F(".info strong{color:#495057}");
  html += F("hr{border:none;border-top:1px solid #dee2e6;margin:20px 0}");
  html += F("</style></head><body><div class='card'><h2>");
  html += title;
  html += F("</h2>");
  
  return html;
}

/**
 * @brief Generate HTML page footer
 * @return HTML footer string
 */
String generateHTMLFooter()
{
  return F("</div></body></html>");
}

// ============================================================================
// HARDWARE CONTROL
// ============================================================================

/**
 * @brief Set LED state
 * @param on true for ON, false for OFF
 * @note LED is active LOW on most NodeMCU boards
 */
void setLEDState(bool on)
{
  digitalWrite(LED_PIN, on ? LOW : HIGH);
}

/**
 * @brief Get current LED state
 * @return true if LED is ON, false if OFF
 */
bool getLEDState()
{
  return (digitalRead(LED_PIN) == LOW);
}

/**
 * @brief Blink LED multiple times
 * @param times Number of blinks
 * @param delayMs Delay between state changes in milliseconds
 */
void blinkLED(uint8_t times, uint16_t delayMs)
{
  for (uint8_t i = 0; i < times; ++i)
  {
    setLEDState(true);
    delay(delayMs);
    setLEDState(false);
    delay(delayMs);
  }
}

// ============================================================================
// RELAY CONTROL
// ============================================================================

/**
 * @brief Initialize all relay pins
 * Loads saved relay states from EEPROM
 */
void initializeRelays()
{
  Serial.println(F("Initializing relays..."));
  
  for (uint8_t i = 0; i < RELAY_COUNT; ++i)
  {
    pinMode(relayPins[i], OUTPUT);
  }
  
  // Load saved states from EEPROM
  loadRelayStatesFromEEPROM();
  
  Serial.println(F("✓ All relays initialized"));
}

/**
 * @brief Set relay state
 * @param relayIndex Relay index (0-3)
 * @param state true for ON, false for OFF
 */
void setRelayState(uint8_t relayIndex, bool state)
{
  if (relayIndex >= RELAY_COUNT) return;
  
  digitalWrite(relayPins[relayIndex], state ? HIGH : LOW);
  relayStates[relayIndex] = state;
  
  // Save state to EEPROM
  saveRelayStatesToEEPROM();
}

/**
 * @brief Get relay state
 * @param relayIndex Relay index (0-3)
 * @return true if relay is ON, false if OFF
 */
bool getRelayState(uint8_t relayIndex)
{
  if (relayIndex >= RELAY_COUNT) return false;
  return relayStates[relayIndex];
}

/**
 * @brief Toggle relay state
 * @param relayIndex Relay index (0-3)
 */
void toggleRelay(uint8_t relayIndex)
{
  if (relayIndex >= RELAY_COUNT) return;
  
  bool newState = !relayStates[relayIndex];
  setRelayState(relayIndex, newState);
  
  Serial.print(relayNames[relayIndex]);
  Serial.print(F(" toggled: "));
  Serial.println(newState ? F("ON") : F("OFF"));
}

/**
 * @brief Set all relays to same state
 * @param state true for all ON, false for all OFF
 */
void setAllRelays(bool state)
{
  Serial.print(F("Setting all relays: "));
  Serial.println(state ? F("ON") : F("OFF"));
  
  for (uint8_t i = 0; i < RELAY_COUNT; ++i)
  {
    digitalWrite(relayPins[i], state ? HIGH : LOW);
    relayStates[i] = state;
  }
  
  // Save all states at once
  saveRelayStatesToEEPROM();
}

/**
 * @brief Load relay states from EEPROM
 * Restores last known relay states after restart
 */
void loadRelayStatesFromEEPROM()
{
  Serial.println(F("Loading relay states from EEPROM..."));
  
  // Ensure EEPROM is initialized
  EEPROM.begin(EEPROM_SIZE);
  
  // Check if EEPROM contains valid relay data
  if (EEPROM.read(EEPROM_RELAY_FLAG_ADDR) == EEPROM_RELAY_VALID_FLAG)
  {
    for (uint8_t i = 0; i < RELAY_COUNT; ++i)
    {
      bool state = EEPROM.read(EEPROM_RELAY_STATES_ADDR + i);
      relayStates[i] = state;
      digitalWrite(relayPins[i], state ? HIGH : LOW);
      
      Serial.print(F("  "));
      Serial.print(relayNames[i]);
      Serial.print(F(": "));
      Serial.println(state ? F("ON") : F("OFF"));
    }
    Serial.println(F("✓ Relay states restored from EEPROM"));
  }
  else
  {
    Serial.println(F("⚠ No valid relay state data found, using defaults (all OFF)"));
    for (uint8_t i = 0; i < RELAY_COUNT; ++i)
    {
      relayStates[i] = false;
      digitalWrite(relayPins[i], LOW);
    }
  }
}

/**
 * @brief Save relay states to EEPROM
 * Persists current relay states for recovery after restart
 */
void saveRelayStatesToEEPROM()
{
  Serial.println(F("Saving relay states to EEPROM..."));
  
  // Ensure EEPROM is initialized
  EEPROM.begin(EEPROM_SIZE);
  
  for (uint8_t i = 0; i < RELAY_COUNT; ++i)
  {
    EEPROM.write(EEPROM_RELAY_STATES_ADDR + i, relayStates[i]);
  }
  
  // Write validation flag
  EEPROM.write(EEPROM_RELAY_FLAG_ADDR, EEPROM_RELAY_VALID_FLAG);
  
  if (EEPROM.commit())
  {
    Serial.println(F("✓ Relay states saved successfully"));
  }
  else
  {
    Serial.println(F("✗ Failed to save relay states"));
  }
}

// ============================================================================
// WEB SERVER HANDLERS
// ============================================================================

/**
 * @brief Handle root page request
 * Shows device status or configuration page based on WiFi status
 */
void handleRootPage()
{
  // Redirect to config page if not connected
  if (WiFi.status() != WL_CONNECTED)
  {
    handleConfigPage();
    return;
  }

  String html = generateHTMLHeader("Device Dashboard");

  // WiFi Information
  html += F("<div class='info'><strong>WiFi Network:</strong> ");
  html += WiFi.SSID();
  html += F("</div>");
  
  html += F("<div class='info'><strong>IP Address:</strong> ");
  html += WiFi.localIP().toString();
  html += F("</div>");
  
  html += F("<div class='info'><strong>Signal Strength:</strong> ");
  html += String(WiFi.RSSI());
  html += F(" dBm</div>");
  
  html += F("<div class='info'><strong>MAC Address:</strong> ");
  html += WiFi.macAddress();
  html += F("</div>");
  
  // System Information
  unsigned long uptimeSeconds = (millis() - systemStartTime) / 1000;
  unsigned long hours = uptimeSeconds / 3600;
  unsigned long minutes = (uptimeSeconds % 3600) / 60;
  unsigned long seconds = uptimeSeconds % 60;
  
  html += F("<div class='info'><strong>Uptime:</strong> ");
  html += String(hours) + F("h ") + String(minutes) + F("m ") + String(seconds) + F("s");
  html += F("</div>");

  // LED Control
  html += F("<hr>");
  html += F("<div class='info'><strong>LED Status:</strong> ");
  html += getLEDState() ? F("ON") : F("OFF");
  html += F("</div>");
  html += F("<a href='/toggle' class='btn'>Toggle LED</a>");
  
  // Relay Control
  html += F("<hr><h3 style='margin-top:20px'>Relay Control</h3>");
  
  for (uint8_t i = 0; i < RELAY_COUNT; ++i)
  {
    html += F("<div class='info' style='display:flex;justify-content:space-between;align-items:center'>");
    html += F("<span><strong>");
    html += relayNames[i];
    html += F(":</strong> ");
    html += getRelayState(i) ? F("<span style='color:#dc3545'>OFF</span>"):F("<span style='color:#28a745'>ON</span>");
    html += F("</span>");
    html += F("<a href='/relay?id=");
    html += String(i);
    html += F("&state=");
    html += getRelayState(i) ? F("0") : F("1");
    html += F("' class='btn' style='margin:0;padding:8px 16px;font-size:12px'>");
    html += getRelayState(i) ? F("Turn ON") : F("Turn OFF");
    html += F("</a></div>");
  }
  
  html += F("<div style='margin-top:15px'>");
  html += F("<a href='/relay?action=alloff' class='btn' style='background:#28a745;margin-right:10px'>All ON</a>");
  html += F("<a href='/relay?action=allon' class='btn' style='background:#dc3545'>All OFF</a>");
  html += F("</div>");
  
  // Configuration Link
  html += F("<hr>");
  html += F("<a href='/config' class='btn'>WiFi Configuration</a>");

  html += generateHTMLFooter();

  server.send(200, F("text/html"), html);
}

/**
 * @brief Handle LED toggle request
 */
void handleToggleLED()
{
  setLEDState(!getLEDState());
  
  Serial.print(F("LED toggled: "));
  Serial.println(getLEDState() ? F("ON") : F("OFF"));
  
  server.sendHeader(F("Location"), F("/"));
  server.send(303, F("text/plain"), F("Redirecting..."));
}

/**
 * @brief Handle relay control request
 * Supports individual relay control and all on/off
 */
void handleRelayControl()
{
  // Check for "all on" or "all off" action
  if (server.hasArg(F("action")))
  {
    String action = server.arg(F("action"));
    
    if (action == F("allon"))
    {
      setAllRelays(true);
    }
    else if (action == F("alloff"))
    {
      setAllRelays(false);
    }
  }
  // Check for individual relay control
  else if (server.hasArg(F("id")) && server.hasArg(F("state")))
  {
    int relayId = server.arg(F("id")).toInt();
    int state = server.arg(F("state")).toInt();
    
    if (relayId >= 0 && relayId < RELAY_COUNT)
    {
      setRelayState(relayId, state == 1);
      
      Serial.print(relayNames[relayId]);
      Serial.print(F(" set to: "));
      Serial.println(state == 1 ? F("ON") : F("OFF"));
    }
  }
  
  server.sendHeader(F("Location"), F("/"));
  server.send(303, F("text/plain"), F("Redirecting..."));
}

/**
 * @brief Handle configuration page request
 */
void handleConfigPage()
{
  String html = generateHTMLHeader("WiFi Configuration");
  
  html += F("<form method='POST' action='/save'>");
  html += F("<label for='ssid'>WiFi Network Name (SSID):</label>");
  html += F("<input type='text' id='ssid' name='ssid' maxlength='32' value='");
  html += currentSSID;
  html += F("' required>");
  
  html += F("<label for='password'>WiFi Password:</label>");
  html += F("<input type='password' id='password' name='password' maxlength='64' value='");
  html += currentPassword;
  html += F("' required>");
  
  html += F("<input type='submit' value='Save & Connect'>");
  html += F("</form>");
  
  if (isAPMode)
  {
    unsigned long remainingTime = (AP_MODE_TIMEOUT_MS - (millis() - apModeStartTime)) / 1000;
    html += F("<hr><div class='info'><strong>Note:</strong> Configuration timeout in ");
    html += String(remainingTime);
    html += F(" seconds. Device will restart if not configured.</div>");
  }
  
  html += generateHTMLFooter();
  
  server.send(200, F("text/html"), html);
}

/**
 * @brief Handle save configuration request
 * Tests new credentials before saving
 */
void handleSaveConfig()
{
  // Validate form data
  if (!server.hasArg(F("ssid")) || !server.hasArg(F("password")))
  {
    server.send(400, F("text/plain"), F("Error: Missing SSID or password"));
    return;
  }

  String newSSID = server.arg(F("ssid"));
  String newPassword = server.arg(F("password"));
  
  // Validate input
  if (newSSID.length() == 0 || newSSID.length() > EEPROM_SSID_MAX_LENGTH)
  {
    server.send(400, F("text/plain"), F("Error: Invalid SSID length"));
    return;
  }
  
  if (newPassword.length() > EEPROM_PASS_MAX_LENGTH)
  {
    server.send(400, F("text/plain"), F("Error: Password too long"));
    return;
  }

  Serial.println(F("\n--- Testing New Credentials ---"));
  Serial.print(F("SSID: "));
  Serial.println(newSSID);
  
  // Test connection
  WiFi.begin(newSSID.c_str(), newPassword.c_str());
  unsigned long testStart = millis();
  bool connected = false;
  
  while (millis() - testStart < CONFIG_TEST_TIMEOUT_MS)
  {
    if (WiFi.status() == WL_CONNECTED)
    {
      connected = true;
      break;
    }
    delay(200);
  }

  if (connected)
  {
    Serial.println(F("✓ Connection successful!"));
    
    // Save credentials
    saveCredentialsToEEPROM(newSSID, newPassword);
    currentSSID = newSSID;
    currentPassword = newPassword;
    
    // Clear AP mode flag
    isAPMode = false;
    
    // Send success response
    String html = generateHTMLHeader("Success");
    html += F("<div class='info' style='background:#d4edda;color:#155724'>");
    html += F("<strong>✓ Connected Successfully!</strong><br>");
    html += F("Device will restart to apply new settings...");
    html += F("</div>");
    html += generateHTMLFooter();
    
    server.send(200, F("text/html"), html);
    
    delay(2000);
    Serial.println(F("Restarting device..."));
    ESP.restart();
  }
  else
  {
    Serial.println(F("✗ Connection failed!"));
    
    // Reset AP timeout (user is actively trying)
    apModeStartTime = millis();
    
    String html = generateHTMLHeader("Connection Failed");
    html += F("<div class='info' style='background:#f8d7da;color:#721c24'>");
    html += F("<strong>✗ Connection Failed</strong><br>");
    html += F("Unable to connect with provided credentials. Please check and try again.");
    html += F("</div>");
    html += F("<a href='/config' class='btn'>Back to Configuration</a>");
    html += generateHTMLFooter();
    
    server.send(200, F("text/html"), html);
  }
}

/**
 * @brief Handle 404 Not Found errors
 */
void handleNotFound()
{
  String message = F("404 - Page Not Found\n\n");
  message += F("URI: ");
  message += server.uri();
  message += F("\nMethod: ");
  message += (server.method() == HTTP_GET) ? F("GET") : F("POST");
  message += F("\n");
  
  server.send(404, F("text/plain"), message);
}

/**
 * @brief Initialize and start web server
 */
void initializeWebServer()
{
  Serial.println(F("\n--- Starting Web Server ---"));
  
  server.on(F("/"), HTTP_GET, handleRootPage);
  server.on(F("/toggle"), HTTP_GET, handleToggleLED);
  server.on(F("/relay"), HTTP_GET, handleRelayControl);
  server.on(F("/config"), HTTP_GET, handleConfigPage);
  server.on(F("/save"), HTTP_POST, handleSaveConfig);
  server.onNotFound(handleNotFound);
  
  server.begin();
  
  Serial.print(F("✓ Web server started on port "));
  Serial.println(HTTP_SERVER_PORT);
}

// ============================================================================
// MAIN LOOP
// ============================================================================

/**
 * @brief Main program loop
 * Handles:
 * - AP mode timeout monitoring
 * - WiFi connection recovery
 * - Web server client requests
 */
void loop()
{
  // Monitor AP mode timeout
  if (isAPMode && (millis() - apModeStartTime > AP_MODE_TIMEOUT_MS))
  {
    Serial.println(F("\n⚠ AP mode timeout reached!"));
    Serial.println(F("Restarting device..."));
    delay(1000);
    ESP.restart();
  }

  // Monitor WiFi connection in STA mode
  if (!isAPMode && WiFi.status() != WL_CONNECTED)
  {
    Serial.println(F("\n⚠ WiFi connection lost!"));
    Serial.println(F("Attempting to reconnect..."));
    
    setLEDState(false); // Turn off LED
    WiFi.disconnect();
    delay(100);
    
    connectToWiFi();
  }

  // Handle web server requests
  server.handleClient();
  
  // Small delay to prevent WDT reset
  delay(10);
}
