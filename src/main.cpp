#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64



Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// =======================
// PINOUT
// =======================

#define BTN_A 18
#define BTN_B 19

#define BUZZER 13
#define BUZZER_CHANNEL 0

#define LED_A 16
#define LED_B 17
#define LED_NEUTRAL 5

// =======================
// CONFIG
// =======================

const unsigned long CAPTURE_TIME = 5000;     // 5 segundos
const unsigned long WIN_TIME = 600000;       // 10 minutos

// =======================
// ENUMS
// =======================

enum GameState {
  NEUTRAL,
  TEAM_A,
  TEAM_B,
  GAME_OVER
};

GameState currentOwner = NEUTRAL;

// =======================
// TIMERS
// =======================

unsigned long teamATime = 0;
unsigned long teamBTime = 0;

unsigned long lastUpdate = 0;

// =======================
// CAPTURE SYSTEM
// =======================

bool capturingA = false;
bool capturingB = false;

unsigned long captureStartTime = 0;

// =======================
// AUDIO
// =======================

unsigned long lastBeepTime = 0;
bool beepState = false;

// =======================
// OLED
// =======================

String formatTime(unsigned long ms) {
  unsigned long totalSeconds = ms / 1000;

  int minutes = totalSeconds / 60;
  int seconds = totalSeconds % 60;

  char buffer[10];
  sprintf(buffer, "%02d:%02d", minutes, seconds);

  return String(buffer);
}
// =======================
// FUNCTION PROTOTYPES
// =======================

void handleButtons();
void updateTimers();
void checkVictory();
void updateLeds();
void updateBuzzer();
void updateDisplay();

void successBeep();
void invalidBeep();
// =======================
// SETUP
// =======================

void setup() {

  Serial.begin(115200);

  pinMode(BTN_A, INPUT_PULLUP);
  pinMode(BTN_B, INPUT_PULLUP);

  pinMode(BUZZER, OUTPUT);

  pinMode(LED_A, OUTPUT);
  pinMode(LED_B, OUTPUT);
  pinMode(LED_NEUTRAL, OUTPUT);

  ledcSetup(BUZZER_CHANNEL, 2000, 8);
  ledcAttachPin(BUZZER, BUZZER_CHANNEL);

  Wire.begin(21, 22);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED ERROR");
    while (true);
  }

  display.clearDisplay();
  display.display();

  lastUpdate = millis();
}

// =======================
// MAIN LOOP
// =======================

void loop() {

  handleButtons();

  updateTimers();

  checkVictory();

  updateLeds();

  updateBuzzer();

  updateDisplay();
}

// =======================
// BUTTON LOGIC
// =======================

void handleButtons() {

  bool btnAState = digitalRead(BTN_A) == LOW;
  bool btnBState = digitalRead(BTN_B) == LOW;

  // ===================
  // TEAM A
  // ===================

  if (btnAState && currentOwner != TEAM_A && currentOwner != GAME_OVER) {

    if (!capturingA) {
      capturingA = true;
      capturingB = false;
      captureStartTime = millis();
    }

    if (millis() - captureStartTime >= CAPTURE_TIME) {

      currentOwner = TEAM_A;

      capturingA = false;

      successBeep();
    }

  } else {
    capturingA = false;
  }

  // ===================
  // TEAM B
  // ===================

  if (btnBState && currentOwner != TEAM_B && currentOwner != GAME_OVER) {

    if (!capturingB) {
      capturingB = true;
      capturingA = false;
      captureStartTime = millis();
    }

    if (millis() - captureStartTime >= CAPTURE_TIME) {

      currentOwner = TEAM_B;

      capturingB = false;

      successBeep();
    }

  } else {
    capturingB = false;
  }

  // ===================
  // INVALID HOLD
  // ===================

  if (btnAState && currentOwner == TEAM_A) {
    invalidBeep();
  }

  if (btnBState && currentOwner == TEAM_B) {
    invalidBeep();
  }
}

// =======================
// TIMERS
// =======================

void updateTimers() {

  unsigned long now = millis();

  unsigned long delta = now - lastUpdate;

  lastUpdate = now;

  if (currentOwner == TEAM_A) {
    teamATime += delta;
  }

  if (currentOwner == TEAM_B) {
    teamBTime += delta;
  }
}

