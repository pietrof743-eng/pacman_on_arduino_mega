/*
  PAC-MAN para Arduino Mega 2560 + TFT shield 2.4"/2.8"
  (ILI9341 e similares, via MCUFRIEND_kbv)
  + joystick analogico com botao.

  Bibliotecas:
    - Adafruit GFX Library
    - MCUFRIEND_kbv

  Joystick:
    VRx -> A8
    VRy -> A9
    SW  -> A10
    +5V -> 5V
    GND -> GND

  Se os eixos ficarem trocados/invertidos, ajuste:
    SWAP_XY, INVERT_X, INVERT_Y
*/

#include <Adafruit_GFX.h>
#include <MCUFRIEND_kbv.h>
#include <avr/pgmspace.h>

MCUFRIEND_kbv tft;

// ===================== JOYSTICK =====================
const uint8_t PIN_JOY_X  = A8;
const uint8_t PIN_JOY_Y  = A9;
const uint8_t PIN_JOY_SW = A10;

const bool SWAP_XY  = false;
const bool INVERT_X = true;
const bool INVERT_Y = false;
const int  DEADZONE = 250;

// ===================== CORES =====================
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_YELLOW  0xFFE0
#define C_WALL    0x1C9F
#define C_DOOR    0xFDDF
#define C_DOT     0xFEB5
#define C_FRIGHT  0x001F
#define C_RED     0xF800
#define C_PINK    0xFDDF
#define C_CYAN    0x07FF
#define C_ORANGE  0xFDCA

// ===================== MAPA =====================
const uint8_t TS = 12;
const uint8_t COLS = 19;
const uint8_t ROWS = 21;
const uint8_t OX = 6;
const uint8_t OY = 24;
const uint8_t TUNNEL_ROW = 9;

const char MAZE[ROWS][COLS + 1] PROGMEM = {
  "###################",
  "#........#........#",
  "#o##.###.#.###.##o#",
  "#.................#",
  "#.##.#.#####.#.##.#",
  "#....#...#...#....#",
  "####.###.#.###.####",
  "####.#       #.####",
  "####.# ##-## #.####",
  "       #GGG#       ",
  "####.# ##### #.####",
  "####.#       #.####",
  "####.###.#.###.####",
  "#........#........#",
  "#.##.###.#.###.##.#",
  "#o.#.....P.....#.o#",
  "#.##.#.#####.#.##.#",
  "#....#...#...#....#",
  "#.######.#.######.#",
  "#.................#",
  "###################"
};

char maze[ROWS][COLS];

const int8_t DX[4] = { 1, 0, -1, 0 };
const int8_t DY[4] = { 0, 1, 0, -1 };

// ===================== ESTADO =====================
const uint16_t FRAME_MS = 28;

int16_t px, py, pox, poy;
int8_t pdir, want, face;

uint32_t score = 0, hiScore = 0;
uint8_t lives = 3, level = 1;
int16_t dots = 0;
uint16_t frame = 0;
uint16_t frightFrames = 0;
uint8_t combo = 0;
bool scoreDirty = true;

struct Ghost {
  int16_t x, y, ox, oy;
  int8_t dir;
  uint8_t spd;
  uint16_t wait;
  bool fright;
  bool inHouse;
  uint16_t color;
  uint8_t type;
};

Ghost gh[4];

const uint16_t ghostColor[4] = {
  C_RED, C_PINK, C_CYAN, C_ORANGE
};

// Blinky, Pinky, Inky, Clyde
const uint8_t spawnCol[4] = { 9, 9, 9, 9 };
const uint16_t ghostWait[4] = { 0, 30, 90, 180 };

// Cantos scatter adaptados ao seu mapa
const int8_t scatterCol[4] = { 17, 1, 17, 1 };
const int8_t scatterRow[4] = { 0, 0, 19, 19 };

// Ciclo scatter/chase em frames de 28 ms
// 7s, 20s, 7s, 20s, 5s, 20s, 5s, chase eterno
const uint16_t MODE_SCHEDULE[8] PROGMEM = {
  250, 714, 250, 714, 178, 714, 178, 0
};

bool scatterMode = true;
uint8_t modeIndex = 0;
uint16_t modeTimer = 250;

enum Result {
  R_DIED,
  R_CLEARED
};

