// main.cpp
// Xonix (SDL2 + SDL2_ttf + SDL2_mixer + SDL2_image) — один файл
// Требуются NuGet: SDL2, SDL2_ttf, SDL2_mixer, SDL2_image
// Кодировка файла: UTF-8

#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_mixer.h>
#include <SDL_image.h>

#include <iostream>
#include <vector>
#include <queue>
#include <fstream>
#include <string>
#include <algorithm>
#include <ctime>
#include <cstdlib>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <locale>

using std::string;
using std::vector;

// ---------------- Константы ----------------
const int  SCREEN_WIDTH = 1200;
const int  SCREEN_HEIGHT = 800;

const int  PLAYER_SIZE = 12;          // квадрат игрока 12×12
const float PLAYER_SPEED = 260.0f;      // базовая скорость (px/s)

const int  TARGET_FPS = 60;

// ---------------- Глобалы ----------------
SDL_Window* gWindow = nullptr;
SDL_Renderer* gRenderer = nullptr;
TTF_Font* gFont = nullptr;
Mix_Music* gMusic = nullptr;
Mix_Chunk* gSndCapture = nullptr;
SDL_Texture* gMenuBG = nullptr;

// ---------------- Состояния ----------------
enum GameState { ST_MENU, ST_SETTINGS, ST_RECORDS, ST_PLAY, ST_PAUSE, ST_GAMEOVER, ST_QUIT };
GameState state = ST_MENU;

// ---------------- Сложность ----------------
enum Difficulty { DF_EASY = 1, DF_MEDIUM = 2, DF_HARD = 3 };
Difficulty difficulty = DF_EASY;
int   enemiesCount = 3;
float enemySpeed = 120.0f;
int   lives = 3;
int   score = 0;

// ---------------- Игрок ----------------
struct Player {
    // логические координаты в пикселях
    int   x = 1, y = 0;
    // направление шага (целое -1/0/1)
    int   dirx = 0, diry = 0;
    // аккумулятор для ровного шага по пикселям
    float moveAccum = 0.0f; // сколько пикселей движения накоплено

    bool  drawing = false;              // рисуем линию?
    vector<SDL_Point> line;             // последовательность пикселей линии
} player;

// Быстрые маски: поле, линия
// grid: false = захвачено/стена; true = свободно
vector<vector<unsigned char>> grid;
vector<vector<unsigned char>> lineMask;

// ---------------- Враги ----------------
struct Enemy { float x, y; float vx, vy; int size; };
vector<Enemy> enemies;

// ---------------- Рекорды ----------------
struct ScoreRecord { string name; int score; };
vector<ScoreRecord> records;

// ---------------- UI ----------------
struct Button {
    SDL_Rect r; string text; bool hovered = false;
    bool contains(int mx, int my)const { return mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h; }
    void draw() {
        SDL_SetRenderDrawColor(gRenderer, hovered ? 70 : 50, hovered ? 120 : 80, hovered ? 220 : 160, 230);
        SDL_RenderFillRect(gRenderer, &r);
        SDL_SetRenderDrawColor(gRenderer, 255, 255, 255, 220);
        SDL_RenderDrawRect(gRenderer, &r);
        SDL_Color white{ 255,255,255,255 };
        // центрирование
        if (gFont) {
            SDL_Surface* s = TTF_RenderUTF8_Blended(gFont, text.c_str(), white);
            if (s) {
                SDL_Texture* t = SDL_CreateTextureFromSurface(gRenderer, s);
                int w = 0, h = 0; if (t) SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
                SDL_Rect dst{ r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, w, h };
                if (t) { SDL_RenderCopy(gRenderer, t, nullptr, &dst); SDL_DestroyTexture(t); }
                SDL_FreeSurface(s);
            }
        }
    }
};

Button btnPlay{ { SCREEN_WIDTH / 2 - 140, 280, 280, 60 }, "Play" };
Button btnRecords{ { SCREEN_WIDTH / 2 - 140, 360, 280, 60 }, "Records" };
Button btnSettings{ { SCREEN_WIDTH / 2 - 140, 440, 280, 60 }, "Settings" };
Button btnExit{ { SCREEN_WIDTH / 2 - 140, 520, 280, 60 }, "Exit" };
Button btnGoMenu{ { SCREEN_WIDTH / 2 - 140, 360, 280, 60 }, "Main Menu" };
Button btnGoSettings{ { SCREEN_WIDTH / 2 - 140, 440, 280, 60 }, "Settings" };

