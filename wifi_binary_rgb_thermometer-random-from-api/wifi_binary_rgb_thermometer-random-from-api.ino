 // https://openweathermap.org/ to get your API KEY
 // WS2812b neopixels: https://fritzenlab.net/2024/07/14/ws2812b-addressable-rgb-led-with-esp32-c6/
 // Generate true random numbers with ESP32: https://fritzenlab.net/2025/12/06/generate-random-numbers-with-esp32/
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h> // Parsing JSON from OpenWeatherMap

#define lm35_PIN 4 // Use GPIO 4 (A4)

#include <Adafruit_NeoPixel.h>      
#define D_in 3  
#define qtdeLeds 6
Adafruit_NeoPixel pixels(qtdeLeds, D_in);

#include <esp_system.h> // Required for esp_random()

#include <WebServer.h>
#include <Preferences.h>

WebServer server(80);
Preferences preferences;

String newSSID = "";
String newPassword = "";

const char* AP_NAME = "BinaryThermometer";

// 20 predefined RGB colors
const uint8_t colorPalette[20][3] = {
  {255,   0,   0},   // Red
  {0,   255,   0},   // Green
  {0,     0, 255},   // Blue
  {255, 255,   0},   // Yellow
  {0,   255, 255},   // Cyan
  {255,   0, 255},   // Magenta
  {255, 165,   0},   // Orange
  {128,   0, 128},   // Purple
  {255, 105, 180},   // Pink
  {50,  205,  50},   // Lime
  {0,   128, 128},   // Teal
  {0,     0, 128},   // Navy
  {128,   0,   0},   // Maroon
  {128, 128,   0},   // Olive
  {139,  69,  19},   // Brown
  {255, 215,   0},   // Gold
  {135, 206, 235},   // Sky Blue
  {138,  43, 226},   // Violet
  {255, 127,  80},   // Coral
  {128, 128, 128}    // Gray
};


float temp = 0;
unsigned long updateTimer = 0;
bool gotTemperature = false;
int intTemp= 0;
int bitsToTurnON[6]= {0}; // Here lives the information of which LEDs WS2812b will turn ON at any given time
int bitsConverted[6]= {0};
uint32_t red, green, blue= 0;
bool firstPass= true;
int displayTemp = 0;
unsigned long updateColor = 0;
const char* ssid = "";
const char* password = "";
String apiKey = "";
String city = "";
String countryCode   = "BR"; 
float latitude = ; // Do XX.XX (shorter than the full position)
float longitude = ; // Do XX.XX (shorter than the full position)


void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  
  loadWiFiCredentials();
  if (newSSID.length() > 0) {
    WiFi.begin(newSSID.c_str(),
               newPassword.c_str());
    int timeout = 0;
    while (WiFi.status() != WL_CONNECTED &&
           timeout < 20) {
      delay(500);
      Serial.print(".");
      timeout++;
    }
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nNo valid Wi-Fi");
    startConfigPortal();
  }
  Serial.println("\nConnected");
  pinMode(D_in, OUTPUT);
  pixels.begin();
  updateTimer = millis();
}

void loop() {  
  displayTemp = readTemperature();
  // Change color every 5 minutes
  if (millis() - updateColor >= 300000) {
    updateColor = millis();
    getRandomColor();
    turnLEDsON(displayTemp);
  }  
}

