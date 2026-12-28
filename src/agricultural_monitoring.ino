#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
// ---------------- Pin assignments ----------------
#define DHT_PIN 2
#define DHT_TYPE DHT22 // change to DHT22 if used
#define SOIL_PWR_PIN 6
#define LEVEL_PWR_PIN 7
#define RAIN_PWR_PIN 8
#define SOIL_PIN A0
#define LEVEL_PIN A1
#define RAIN_PIN A2
// ---------------- Calibration values (Section 13.3) ----------------
const int SOIL_DRY = 1010; // probe in dry soil
const int SOIL_WET = 380; // probe in water / saturated soil
const int LEVEL_EMPTY = 10; // water level board dry
const int LEVEL_FULL = 560; // board under water up to the full mark
const int RAIN_DRY = 1015; // rain plate dry
const int RAIN_WET = 350; // rain plate covered with water
// ---------------- Common thresholds ----------------
const int TANK_LOW_PCT = 20; // below this the tank must be refilled
const int RAIN_PCT = 30; // above this, rain is reported
// ---------------- Timing ----------------
const unsigned long SENSE_INTERVAL = 2000; // ms between sensing cycles
const unsigned long DISPLAY_INTERVAL = 3000; // ms between LCD screens
const int SAMPLES = 10; // samples averaged per reading
const int SETTLE_MS = 20; // wait after powering a sensor
// ---------------- Crop table (Section 12.2) ----------------
struct Crop {
const char* name;
int soilMin, soilMax; // soil moisture band, %
int tempMin, tempMax; // temperature band, deg C
int humMax; // maximum humidity, % RH
};
const Crop crops[] = {
// name soilMin soilMax tempMin tempMax humMax
{"Tomato", 40, 70, 18, 32, 80},
{"Paddy", 70, 95, 20, 35, 90},
{"Wheat", 35, 65, 10, 26, 75},
{"Groundnut", 30, 60, 20, 33, 80}
};
const int NUM_CROPS = sizeof(crops) / sizeof(crops[0]);
int cropIndex = 0; // 0 Tomato, 1 Paddy, 2 Wheat, 3 Groundnut
// ---------------- Objects ----------------
LiquidCrystal_I2C lcd(0x27, 16, 2); // use 0x3F if 0x27 does not work
DHT dht(DHT_PIN, DHT_TYPE);
// ---------------- Readings and advice ----------------
int soilPct = 0, levelPct = 0, rainPct = 0;
bool raining = false;
float tempC = 0, humidity = 0;
bool dhtOk = false;
const char* advice1 = "Starting...";
const char* advice2 = "";
unsigned long lastSense = 0, lastDisplay = 0;
byte screen = 0;
// Power a sensor, average SAMPLES readings, switch it off again
int readAveraged(int pwrPin, int analogPin) {
digitalWrite(pwrPin, HIGH);
delay(SETTLE_MS);
long sum = 0;
for (int i = 0; i < SAMPLES; i++) {
sum += analogRead(analogPin);
delay(2);
}
digitalWrite(pwrPin, LOW);
return sum / SAMPLES;
}
// Convert a raw value to 0-100 % between two calibration points
int toPercent(int raw, int zeroPoint, int fullPoint) {
return constrain(map(raw, zeroPoint, fullPoint, 0, 100), 0, 100);
}
void readSensors() {
int soilRaw = readAveraged(SOIL_PWR_PIN, SOIL_PIN);
int levelRaw = readAveraged(LEVEL_PWR_PIN, LEVEL_PIN);
int rainRaw = readAveraged(RAIN_PWR_PIN, RAIN_PIN);
soilPct = toPercent(soilRaw, SOIL_DRY, SOIL_WET);
levelPct = toPercent(levelRaw, LEVEL_EMPTY, LEVEL_FULL);
rainPct = toPercent(rainRaw, RAIN_DRY, RAIN_WET);
raining = (rainPct > RAIN_PCT);
humidity = dht.readHumidity();
tempC = dht.readTemperature();
dhtOk = !(isnan(humidity) || isnan(tempC));
}
// Rule-based decision: the first true rule gives the advice
void decide() {
const Crop &c = crops[cropIndex];
if (levelPct < TANK_LOW_PCT) { advice1 = "TANK LOW"; advice2 = "Refill the tank"; }
else if (raining) { advice1 = "RAIN DETECTED"; advice2 = "Skip irrigation"; }
else if (soilPct < c.soilMin) { advice1 = "SOIL DRY"; advice2 = "Irrigate now"; }
else if (soilPct > c.soilMax) { advice1 = "SOIL WET"; advice2 = "Do not irrigate"; }
else if (!dhtOk) { advice1 = "TEMP SENSOR"; advice2 = "Check DHT11"; }
else if (tempC > c.tempMax) { advice1 = "TOO HOT"; advice2 = "Shade/mulch crop"; }
else if (tempC < c.tempMin) { advice1 = "TOO COLD"; advice2 = "Protect crop"; }
else if (humidity > c.humMax) { advice1 = "HIGH HUMIDITY"; advice2 = "Watch for fungus"; }
else { advice1 = "ALL NORMAL"; advice2 = "No action needed"; }
}
void printSerial() {
Serial.print(F("Crop=")); Serial.print(crops[cropIndex].name);
Serial.print(F(" Soil=")); Serial.print(soilPct); Serial.print(F("%"));
Serial.print(F(" Tank=")); Serial.print(levelPct); Serial.print(F("%"));
Serial.print(F(" Rain=")); Serial.print(rainPct);
Serial.print(raining ? F("%(Y)") : F("%(N)"));
if (dhtOk) {
Serial.print(F(" Temp=")); Serial.print(tempC, 1); Serial.print(F("C"));
Serial.print(F(" Hum=")); Serial.print(humidity, 0); Serial.print(F("%"));
} else {
Serial.print(F(" Temp=-- Hum=--"));
}
Serial.print(F(" -> ")); Serial.print(advice1);
Serial.print(F(": ")); Serial.println(advice2);
}
void showScreen() {
char line[17]; // 16 characters + end marker
const Crop &c = crops[cropIndex];
lcd.clear();
if (screen == 0) { // screen 1: readings
snprintf(line, sizeof(line), "SM:%3d%% Tk:%3d%%", soilPct, levelPct);
lcd.setCursor(0, 0); lcd.print(line);
if (dhtOk)
snprintf(line, sizeof(line), "T:%dC H:%d%% R:%c",
(int)round(tempC), (int)round(humidity), raining ? 'Y' : 'N');
else
snprintf(line, sizeof(line), "T:-- H:-- R:%c", raining ? 'Y' : 'N');
lcd.setCursor(0, 1); lcd.print(line);
} else if (screen == 1) { // screen 2: advisory
lcd.setCursor(0, 0); lcd.print(advice1);
lcd.setCursor(0, 1); lcd.print(advice2);
} else { // screen 3: crop and thresholds
snprintf(line, sizeof(line), "Crop: %s", c.name);
lcd.setCursor(0, 0); lcd.print(line);
snprintf(line, sizeof(line), "SM %d-%d%% T%d-%d",
c.soilMin, c.soilMax, c.tempMin, c.tempMax);
lcd.setCursor(0, 1); lcd.print(line);
}
screen = (screen + 1) % 3;
}
// Type 1-4 in the Serial Monitor to change the crop
void checkSerial() {
while (Serial.available() > 0) {
char ch = Serial.read();
if (ch >= '1' && ch < '1' + NUM_CROPS) {
cropIndex = ch - '1';
Serial.print(F("Crop changed to "));
Serial.println(crops[cropIndex].name);
decide();
}
}
}
void setup() {
Serial.begin(9600);
pinMode(SOIL_PWR_PIN, OUTPUT); digitalWrite(SOIL_PWR_PIN, LOW);
pinMode(LEVEL_PWR_PIN, OUTPUT); digitalWrite(LEVEL_PWR_PIN, LOW);
pinMode(RAIN_PWR_PIN, OUTPUT); digitalWrite(RAIN_PWR_PIN, LOW);
dht.begin();
lcd.init();
lcd.backlight();
lcd.setCursor(0, 0); lcd.print("Agri Monitor");
lcd.setCursor(0, 1); lcd.print("Crop: "); lcd.print(crops[cropIndex].name);
Serial.println(F("Agricultural Monitoring and Decision Support System"));
Serial.println(F("Type 1=Tomato 2=Paddy 3=Wheat 4=Groundnut to change crop"));
delay(2000); // welcome screen; also lets the DHT11 settle
readSensors();
decide();
printSerial();
lastSense = lastDisplay = millis();
showScreen();
}
void loop() {
checkSerial();
unsigned long now = millis();
if (now - lastSense >= SENSE_INTERVAL) { // sensing cycle every 2 s
lastSense = now;
readSensors();
decide();
printSerial();
}
if (now - lastDisplay >= DISPLAY_INTERVAL) { // next LCD screen every 3 s
lastDisplay = now;
showScreen();
}
}