Button btnBackRecords{ { SCREEN_WIDTH / 2 - 100, SCREEN_HEIGHT - 90, 200, 50 }, "Back" };

struct Slider {
    SDL_Rect track; int knobX = 0; bool dragging = false;
    void setFromVolume(int vol) { float t = vol / float(MIX_MAX_VOLUME); knobX = track.x + int(t * track.w); }
    int volume() const { float t = float(knobX - track.x) / float(track.w); if (t < 0)t = 0; if (t > 1)t = 1; return int(t * MIX_MAX_VOLUME); }
    void draw() {
        SDL_SetRenderDrawColor(gRenderer, 160, 160, 160, 255);
        SDL_RenderFillRect(gRenderer, &track);
        SDL_Rect k{ knobX - 8, track.y - 6, 16, track.h + 12 };
        SDL_SetRenderDrawColor(gRenderer, 40, 40, 40, 255); SDL_RenderFillRect(gRenderer, &k);
        SDL_SetRenderDrawColor(gRenderer, 255, 255, 255, 255); SDL_RenderDrawRect(gRenderer, &k);
    }
} volumeSlider{ { SCREEN_WIDTH / 2 - 200, 360, 400, 10 } };

Button btnEasy{ { SCREEN_WIDTH / 2 - 330, 430, 200, 54 }, "Easy" };
Button btnMedium{ { SCREEN_WIDTH / 2 - 100, 430, 200, 54 }, "Normal" };
Button btnHard{ { SCREEN_WIDTH / 2 + 130, 430, 200, 54 }, "Hard" };
Button btnBackSettings{ { SCREEN_WIDTH / 2 - 100, SCREEN_HEIGHT - 100, 200, 54 }, "Back" };

// ---------------- Хелперы ----------------
inline bool inGrid(int x, int y) { return x >= 0 && x < SCREEN_WIDTH && y >= 0 && y < SCREEN_HEIGHT; }

void renderText(const string& text, int x, int y, SDL_Color col) {
    if (!gFont) return;
    SDL_Surface* s = TTF_RenderUTF8_Blended(gFont, text.c_str(), col);
    if (!s) return;
    SDL_Texture* t = SDL_CreateTextureFromSurface(gRenderer, s);
    int w = 0, h = 0; if (t) SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
    SDL_Rect dst{ x,y,w,h };
    if (t) { SDL_RenderCopy(gRenderer, t, nullptr, &dst); SDL_DestroyTexture(t); }
    SDL_FreeSurface(s);
}

void renderCentered(const string& text, int cy, SDL_Color col) {
    if (!gFont) return;
    SDL_Surface* s = TTF_RenderUTF8_Blended(gFont, text.c_str(), col);
    if (!s) return;
    SDL_Texture* t = SDL_CreateTextureFromSurface(gRenderer, s);
    int w = 0, h = 0; if (t) SDL_QueryTexture(t, nullptr, nullptr, &w, &h);
    SDL_Rect dst{ (SCREEN_WIDTH - w) / 2, cy, w, h };
    if (t) { SDL_RenderCopy(gRenderer, t, nullptr, &dst); SDL_DestroyTexture(t); }
    SDL_FreeSurface(s);
}

void startOrEnsureMusic() {
    if (gMusic && !Mix_PlayingMusic()) {
        Mix_PlayMusic(gMusic, -1);  // запускаем только если вообще ничего не играет
    }
}

void stopMusicIfAny() { if (Mix_PlayingMusic()) Mix_HaltMusic(); }