bool getTemperatureOnline() {

  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }
  HTTPClient http;
  int httpResponseCode;
  // ==========================
  // Open-Meteo (fallback)
  // ==========================
  String meteoURL =
  "https://api.open-meteo.com/v1/forecast?latitude=" +
  String(latitude, 4) +
  "&longitude=" +
  String(longitude, 4) +
  "&current=temperature";

  http.begin(meteoURL);
  httpResponseCode = http.GET();
  if (httpResponseCode == HTTP_CODE_OK) {
    String payload = http.getString();
    DynamicJsonDocument doc(1024);
    if (deserializeJson(doc, payload) == DeserializationError::Ok) {
      temp = round(doc["current"]["temperature"].as<float>());
      Serial.print("Temperature from Open-Meteo: ");
      Serial.println(temp);
      http.end();
      return true;
    }
  }
  http.end();
  Serial.println("Open-Meteo failed.");
  // ==========================
  // OpenWeatherMap (primary)
  // ==========================
  String serverPath =
      "http://api.openweathermap.org/data/2.5/weather?q=" +
      city + "," + countryCode +
      "&APPID=" + apiKey +
      "&units=metric";

  http.begin(serverPath);
  httpResponseCode = http.GET();
  if (httpResponseCode == HTTP_CODE_OK) {
    String payload = http.getString();
    DynamicJsonDocument doc(1024);
    if (deserializeJson(doc, payload) == DeserializationError::Ok) {
      temp = round(doc["main"]["temp"].as<float>());
      Serial.print("Temperature from OpenWeatherMap: ");
      Serial.println(temp);
      http.end();
      return true;
    }
  }

  http.end();
  Serial.println("OpenWeatherMap failed.");  
  return false;
}

void getTemperatureOffline() {
  float sumSensor = 0;
  // Reduced delay from 5000ms to 50ms so the serial monitor actually responds
  for (int i = 0; i < 10; i++) {
    sumSensor += analogRead(lm35_PIN);
    delay(50); 
  }  
  float averageADC = sumSensor / 10.0;
  // ESP32 LM35 Calculation: (ADC_Value * Reference_Voltage / Max_ADC_Steps) / 10mv per degree
  float milliVolts = (averageADC * 3300.0) / 4095.0;
  temp = round(milliVolts / 10.0) - 4;  
}
int readTemperature() {
  if (millis() - updateTimer >= 900000 || firstPass == true) {
    updateTimer = millis();
    ensureWiFi();
    if (!getTemperatureOnline()) {
      Serial.println("Online failed. Switching to LM35...");
      getTemperatureOffline();
    }
    intTemp = int(temp);
    Serial.print("Temperature: ");
    Serial.println(intTemp);
    getRandomColor();
    turnLEDsON(intTemp);
    firstPass = false;
  }

  return intTemp;
}
void convertToBinary(int value, int bitsConverted[]) {
  for (int led = 0; led < qtdeLeds; led++) {
    int bitIndex = (qtdeLeds - 1) - led;  // MSB on LED 0
    bitsConverted[led] = bitRead(value, bitIndex);
  }
  // Debug print (MSB → LSB)
  String binaryString = "";
  for (int i = 0; i < qtdeLeds; i++) {
    binaryString += String(bitsConverted[i]);    
  }  
  Serial.println(binaryString);
}

void turnLEDsON(int tempToConvert) {
  convertToBinary(tempToConvert, bitsToTurnON);
  pixels.clear();
  for (int i = 0; i < 6; i++) {
    if (bitsToTurnON[i] == 1) {
      pixels.setPixelColor(i, pixels.Color(red, green, blue));
    }
  }
  pixels.show();
}

void getRandomColor() {
  int idx = -1;

  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;

    http.setConnectTimeout(3000);
    http.setTimeout(3000);
    http.begin("https://aisenseapi.com/services/v1/random_number/0/19");
    int httpResponseCode = http.GET();
    if (httpResponseCode == HTTP_CODE_OK) {
      String payload = http.getString();
      DynamicJsonDocument doc(128);
      DeserializationError error = deserializeJson(doc, payload);
      if (!error && doc["random_number"].is<int>()) {
        int apiNumber = doc["random_number"].as<int>();
        if (apiNumber >= 0 && apiNumber <= 19) {
          idx = apiNumber;
          Serial.print("API color index AisenseAPI: ");
          Serial.println(idx);
        }
      }
    }else{
      http.begin("https://www.random.org/integers/?num=1&min=0&max=19&col=1&base=10&format=plain&rnd=new");
      httpResponseCode = http.GET();
      if (httpResponseCode == HTTP_CODE_OK) {
        String payload = http.getString();
        idx = payload.toInt();
        Serial.print("API color index RANDOM.ORG: ");
        Serial.println(idx);
      }
        
      
    }

    http.end();
  }

  // Fallback only if the API request or response failed.
  if (idx == -1) {
    idx = randomRange(0, 20);
    Serial.print("Local random color index: ");
    Serial.println(idx);
  }

  red   = colorPalette[idx][0];
  green = colorPalette[idx][1];
  blue  = colorPalette[idx][2];
}