// ===================== JOYSTICK =====================
int8_t readDir() {
  int x = (int)analogRead(PIN_JOY_X) - 512;
  int y = (int)analogRead(PIN_JOY_Y) - 512;

  if (SWAP_XY) {
    int t = x;
    x = y;
    y = t;
  }

  if (INVERT_X) x = -x;
  if (INVERT_Y) y = -y;

  if (abs(x) < DEADZONE && abs(y) < DEADZONE) return -1;

  if (abs(x) > abs(y)) return (x > 0) ? 0 : 2;
  return (y > 0) ? 1 : 3;
}

// ===================== MAPA =====================
bool isOpen(int c, int r) {
  if (c < 0 || c >= COLS) return r == TUNNEL_ROW;
  if (r < 0 || r >= ROWS) return false;

  char t = maze[r][c];
  return t != '#' && t != '-';
}

bool canMove(int c, int r, int d) {
  return isOpen(c + DX[d], r + DY[d]);
}

bool isWallAt(int c, int r) {
  if (c < 0 || c >= COLS || r < 0 || r >= ROWS) return false;
  return maze[r][c] == '#';
}

void drawWall(int c, int r) {
  int x = OX + c * TS;
  int y = OY + r * TS;

  tft.fillRect(x, y, TS, TS, C_BLACK);
  tft.fillRect(x + 4, y + 4, 4, 4, C_WALL);

  if (isWallAt(c - 1, r)) tft.fillRect(x, y + 4, 4, 4, C_WALL);
  if (isWallAt(c + 1, r)) tft.fillRect(x + 8, y + 4, 4, 4, C_WALL);
  if (isWallAt(c, r - 1)) tft.fillRect(x + 4, y, 4, 4, C_WALL);
  if (isWallAt(c, r + 1)) tft.fillRect(x + 4, y + 8, 4, 4, C_WALL);
}

void drawTile(int c, int r) {
  char t = maze[r][c];

  if (t == '#') {
    drawWall(c, r);
    return;
  }

  int x = OX + c * TS;
  int y = OY + r * TS;

  tft.fillRect(x, y, TS, TS, C_BLACK);

  if (t == '-') {
    tft.fillRect(x, y + 5, TS, 2, C_DOOR);
  } else if (t == '.') {
    tft.fillRect(x + 5, y + 5, 2, 2, C_DOT);
  } else if (t == 'o') {
    tft.fillCircle(x + 6, y + 6, 3, C_DOT);
  }
}

void eraseAt(int x, int y) {
  int c0 = x / TS;
  int r0 = y / TS;
  int c1 = (x + TS - 1) / TS;
  int r1 = (y + TS - 1) / TS;

  if (c1 >= COLS) c1 = COLS - 1;
  if (r1 >= ROWS) r1 = ROWS - 1;

  for (int r = r0; r <= r1; r++) {
    for (int c = c0; c <= c1; c++) {
      drawTile(c, r);
    }
  }
}

void printScore(uint32_t v) {
  char b[7];

  for (int i = 5; i >= 0; i--) {
    b[i] = '0' + (v % 10);
    v /= 10;
  }

  b[6] = 0;
  tft.print(b);
}

void drawScore() {
  tft.setTextSize(2);
  tft.setTextColor(C_WHITE, C_BLACK);
  tft.setCursor(6, 4);
  tft.print(F("SCORE "));
  printScore(score);

  tft.setCursor(180, 4);
  tft.print(F("L"));
  tft.print(level);
  tft.print(F(" "));

  scoreDirty = false;
}

void drawLives() {
  int y = OY + ROWS * TS + 16;

  tft.fillRect(0, y - 9, 240, 18, C_BLACK);

  for (uint8_t i = 0; i < lives; i++) {
    int cx = 16 + i * 18;

    tft.fillCircle(cx, y, 6, C_YELLOW);
    tft.fillTriangle(cx, y, cx + 7, y - 4, cx + 7, y + 4, C_BLACK);
  }
}

void drawField() {
  tft.fillScreen(C_BLACK);

  for (int r = 0; r < ROWS; r++) {
    for (int c = 0; c < COLS; c++) {
      drawTile(c, r);
    }
  }

  drawScore();
  drawLives();
}

void loadMaze() {
  dots = 0;

  for (int r = 0; r < ROWS; r++) {
    memcpy_P(maze[r], MAZE[r], COLS);

    for (int c = 0; c < COLS; c++) {
      char t = maze[r][c];

      if (t == 'G' || t == 'P') {
        maze[r][c] = ' ';
      } else if (t == '.' || t == 'o') {
        dots++;
      }
    }
  }
}