// ----------- Рекорды -----------
void loadRecords(const string& filename) {
    records.clear();
    std::ifstream in(filename);
    if (!in.is_open()) return;
    string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        vector<string> parts; string tok;
        while (iss >> tok) parts.push_back(tok);
        if (parts.empty()) continue;
        int sc = 0; try { sc = std::stoi(parts.back()); }
        catch (...) { continue; }
        string name ="Player";
        if (parts.size() > 1) {
            name.clear();
            for (size_t i = 0; i + 1 < parts.size(); ++i) { if (i) name += ' '; name += parts[i]; }
            if (name.empty()) name = "Player";
        }
        records.push_back({ name, sc });
    }
    in.close();
    std::sort(records.begin(), records.end(), [](auto& a, auto& b) {return a.score > b.score; });
    if (records.size() > 10) records.resize(10);
}
void saveRecords(const string& filename) {
    std::ofstream out(filename, std::ios::out | std::ios::trunc);
    if (!out.is_open()) return;
    for (const auto& r : records) out << r.name << ' ' << r.score << "\n";
}

// ----------- Сложность/уровень -----------
void initByDifficulty(Difficulty d) {
    difficulty = d;
    if (d == DF_EASY) { enemiesCount = 3; enemySpeed = 100.0f; }
    if (d == DF_MEDIUM) { enemiesCount = 4; enemySpeed = 160.0f; }
    if (d == DF_HARD) { enemiesCount = 5; enemySpeed = 220.0f; }
}

void initLevel() {
    lives = std::max(1, lives); // оставить текущее число жизней, но ≥1
    player.x = 1; player.y = 0;
    player.dirx = 0; player.diry = 0; // на границе стоим, ждём стрелку
    player.moveAccum = 0.0f;
    player.drawing = false; player.line.clear();

    grid.assign(SCREEN_WIDTH, vector<unsigned char>(SCREEN_HEIGHT, 1));
    // рамка — «захвачено/стена»
    for (int x = 0; x < SCREEN_WIDTH; x++) { grid[x][0] = 0; grid[x][SCREEN_HEIGHT - 1] = 0; }
    for (int y = 0; y < SCREEN_HEIGHT; y++) { grid[0][y] = 0; grid[SCREEN_WIDTH - 1][y] = 0; }

    lineMask.assign(SCREEN_WIDTH, vector<unsigned char>(SCREEN_HEIGHT, 0));

    enemies.clear();
    std::srand((unsigned)time(nullptr));
    for (int i = 0; i < enemiesCount; i++) {
        Enemy e;
        e.x = 100 + (std::rand() % (SCREEN_WIDTH - 200));
        e.y = 100 + (std::rand() % (SCREEN_HEIGHT - 200));
        float s = enemySpeed * (0.7f + (std::rand() % 100) / 300.0f);
        e.vx = (std::rand() % 2 ? 1.0f : -1.0f) * s;
        e.vy = (std::rand() % 2 ? 1.0f : -1.0f) * s;
        e.size = 10;
        enemies.push_back(e);
    }
}

// ----------- Flood fill захвата -----------
int floodFillFrom(int sx, int sy, vector<vector<unsigned char>>& visited) {
    if (!inGrid(sx, sy) || grid[sx][sy] == 0 || visited[sx][sy]) return 0;
    std::queue<SDL_Point> q; q.push({ sx,sy }); visited[sx][sy] = 1; int cnt = 0;
    const int d[4][2] = { {1,0},{-1,0},{0,1},{0,-1} };
    while (!q.empty()) {
        auto p = q.front(); q.pop(); cnt++;
        for (auto& v : d) {
            int nx = p.x + v[0], ny = p.y + v[1];
            if (inGrid(nx, ny) && grid[nx][ny] == 1 && !visited[nx][ny]) {
                visited[nx][ny] = 1; q.push({ nx,ny });
            }
        }
    }
    return cnt;
}

void applyCapture() {
    // перенести линию в «стену»
    for (const auto& pt : player.line) {
        if (inGrid(pt.x, pt.y)) grid[pt.x][pt.y] = 0;
    }

    vector<vector<unsigned char>> visited(SCREEN_WIDTH, vector<unsigned char>(SCREEN_HEIGHT, 0));

    // отметить область, доступную врагам
    for (const auto& e : enemies) {
        int ex = std::clamp((int)std::round(e.x), 0, SCREEN_WIDTH - 1);
        int ey = std::clamp((int)std::round(e.y), 0, SCREEN_HEIGHT - 1);
        if (grid[ex][ey] == 1 && !visited[ex][ey]) floodFillFrom(ex, ey, visited);
    }

    int captured = 0;
    for (int x = 0; x < SCREEN_WIDTH; x++)
        for (int y = 0; y < SCREEN_HEIGHT; y++)
            if (grid[x][y] == 1 && visited[x][y] == 0) { grid[x][y] = 0; captured++; }

    score += (int)player.line.size() + captured;

    // очистить линию и её маску
    for (const auto& p : player.line) if (inGrid(p.x, p.y)) lineMask[p.x][p.y] = 0;
    player.line.clear(); player.drawing = false;
}