// =======================
// WIN CONDITION
// =======================

void checkVictory() {

  if (teamATime >= WIN_TIME) {
    currentOwner = GAME_OVER;
  }

  if (teamBTime >= WIN_TIME) {
    currentOwner = GAME_OVER;
  }
}

// =======================
// LEDS
// =======================

void updateLeds() {

  digitalWrite(LED_A, LOW);
  digitalWrite(LED_B, LOW);
  digitalWrite(LED_NEUTRAL, LOW);

  if (currentOwner == NEUTRAL) {
    digitalWrite(LED_NEUTRAL, HIGH);
  }

  if (currentOwner == TEAM_A) {
    digitalWrite(LED_A, HIGH);
  }

  if (currentOwner == TEAM_B) {
    digitalWrite(LED_B, HIGH);
  }

  // CAPTURE FLASH
  if (capturingA) {
    digitalWrite(LED_A, millis() % 300 < 150);
  }

  if (capturingB) {
    digitalWrite(LED_B, millis() % 300 < 150);
  }
}

// =======================
// BUZZER
// =======================

void updateBuzzer() {

  // Capture beep
 if (capturingA || capturingB) {

    unsigned long now = millis();

    if (beepState && now - lastBeepTime > 100) {

        ledcWriteTone(BUZZER_CHANNEL, 0);

        beepState = false;

        lastBeepTime = now;
    }

    else if (!beepState && now - lastBeepTime > 250) {

        ledcWriteTone(BUZZER_CHANNEL, 2000);

        beepState = true;

        lastBeepTime = now;
    }

    return;
}
  // Victory alarm
  if (currentOwner == GAME_OVER) {

    if (millis() % 1000 < 500) {
      ledcWriteTone(BUZZER_CHANNEL, 1500);
    } else {
      ledcWriteTone(BUZZER_CHANNEL, 800);
    }

    return;
  }

  ledcWriteTone(BUZZER_CHANNEL, 0);
}

void successBeep() {

  ledcWriteTone(BUZZER_CHANNEL, 1200);

  delay(400);

  ledcWriteTone(BUZZER_CHANNEL, 0);
}

void invalidBeep() {

  ledcWriteTone(BUZZER_CHANNEL, 300);

  delay(50);

  ledcWriteTone(BUZZER_CHANNEL, 0);
}

// =======================
// OLED
// =======================

void updateDisplay() {

  display.clearDisplay();

  display.setTextSize(1);
  display.setTextColor(WHITE);

  // STATE

  display.setCursor(0, 0);

  if (currentOwner == NEUTRAL) {
    display.println("PUNTO NEUTRAL");
  }

  if (currentOwner == TEAM_A) {
    display.println("DOMINADO: AZUL");
  }

  if (currentOwner == TEAM_B) {
    display.println("DOMINADO: ROJO");
  }

  if (currentOwner == GAME_OVER) {

    if (teamATime >= WIN_TIME) {
      display.println("AZUL GANA");
    } else {
      display.println("ROJO GANA");
    }
  }

  // TIMERS

  display.setCursor(0, 20);
  display.print("AZUL ");
  display.println(formatTime(teamATime));

  display.setCursor(0, 35);
  display.print("ROJO ");
  display.println(formatTime(teamBTime));

// =======================
  // CAPTURE STATUS + BAR
  // =======================

  if (capturingA || capturingB) {

    int progress = map(
      millis() - captureStartTime,
      0,
      CAPTURE_TIME,
      0,
      100
    );

    progress = constrain(progress, 0, 100);

    // TEXT

    display.setCursor(0, 50);

    if (capturingA) {
      display.print("CAPTURANDO AZUL");
    }

    if (capturingB) {
      display.print("CAPTURANDO ROJO");
    }

    // BAR OUTLINE

    int barX = 0;
    int barY = 58;
    int barWidth = 128;
    int barHeight = 6;

    display.drawRect(barX, barY, barWidth, barHeight, WHITE);

    // FILLED WIDTH

    int filled = map(progress, 0, 100, 0, barWidth - 2);

    // BAR FILL

    display.fillRect(
      barX + 1,
      barY + 1,
      filled,
      barHeight - 2,
      WHITE
    );
  }



  display.display();
}