// ===================== SPRITES =====================
void drawPac() {
  int x = OX + px;
  int y = OY + py;
  int cx = x + 6;
  int cy = y + 6;

  tft.fillCircle(cx, cy, 5, C_YELLOW);

  bool open = (pdir >= 0) && ((frame / 3) & 1);

  if (open) {
    switch (face) {
      case 0:
        tft.fillTriangle(cx, cy, cx + 6, cy - 4, cx + 6, cy + 4, C_BLACK);
        break;

      case 1:
        tft.fillTriangle(cx, cy, cx - 4, cy + 6, cx + 4, cy + 6, C_BLACK);
        break;

      case 2:
        tft.fillTriangle(cx, cy, cx - 6, cy - 4, cx - 6, cy + 4, C_BLACK);
        break;

      case 3:
        tft.fillTriangle(cx, cy, cx - 4, cy - 6, cx + 4, cy - 6, C_BLACK);
        break;
    }
  }
}

void drawGhost(const Ghost &g) {
  int x = OX + g.x;
  int y = OY + g.y;
  uint16_t col = g.color;

  if (g.fright) {
    col = C_FRIGHT;

    if (frightFrames < 60 && ((frame / 5) & 1)) {
      col = C_WHITE;
    }
  }

  tft.fillCircle(x + 6, y + 5, 5, col);
  tft.fillRect(x + 1, y + 5, 11, 6, col);
  tft.fillRect(x + 4, y + 10, 2, 2, C_BLACK);
  tft.fillRect(x + 7, y + 10, 2, 2, C_BLACK);

  if (g.fright) {
    tft.fillRect(x + 3, y + 4, 2, 2, C_WHITE);
    tft.fillRect(x + 7, y + 4, 2, 2, C_WHITE);
  } else {
    tft.fillRect(x + 2, y + 3, 3, 3, C_WHITE);
    tft.fillRect(x + 7, y + 3, 3, 3, C_WHITE);

    int ex = (g.dir >= 0) ? DX[g.dir] : 0;
    int ey = (g.dir >= 0) ? DY[g.dir] : 0;

    tft.fillRect(x + 3 + ex, y + 4 + ey, 1, 1, C_FRIGHT);
    tft.fillRect(x + 8 + ex, y + 4 + ey, 1, 1, C_FRIGHT);
  }
}

void drawActors() {
  for (uint8_t i = 0; i < 4; i++) {
    drawGhost(gh[i]);
  }

  drawPac();
}

// ===================== IA DOS FANTASMAS =====================
uint16_t frightTimeFrames() {
  long ms = 8000L - 900L * (level - 1);

  if (ms < 2000) ms = 2000;

  return (uint16_t)(ms / FRAME_MS);
}

void startFright() {
  frightFrames = frightTimeFrames();
  combo = 0;

  for (uint8_t i = 0; i < 4; i++) {
    if (!gh[i].fright) {
      gh[i].fright = true;

      if (gh[i].dir >= 0) {
        gh[i].dir = (gh[i].dir + 2) % 4;
      }
    }
  }
}

void updateGhostMode() {
  if (frightFrames > 0) return;

  if (modeTimer > 0) {
    modeTimer--;
    return;
  }

  uint16_t next = pgm_read_word(&MODE_SCHEDULE[modeIndex]);

  if (next == 0) {
    scatterMode = false;
    return;
  }

  scatterMode = !scatterMode;
  modeIndex++;
  modeTimer = next;

  for (uint8_t i = 0; i < 4; i++) {
    if (!gh[i].fright && gh[i].dir >= 0) {
      gh[i].dir = (gh[i].dir + 2) % 4;
    }
  }
}

void ghostTarget(const Ghost &g, int &tc, int &tr) {
  int pc = (px + TS / 2) / TS;
  int pr = (py + TS / 2) / TS;

  if (scatterMode) {
    tc = scatterCol[g.type];
    tr = scatterRow[g.type];
    return;
  }

  switch (g.type) {

    case 0: // Blinky: persegue Pac-Man
      tc = pc;
      tr = pr;
      break;

    case 1: { // Pinky: 4 tiles a frente
      tc = pc + 4 * DX[face];
      tr = pr + 4 * DY[face];

      if (face == 3) tc -= 4; // bug original ao olhar para cima

      break;
    }

    case 2: { // Inky: vetor de Blinky ate 2 tiles a frente, dobrado
      int mx = pc + 2 * DX[face];
      int my = pr + 2 * DY[face];

      if (face == 3) mx -= 2;

      int bc = gh[0].x / TS;
      int br = gh[0].y / TS;

      tc = mx + (mx - bc);
      tr = my + (my - br);

      break;
    }

    case 3: { // Clyde: persegue se longe, foge se perto
      int gc = g.x / TS;
      int gr = g.y / TS;

      int dc = gc - pc;
      int dr = gr - pr;

      if (dc * dc + dr * dr >= 64) {
        tc = pc;
        tr = pr;
      } else {
        tc = scatterCol[3];
        tr = scatterRow[3];
      }

      break;
    }
  }
}