// ----------- Игровая логика шага по 1 пикселю -----------
void stepOnePixel() {
    // если стоим на краю (grid==0) и нет направления — просто ничего
    if (player.dirx == 0 && player.diry == 0) return;

    int nx = player.x + player.dirx;
    int ny = player.y + player.diry;

    // защита границ
    if (!inGrid(nx, ny)) return;

    // двигаем игрока на 1 пиксель
    player.x = nx; player.y = ny;

    // определяем тип клетки: 0 — стена/захвачено, 1 — свободно (поле)
    unsigned char freeCell = grid[player.x][player.y];

    // вход в свободную область из стены => начинаем рисовать
    if (freeCell == 1) {
        if (!player.drawing) {
            player.drawing = true;
            player.line.clear();
            // стартовая точка — на предыдущем «краю»
            player.line.push_back({ player.x - player.dirx, player.y - player.diry });
        }
        // наносим точку линии
        if (lineMask[player.x][player.y] == 0) {
            lineMask[player.x][player.y] = 1;
            player.line.push_back({ player.x, player.y });
        }
    }
    else {
        // на стене
        if (player.drawing) {
            // вернулись на край — применяем захват
            applyCapture();
            // по ТЗ: на краю останавливаемся, ждём новой стрелки
            player.dirx = player.diry = 0;
        }
        else {
            // на краю — продолжаем стоять, если нет направления (или оно ведёт в стену)
        }
    }
}

// ----------- Обработка коллизий с линией -----------
// Если враг попадает на любой пиксель линии — смерть.
bool enemyHitsLine(const Enemy& e) {
    int ex = std::clamp((int)std::round(e.x), 0, SCREEN_WIDTH - 1);
    int ey = std::clamp((int)std::round(e.y), 0, SCREEN_HEIGHT - 1);
    if (lineMask[ex][ey]) return true;
    // небольшой радиус 1 пиксель вокруг
    for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 1; dy++) {
            int xx = ex + dx, yy = ey + dy;
            if (inGrid(xx, yy) && lineMask[xx][yy]) return true;
        }
    return false;
}