// Returns a random number in the range [0, bound)
// Avoids modulo bias using rejection sampling
uint32_t randomBounded(uint32_t bound) {
  if (bound == 0) return 0;  // avoid division by zero

  uint32_t x;
  uint32_t limit = UINT32_MAX - (UINT32_MAX % bound);

  do {
    x = esp_random();
  } while (x >= limit);  // Retry until unbiased

  return x % bound;
}

// Returns a random number in the range [minVal, maxVal)
uint32_t randomRange(uint32_t minVal, uint32_t maxVal) {
  if (maxVal <= minVal) return minVal;  
  return minVal + randomBounded(maxVal - minVal);
}
bool ensureWiFi() {
  const int maxAttempts = 10;
  if (WiFi.status() == WL_CONNECTED) {
    return true;
  }
  Serial.println("WiFi disconnected");
  WiFi.disconnect(true);
  WiFi.begin(newSSID.c_str(), newPassword.c_str());
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED &&
         attempts < maxAttempts) {
    delay(2000);
    attempts++;
    Serial.print("Reconnect attempt ");
    Serial.println(attempts);
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi reconnected");
    return true;
  }

  Serial.println("Failed after 10 attempts");
  Serial.println("Opening setup portal");
  startConfigPortal();
  return false;
}
void loadWiFiCredentials() {
  preferences.begin("wifi", true);

  String storedSSID = preferences.getString("ssid", "");
  String storedPASS = preferences.getString("pass", "");

  preferences.end();

  if (storedSSID.length() > 0) {
    newSSID = storedSSID;
    newPassword = storedPASS;
  }
}
void saveWiFiCredentials(String ssid, String pass) {

  preferences.begin("wifi", false);

  preferences.putString("ssid", ssid);
  preferences.putString("pass", pass);

  preferences.end();
}
String buildNetworkList() {

  String options = "";

  int n = WiFi.scanNetworks();

  for (int i = 0; i < n; i++) {

    options += "<option value='";
    options += WiFi.SSID(i);
    options += "'>";
    options += WiFi.SSID(i);
    options += " (";
    options += String(WiFi.RSSI(i));
    options += " dBm)";
    options += "</option>";
  }

  return options;
}
void handleRoot() {

  String html;

  html += "<!DOCTYPE html>";
  html += "<html>";
  html += "<head>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<title>WiFi Setup</title>";
  html += "</head>";
  html += "<body>";

  html += "<h2>Binary Thermometer</h2>";

  html += "<form action='/save' method='POST'>";

  html += "<label>Network:</label><br>";
  html += "<select name='ssid'>";
  html += buildNetworkList();
  html += "</select><br><br>";

  html += "<label>Password:</label><br>";
  html += "<input type='password' name='password'><br><br>";

  html += "<input type='submit' value='Save'>";

  html += "</form>";
  html += "</body></html>";

  server.send(200, "text/html", html);
}
void handleSave() {

  String ssid = server.arg("ssid");
  String pass = server.arg("password");

  saveWiFiCredentials(ssid, pass);

  String html =
    "<html><body>"
    "<h3>Credentials saved!</h3>"
    "<p>Rebooting...</p>"
    "</body></html>";

  server.send(200, "text/html", html);
  delay(2000);
  ESP.restart();
}
void startConfigPortal() {

  Serial.println("\nStarting configuration AP...");
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_NAME);
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
  Serial.println("Portal running");
  while (true) {
    server.handleClient();
    delay(10);
  }
}