void moveGhost(Ghost &g) {
  if (g.wait > 0) {
    g.wait--;
    return;
  }

  if (g.x % TS == 0 && g.y % TS == 0) {
    g.spd = g.fright ? 1 : 2;

    int c = g.x / TS;
    int r = g.y / TS;
    int rev = (g.dir + 2) % 4;

    int tc, tr;
    ghostTarget(g, tc, tr);

    int best = -1;
    long bestD = 0;

    for (int d = 0; d < 4; d++) {
      if (d == rev) continue;
      if (!canMove(c, r, d)) continue;

      long dd;

      if (g.fright) {
        dd = random(1000);
      } else {
        long dc = (c + DX[d]) - tc;
        long dr = (r + DY[d]) - tr;
        dd = dc * dc + dr * dr;
      }

      if (best < 0 || dd < bestD) {
        best = d;
        bestD = dd;
      }
    }

    if (best < 0) best = rev;

    g.dir = best;

    int nc = c + DX[g.dir];

    if (nc < 0) {
      g.x = (COLS - 1) * TS;
    } else if (nc >= COLS) {
      g.x = 0;
    }
  }

  g.x += DX[g.dir] * g.spd;
  g.y += DY[g.dir] * g.spd;
}

// ===================== PAC-MAN =====================
void resetActors() {
  px = 9 * TS;
  py = 15 * TS;
  pox = px;
  poy = py;

  pdir = -1;
  want = -1;
  face = 0;

  frightFrames = 0;
  combo = 0;

  scatterMode = true;
  modeIndex = 0;
  modeTimer = pgm_read_word(&MODE_SCHEDULE[0]);

  for (uint8_t i = 0; i < 4; i++) {
    gh[i].x = spawnCol[i] * TS;
    gh[i].y = 7 * TS;
    gh[i].ox = gh[i].x;
    gh[i].oy = gh[i].y;

    gh[i].dir = 2;
    gh[i].spd = 2;
    gh[i].wait = ghostWait[i];
    gh[i].fright = false;
    gh[i].inHouse = (i > 0);
    gh[i].color = ghostColor[i];
    gh[i].type = i;
  }
}

void movePac() {
  if (pdir >= 0 && want >= 0 && want == (pdir + 2) % 4) {
    pdir = want;
  }

  if (px % TS == 0 && py % TS == 0) {
    int c = px / TS;
    int r = py / TS;

    char t = maze[r][c];

    if (t == '.') {
      maze[r][c] = ' ';
      dots--;
      score += 10;
      scoreDirty = true;

    } else if (t == 'o') {
      maze[r][c] = ' ';
      dots--;
      score += 50;
      scoreDirty = true;

      startFright();
    }

    if (want >= 0 && canMove(c, r, want)) {
      pdir = want;

    } else if (pdir >= 0 && !canMove(c, r, pdir)) {
      pdir = -1;
    }

    if (pdir >= 0) {
      int nc = c + DX[pdir];

      if (nc < 0) {
        px = (COLS - 1) * TS;
      } else if (nc >= COLS) {
        px = 0;
      }
    }
  }

  if (pdir >= 0) {
    px += DX[pdir] * 2;
    py += DY[pdir] * 2;
    face = pdir;
  }
}

bool collide() {
  for (uint8_t i = 0; i < 4; i++) {
    Ghost &g = gh[i];

    if (abs(g.x - px) < 9 && abs(g.y - py) < 9) {

      if (g.fright) {
        if (combo < 4) combo++;

        score += 100UL << combo;
        scoreDirty = true;

        g.fright = false;
        g.x = spawnCol[i] * TS;
        g.y = 7 * TS;
        g.dir = 2;
        g.spd = 2;
        g.wait = 45;
        g.inHouse = true;

      } else {
        return true;
      }
    }
  }

  return false;
}

