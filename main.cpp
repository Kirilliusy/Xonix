
#include <SDL.h>
#include <SDL_ttf.h>
#include <SDL_mixer.h>
#include <iostream>
#include <fstream>
#include <vector>
#include <string>

const int SCREEN_WIDTH = 800;
const int SCREEN_HEIGHT = 600;
const int CELL_SIZE = 20;

enum GameState { MENU, GAME, RECORDS, EXIT };

struct Enemy {
    float x, y;
    float vx, vy;
};

// Функция для загрузки рекордов
int loadRecord() {
    std::ifstream in("records.txt");
    int best = 0;
    if (in) in >> best;
    return best;
}

// Функция для сохранения рекорда
void saveRecord(int score) {
    std::ofstream out("records.txt");
    out << score;
}

int main(int argc, char* argv[]) {
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    TTF_Init();
    Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048);

    SDL_Window* window = SDL_CreateWindow("Xonix SDL2",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SCREEN_WIDTH, SCREEN_HEIGHT, SDL_WINDOW_SHOWN);
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);

    // Загрузка шрифта и звука
    TTF_Font* font = TTF_OpenFont("assets/GNU_Unifont.ttf", 24);
    Mix_Music* bgm = Mix_LoadMUS("assets/bgm.ogg");
    Mix_Chunk* snd_die = Mix_LoadWAV("assets/die.wav");
    Mix_Chunk* snd_capture = Mix_LoadWAV("assets/capture.wav");

    Mix_PlayMusic(bgm, -1);
    Mix_VolumeMusic(32);

    GameState state = MENU;
    bool running = true;
    SDL_Event e;

    int bestScore = loadRecord();
    int currentScore = 0;
    bool pause = false;

    while (running) {
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_KEYDOWN) {
                if (e.key.keysym.sym == SDLK_ESCAPE) state = MENU;
                if (e.key.keysym.sym == SDLK_p) pause = !pause;
            }
        }

        if (state == MENU) {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            // Выводим текст меню
            SDL_Color white = {255,255,255,255};
            SDL_Surface* surf = TTF_RenderUTF8_Solid(font, "1. Играть   2. Рекорды   3. Выход", white);
            SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
            SDL_Rect dst = {100, 200, surf->w, surf->h};
            SDL_RenderCopy(renderer, tex, NULL, &dst);
            SDL_FreeSurface(surf);
            SDL_DestroyTexture(tex);
            SDL_RenderPresent(renderer);

            const Uint8* keystate = SDL_GetKeyboardState(NULL);
            if (keystate[SDL_SCANCODE_1]) { state = GAME; currentScore = 0; }
            if (keystate[SDL_SCANCODE_2]) { state = RECORDS; }
            if (keystate[SDL_SCANCODE_3]) { running = false; }
        }
        else if (state == GAME) {
            if (!pause) {
                currentScore++;
                if (currentScore > bestScore) {
                    bestScore = currentScore;
                    saveRecord(bestScore);
                    Mix_PlayChannel(-1, snd_capture, 0);
                }
            }
            SDL_SetRenderDrawColor(renderer, 0, 0, 128, 255);
            SDL_RenderClear(renderer);
            SDL_RenderPresent(renderer);
        }
        else if (state == RECORDS) {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            SDL_Color white = {255,255,255,255};
            std::string rec = "Лучший результат: " + std::to_string(bestScore);
            SDL_Surface* surf = TTF_RenderUTF8_Solid(font, rec.c_str(), white);
            SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
            SDL_Rect dst = {100, 200, surf->w, surf->h};
            SDL_RenderCopy(renderer, tex, NULL, &dst);
            SDL_FreeSurface(surf);
            SDL_DestroyTexture(tex);
            SDL_RenderPresent(renderer);

            const Uint8* keystate = SDL_GetKeyboardState(NULL);
            if (keystate[SDL_SCANCODE_ESCAPE]) state = MENU;
        }
    }

    Mix_FreeChunk(snd_die);
    Mix_FreeChunk(snd_capture);
    Mix_FreeMusic(bgm);
    TTF_CloseFont(font);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    Mix_CloseAudio();
    TTF_Quit();
    SDL_Quit();
    return 0;
}