// ----------- Главный -----------
int main(int, char**) {
    // на всякий — локаль для UTF-8
    try { std::setlocale(LC_ALL, ""); }
    catch (...) {}

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) { std::cerr << "SDL_Init: " << SDL_GetError() << "\n"; return 1; }

    int imgFlags = IMG_INIT_PNG | IMG_INIT_JPG;
    if (!(IMG_Init(imgFlags) & imgFlags)) { std::cerr << "IMG_Init: " << IMG_GetError() << "\n"; }

    gWindow = SDL_CreateWindow("Xonix (SDL2)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SCREEN_WIDTH, SCREEN_HEIGHT, 0);
    if (!gWindow) { std::cerr << "CreateWindow: " << SDL_GetError() << "\n"; SDL_Quit(); return 1; }

    gRenderer = SDL_CreateRenderer(gWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!gRenderer) { std::cerr << "CreateRenderer: " << SDL_GetError() << "\n"; SDL_DestroyWindow(gWindow); SDL_Quit(); return 1; }

    if (TTF_Init() != 0) std::cerr << "TTF_Init: " << TTF_GetError() << "\n";

    // Пытаемся открыть кириллический шрифт
    const char* fontCandidates[] = {
        "DejaVuSans.ttf",
        "NotoSans-Regular.ttf",
        "arialuni.ttf",         // Arial Unicode MS (может быть на системе)
        "minecraft.ttf"         // последний шанс — может не иметь кириллицы
    };
    for (const char* f : fontCandidates) {
        gFont = TTF_OpenFont(f, 22);
        if (gFont) { std::cout << "Font loaded: " << f << "\n"; break; }
    }
    if (!gFont) std::cerr << "Font load failed: " << TTF_GetError() << "\n";

    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) < 0) {
        std::cerr << "Mix_OpenAudio: " << Mix_GetError() << "\n";
    }
    gMusic = Mix_LoadMUS("background.mp3"); if (!gMusic) gMusic = Mix_LoadMUS("music.mp3");
    if (!gMusic) std::cerr << "Music warn: " << Mix_GetError() << "\n";
    gSndCapture = Mix_LoadWAV("background.mp3");
    if (!gSndCapture) std::cerr << "SFX warn: " << Mix_GetError() << "\n";

    gMenuBG = IMG_LoadTexture(gRenderer, "background.png"); // опционально

    Mix_VolumeMusic(MIX_MAX_VOLUME / 3);
    if (gMusic) {
        Mix_PlayMusic(gMusic, -1);  // только один раз при старте приложения
    }
    volumeSlider.setFromVolume(Mix_VolumeMusic(-1));

    loadRecords("records.txt");

    initByDifficulty(DF_EASY);
    initLevel();

    Uint32 prevTicks = SDL_GetTicks();

    while (state != ST_QUIT) {
        // ------------- Input -------------
        SDL_Event e; int mx = 0, my = 0; SDL_GetMouseState(&mx, &my);

        if (state == ST_MENU) {
            btnPlay.hovered = btnPlay.contains(mx, my);
            btnRecords.hovered = btnRecords.contains(mx, my);
            btnSettings.hovered = btnSettings.contains(mx, my);
            btnExit.hovered = btnExit.contains(mx, my);
        }
        else if (state == ST_RECORDS) {
            btnBackRecords.hovered = btnBackRecords.contains(mx, my);
        }
        else if (state == ST_SETTINGS) {
            btnEasy.hovered = btnEasy.contains(mx, my);
            btnMedium.hovered = btnMedium.contains(mx, my);
            btnHard.hovered = btnHard.contains(mx, my);
            btnBackSettings.hovered = btnBackSettings.contains(mx, my);
        }
        if (state == ST_GAMEOVER) {
            btnGoMenu.hovered = btnGoMenu.contains(mx, my);
            btnGoSettings.hovered = btnGoSettings.contains(mx, my);
        }

        

        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) { state = ST_QUIT; break; }

            if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                if (state == ST_MENU) {
                    if (k == SDLK_ESCAPE) state = ST_QUIT;
                    if (k == SDLK_RETURN || k == SDLK_SPACE) { state = ST_PLAY; initLevel(); }
                    if (k == SDLK_r) state = ST_RECORDS;
                    if (k == SDLK_s) state = ST_SETTINGS;
                }
                else if (state == ST_RECORDS) {
                    if (k == SDLK_ESCAPE) state = ST_MENU;
                }
                else if (state == ST_SETTINGS) {
                    if (k == SDLK_ESCAPE) state = ST_MENU;
                    if (k == SDLK_1) initByDifficulty(DF_EASY);
                    if (k == SDLK_2) initByDifficulty(DF_MEDIUM);
                    if (k == SDLK_3) initByDifficulty(DF_HARD);
                }
                else if (state == ST_PLAY) {
                    if (k == SDLK_ESCAPE) { state = ST_MENU; continue; }
                    if (k == SDLK_p) { state = ST_PAUSE; continue; }

                    // НАЖАТИЯ СТРЕЛОК:
                    // - на границе (grid==0) мы стоим; стрелка задаёт новое направление (в т.ч. в поле)
                    // - в поле (grid==1) просто меняем направление
                    int ndx = player.dirx, ndy = player.diry;
                    if (k == SDLK_LEFT) { ndx = -1; ndy = 0; }
                    if (k == SDLK_RIGHT) { ndx = 1; ndy = 0; }
                    if (k == SDLK_UP) { ndx = 0;  ndy = -1; }
                    if (k == SDLK_DOWN) { ndx = 0;  ndy = 1; }

                    // запрещаем нулевое
                    if (ndx != 0 || ndy != 0) {
                        // Если на границе и стоим — просто принять направление
                        if (grid[player.x][player.y] == 0) {
                            player.dirx = ndx; player.diry = ndy;
                        }
                        else {
                            // в поле — менять можно всегда
                            player.dirx = ndx; player.diry = ndy;
                        }
                    }
                }
                else if (state == ST_PAUSE) {
                    if (k == SDLK_p) state = ST_PLAY;
                    if (k == SDLK_ESCAPE) state = ST_MENU;
                }
            }

            // Мышь/кнопки
            if (state == ST_MENU && e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                if (btnPlay.contains(mx, my)) { state = ST_PLAY; initLevel(); }
                else if (btnRecords.contains(mx, my)) { state = ST_RECORDS; }
                else if (btnSettings.contains(mx, my)) { state = ST_SETTINGS; }
                else if (btnExit.contains(mx, my)) { state = ST_QUIT; }
            }
            if (state == ST_RECORDS && e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                if (btnBackRecords.contains(mx, my)) state = ST_MENU;
            }
            if (state == ST_GAMEOVER && e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                if (btnGoMenu.contains(mx, my)) {
                    score = 0;
                    lives = 3;
                    state = ST_MENU;
                }
                else if (btnGoSettings.contains(mx, my)) {
                    state = ST_SETTINGS;
                }
            }
            if (state == ST_SETTINGS) {
                if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                    if (btnEasy.contains(mx, my))   initByDifficulty(DF_EASY);
                    if (btnMedium.contains(mx, my)) initByDifficulty(DF_MEDIUM);
                    if (btnHard.contains(mx, my))   initByDifficulty(DF_HARD);
                    if (btnBackSettings.contains(mx, my)) state = ST_MENU;

                    SDL_Rect krect{ volumeSlider.knobX - 8, volumeSlider.track.y - 6, 16, volumeSlider.track.h + 12 };
                    if (mx >= krect.x && mx <= krect.x + krect.w && my >= krect.y && my <= krect.y + krect.h) {
                        volumeSlider.dragging = true;
                    }
                    else if (mx >= volumeSlider.track.x && mx <= volumeSlider.track.x + volumeSlider.track.w &&
                        my >= volumeSlider.track.y - 6 && my <= volumeSlider.track.y + volumeSlider.track.h + 6) {
                        volumeSlider.knobX = mx;
                        Mix_VolumeMusic(volumeSlider.volume());
                    }
                }
                if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) volumeSlider.dragging = false;
                if (e.type == SDL_MOUSEMOTION && volumeSlider.dragging) {
                    volumeSlider.knobX = std::clamp(mx, volumeSlider.track.x, volumeSlider.track.x + volumeSlider.track.w);
                    Mix_VolumeMusic(volumeSlider.volume());
                }
            }
        }

        // ------------- Обновление -------------
        Uint32 now = SDL_GetTicks();
        float dt = (now - prevTicks) / 1000.0f; if (dt > 0.1f) dt = 0.1f; prevTicks = now;

        if (state == ST_PLAY) {
            startOrEnsureMusic();

            // аккумулируем движение в пикселях
            float speed = PLAYER_SPEED;
            player.moveAccum += speed * dt;

            while (player.moveAccum >= 1.0f) {
                stepOnePixel();
                player.moveAccum -= 1.0f;
            }

            // Враги
            for (auto& en : enemies) {
    float oldx = en.x;
    float oldy = en.y;

    // двигаем врага
    en.x += en.vx * dt;
    en.y += en.vy * dt;

    // отражение от краёв карты
    if (en.x < 1 || en.x > SCREEN_WIDTH - 2) {
        en.vx = -en.vx;
        en.x = oldx;
    }
    if (en.y < 1 || en.y > SCREEN_HEIGHT - 2) {
        en.vy = -en.vy;
        en.y = oldy;
    }

    int ix = (int)std::round(en.x);
    int iy = (int)std::round(en.y);

    // враг зашёл в захваченную зону/стену → отталкиваем его назад
    if (!inGrid(ix, iy) || grid[ix][iy] == 0) {
        en.x = oldx;
        en.y = oldy;
        en.vx = -en.vx;
        en.vy = -en.vy;
    }

    // если игрок рисует линию — проверка попадания врага в линию
    if (player.drawing && enemyHitsLine(en)) {
        lives--;
        if (lives <= 0) {
            records.push_back({"Игрок", score});
            saveRecords("records.txt");
            state = ST_GAMEOVER;
        } else {
            initLevel();
        }
        break; // сразу прекращаем проверку после потери жизни
    }

    // столкновение врага с игроком
    // теперь враг убивает игрока только если он в ПОЛЕ (grid == 1)
    if (!player.drawing && grid[player.x][player.y] == 1) {
        if (std::abs((int)en.x - player.x) <= PLAYER_SIZE / 2 &&
            std::abs((int)en.y - player.y) <= PLAYER_SIZE / 2) {
            lives--;
            if (lives <= 0) {
                records.push_back({"Player", score});
                saveRecords("records.txt");
                state = ST_GAMEOVER;
            } else {
                initLevel();
            }
            break;
        }
    }
}

            // Проверка процента захвата для перехода «волны»
            int cap = 0;
            for (int x = 0; x < SCREEN_WIDTH; x++)
                for (int y = 0; y < SCREEN_HEIGHT; y++)
                    if (grid[x][y] == 0) cap++;
            float percent = 100.0f * cap / float(SCREEN_WIDTH * SCREEN_HEIGHT);
            if (percent >= 70.0f) {
                records.push_back({ "Player", score });
                saveRecords("records.txt");
                state = ST_GAMEOVER;
            }
        }
        else {
            startOrEnsureMusic();
        }

        // ------------- Рендер -------------
        if (state == ST_MENU || state == ST_SETTINGS || state == ST_RECORDS) {
            if (gMenuBG) SDL_RenderCopy(gRenderer, gMenuBG, nullptr, nullptr);
            else { SDL_SetRenderDrawColor(gRenderer, 32, 46, 90, 255); SDL_RenderClear(gRenderer); }
        }
        else {
            SDL_SetRenderDrawColor(gRenderer, 10, 10, 30, 255);
            SDL_RenderClear(gRenderer);
        }
        if (state == ST_MENU) {
            renderCentered("Xonix", 120, SDL_Color{ 255,255,255,255 });
            btnPlay.draw(); btnRecords.draw(); btnSettings.draw(); btnExit.draw();
            renderCentered("  P — pause | ESC — menu", 200, SDL_Color{ 220,220,220,255 });
        }
        else if (state == ST_SETTINGS) {
            renderCentered("Settings", 120, SDL_Color{ 255,255,255,255 });
            renderCentered("Volume", 280, SDL_Color{ 230,230,230,255 });
            volumeSlider.draw();
            int pct = int(std::round(100.0f * Mix_VolumeMusic(-1) / MIX_MAX_VOLUME));
            renderCentered(std::to_string(pct) + "%", 320, SDL_Color{ 255,255,255,255 });
            renderCentered("Difficulty", 390, SDL_Color{ 230,230,230,255 });
            auto drawDiffBtn = [&](Button& b, bool active) {
                SDL_SetRenderDrawColor(gRenderer, active ? 40 : 50, active ? 180 : 80, active ? 60 : 90, 220);
                SDL_RenderFillRect(gRenderer, &b.r);
                SDL_SetRenderDrawColor(gRenderer, 255, 255, 255, 220);
                SDL_RenderDrawRect(gRenderer, &b.r);
                renderText(b.text, b.r.x + 20, b.r.y + 16, SDL_Color{ 255,255,255,255 });
                };
            drawDiffBtn(btnEasy, difficulty == DF_EASY);
            drawDiffBtn(btnMedium, difficulty == DF_MEDIUM);
            drawDiffBtn(btnHard, difficulty == DF_HARD);
            btnBackSettings.draw();
        }
        else if (state == ST_GAMEOVER) {
            if (gMenuBG) SDL_RenderCopy(gRenderer, gMenuBG, nullptr, nullptr);
            else { SDL_SetRenderDrawColor(gRenderer, 20, 20, 20, 255); SDL_RenderClear(gRenderer); }

            renderCentered("GAME OVER", 180, SDL_Color{ 255, 80, 80, 255 });
            renderCentered("Score: " + std::to_string(score), 250, SDL_Color{ 255, 255, 255, 255 });
            btnGoMenu.draw();
            btnGoSettings.draw();
        }
        else if (state == ST_RECORDS) {
            renderCentered("Records", 100, SDL_Color{ 255,255,255,255 });
            int y = 160;
            if (records.empty()) renderCentered("Haven't records:(", y, SDL_Color{ 230,230,230,255 });
            else {
                for (size_t i = 0; i < records.size(); ++i) {
                    std::ostringstream os; os << std::setw(2) << i + 1 << ". " << records[i].name << " — " << records[i].score;
                    renderCentered(os.str(), y, SDL_Color{ 240,240,240,255 });
                    y += 36;
                }
            }
            btnBackRecords.draw();
        }
        else if (state == ST_PLAY) {
            // захваченная область (сеткой 4×4 для ускорения отрисовки)
            SDL_SetRenderDrawColor(gRenderer, 30, 60, 160, 255);
            for (int x = 0; x < SCREEN_WIDTH; x += 4)
                for (int y = 0; y < SCREEN_HEIGHT; y += 4) {
                    bool any = false;
                    for (int dx = 0; dx < 4 && !any; dx++)
                        for (int dy = 0; dy < 4; dy++) {
                            int xx = x + dx, yy = y + dy;
                            if (xx < SCREEN_WIDTH && yy < SCREEN_HEIGHT && grid[xx][yy] == 0) { any = true; break; }
                        }
                    if (any) { SDL_Rect r{ x,y,4,4 }; SDL_RenderFillRect(gRenderer, &r); }
                }

            // линия (если рисуем)
            if (player.drawing && player.line.size() > 1) {
                SDL_SetRenderDrawColor(gRenderer, 255, 180, 0, 255);
                SDL_RenderDrawLines(gRenderer, player.line.data(), (int)player.line.size());
            }

            // игрок — 12×12
            SDL_SetRenderDrawColor(gRenderer, 0, 255, 0, 255);
            SDL_Rect pr{ player.x - PLAYER_SIZE / 2, player.y - PLAYER_SIZE / 2, PLAYER_SIZE, PLAYER_SIZE };
            SDL_RenderFillRect(gRenderer, &pr);

            // враги
            SDL_SetRenderDrawColor(gRenderer, 255, 60, 60, 255);
            for (const auto& en : enemies) {
                SDL_Rect er{ int(en.x) - 6, int(en.y) - 6, 12, 12 };
                SDL_RenderFillRect(gRenderer, &er);
            }

            // HUD
            SDL_Color white{ 255,255,255,255 };
            renderText("Points: " + std::to_string(score), 12, 10, white);
            renderText("Lives: " + std::to_string(lives), 12, 36, white);
            int cap = 0; for (int x = 0; x < SCREEN_WIDTH; x++) for (int y = 0; y < SCREEN_HEIGHT; y++) if (grid[x][y] == 0) cap++;
            int pct = int(100.0f * cap / float(SCREEN_WIDTH * SCREEN_HEIGHT));
            renderText("Captured: " + std::to_string(pct) + "%", 12, 62, white);
        }
        else if (state == ST_PAUSE) {
            renderCentered("PAUSE", SCREEN_HEIGHT / 2 - 40, SDL_Color{ 255,255,255,255 });
            renderCentered("P — continue, ESC — menu", SCREEN_HEIGHT / 2 + 10, SDL_Color{ 230,230,230,255 });
        }

        SDL_RenderPresent(gRenderer);
        SDL_Delay(1000 / TARGET_FPS);
    }

    // ----------- Очистка -----------
    if (gMenuBG) SDL_DestroyTexture(gMenuBG);
    if (gSndCapture) Mix_FreeChunk(gSndCapture);
    if (gMusic) Mix_FreeMusic(gMusic);
    if (gFont) TTF_CloseFont(gFont);
    Mix_CloseAudio();
    TTF_Quit();
    IMG_Quit();
    if (gRenderer) SDL_DestroyRenderer(gRenderer);
    if (gWindow) SDL_DestroyWindow(gWindow);
    SDL_Quit();
    return 0;
}