// ===================== RENDER =====================
void render() {
  if (pox != px || poy != py) {
    eraseAt(pox, poy);
  }

  for (uint8_t i = 0; i < 4; i++) {
    if (gh[i].ox != gh[i].x || gh[i].oy != gh[i].y) {
      eraseAt(gh[i].ox, gh[i].oy);
    }
  }

  for (uint8_t i = 0; i < 4; i++) {
    drawGhost(gh[i]);
  }

  drawPac();

  if (scoreDirty) {
    drawScore();
  }
}

Result playRound() {
  uint32_t last = millis();

  while (true) {
    uint32_t now = millis();

    if (now - last < FRAME_MS) continue;

    last = now;
    frame++;

    pox = px;
    poy = py;

    for (uint8_t i = 0; i < 4; i++) {
      gh[i].ox = gh[i].x;
      gh[i].oy = gh[i].y;
    }

    int8_t d = readDir();

    if (d >= 0) want = d;

    updateGhostMode();

    movePac();

    for (uint8_t i = 0; i < 4; i++) {
      moveGhost(gh[i]);
    }

    if (collide()) return R_DIED;

    render();

    if (dots <= 0) return R_CLEARED;

    if (frightFrames > 0) {
      if (--frightFrames == 0) {
        for (uint8_t i = 0; i < 4; i++) {
          gh[i].fright = false;
        }

        combo = 0;
      }
    }
  }
}

// ===================== TELAS =====================
void showReady() {
  tft.setTextSize(2);
  tft.setTextColor(C_YELLOW, C_BLACK);
  tft.setCursor(OX + (COLS * TS - 72) / 2, OY + 11 * TS - 2);
  tft.print(F("READY!"));

  delay(1500);

  for (int r = 10; r <= 12; r++) {
    for (int c = 0; c < COLS; c++) {
      drawTile(c, r);
    }
  }

  drawActors();
}

void startRound() {
  resetActors();
  drawField();
  drawActors();
  showReady();
}

void dieAnim() {
  int x = OX + px;
  int y = OY + py;

  delay(500);

  for (int r = 5; r >= 0; r--) {
    tft.fillRect(x, y, TS, TS, C_BLACK);

    if (r > 0) {
      tft.fillCircle(x + 6, y + 6, r, C_YELLOW);
    }

    delay(130);
  }

  delay(400);
}

void showTitle() {
  tft.fillScreen(C_BLACK);

  tft.setTextSize(4);
  tft.setTextColor(C_YELLOW);
  tft.setCursor(36, 40);
  tft.print(F("PAC-MAN"));

  tft.fillCircle(90, 150, 28, C_YELLOW);
  tft.fillTriangle(90, 150, 125, 130, 125, 170, C_BLACK);

  for (int i = 0; i < 3; i++) {
    tft.fillCircle(150 + i * 20, 150, 3, C_DOT);
  }

  tft.setTextSize(2);
  tft.setTextColor(C_WHITE);
  tft.setCursor(36, 220);
  tft.print(F("SCORE "));
  printScore(score);

  tft.setCursor(36, 244);
  tft.print(F("HI    "));
  printScore(hiScore);

  tft.setTextColor(C_CYAN);
  tft.setCursor(36, 285);
  tft.print(F("APERTE O BOTAO"));
}

void waitStart() {
  delay(300);

  while (digitalRead(PIN_JOY_SW) != LOW) {
    delay(20);
  }

  delay(250);
}

void gameOver() {
  if (score > hiScore) {
    hiScore = score;
  }

  tft.setTextSize(2);
  tft.setTextColor(C_RED, C_BLACK);
  tft.setCursor(OX + (COLS * TS - 108) / 2, OY + 11 * TS - 2);
  tft.print(F("GAME OVER"));

  delay(3000);
}

// ===================== ARDUINO =====================
void setup() {
  pinMode(PIN_JOY_SW, INPUT_PULLUP);

  uint16_t id = tft.readID();

  if (id == 0xD3D3) {
    id = 0x9486;
  }

  tft.begin(id);
  tft.setRotation(0);

  randomSeed(analogRead(A12));
}

void loop() {
  showTitle();
  waitStart();

  randomSeed(micros());

  score = 0;
  lives = 3;
  level = 1;

  loadMaze();
  startRound();

  while (lives > 0) {
    Result r = playRound();

    if (r == R_DIED) {
      dieAnim();
      lives--;

      if (lives > 0) {
        startRound();
      }

    } else {
      level++;
      delay(800);
      loadMaze();
      startRound();
    }
  }

  gameOver();
}