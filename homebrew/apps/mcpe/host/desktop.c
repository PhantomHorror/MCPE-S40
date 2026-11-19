/* SPDX-License-Identifier: MIT */
#include <SDL.h>
#include <errno.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>

#include "mc.h"

enum { WIDTH = 240, HEIGHT = 320 };
static uint32_t pixels[WIDTH * HEIGHT];
static SDL_Window* window;
static SDL_Renderer* renderer;
static SDL_Texture* texture;
static SDL_AudioDeviceID audio;
static void (*on_exit_game)(void);
static FILE *replay, *record, *sound_track;
static SDL_AudioStream* capture_audio;
static unsigned frame, next_frame;
static int key_down, key_code, eof;
static char next_key[32];

static int phone_key(SDL_Keycode k) {
    switch (k) {
        case SDLK_w:
            return '2';
        case SDLK_s:
            return '8';
        case SDLK_a:
            return '4';
        case SDLK_d:
            return '6';
        case SDLK_UP:
            return S40_KEYCODE_UP;
        case SDLK_DOWN:
            return S40_KEYCODE_DOWN;
        case SDLK_LEFT:
            return S40_KEYCODE_LEFT;
        case SDLK_RIGHT:
            return S40_KEYCODE_RIGHT;
        case SDLK_RETURN:
            return S40_KEYCODE_SELECT;
        case SDLK_SPACE:
            return '5';
        case SDLK_ESCAPE:
            return S40_KEYCODE_SOFT_RIGHT;
        case SDLK_BACKSPACE:
            return S40_KEYCODE_BACKSPACE;
        case SDLK_e:
            return '0';
        case SDLK_c:
            return '#';
        case SDLK_q:
            return '7';
        case SDLK_r:
            return '9';
        case SDLK_z:
            return '1';
        case SDLK_x:
            return '3';
        case SDLK_LSHIFT:
            return '*';
        default:
            return k >= 32 && k < 127 ? (int)k : 0;
    }
}

static void replay_read(void) {
    char action[8];
    int n = fscanf(replay, "%u %7s %31s", &next_frame, action, next_key);
    if (n == EOF) {
        eof = 1;
        return;
    }
    if (n != 3 || (strcmp(action, "down") && strcmp(action, "up")))
        s40_error("Invalid replay line (expected frame down/up key)");
    key_down = !strcmp(action, "down");
    SDL_Keycode k = SDL_GetKeyFromName(next_key);
    if (!k)
        s40_error("Unknown replay key %s", next_key);
    key_code = k;
}

int s40_poll_event(s40_event* out) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            *out = (s40_event){S40_EVENT_FOCUS, S40_FOCUS_LOST, 0};
            return 1;
        }
        if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
            s40_input_release_all(&g_input);
        if (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP) {
            int k = ev.button.button == SDL_BUTTON_LEFT    ? S40_KEYCODE_SELECT
                    : ev.button.button == SDL_BUTTON_RIGHT ? '3'
                                                           : 0;
            if (!k)
                continue;
            *out = (s40_event){S40_EVENT_KEYBOARD,
                               ev.type == SDL_MOUSEBUTTONUP ? S40_KEY_UP : S40_KEY_DOWN, k};
            return 1;
        }
        if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
            int k = phone_key(ev.key.keysym.sym);
            if (!k)
                continue;
            *out = (s40_event){S40_EVENT_KEYBOARD,
                               ev.type == SDL_KEYUP ? S40_KEY_UP
                               : ev.key.repeat      ? S40_KEY_REPEAT
                                                    : S40_KEY_DOWN,
                               k};
            return 1;
        }
    }
    return 0;
}

uint32_t* s40_display_open(void) { return pixels; }
unsigned s40_display_width(void) { return WIDTH; }
unsigned s40_display_height(void) { return HEIGHT; }
int s40_display_keep_awake(int enabled) {
    (void)enabled;
    return 0;
}
void s40_display_present(void) {
    SDL_UpdateTexture(texture, NULL, pixels, WIDTH * sizeof(*pixels));
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
}
void s40_pump(void) {
    SDL_PumpEvents();
    if (!replay)
        return;
    SDL_Event event = {0};
    while (!eof && next_frame <= frame) {
        event.type = key_down ? SDL_KEYDOWN : SDL_KEYUP;
        event.key.keysym.sym = key_code;
        if (SDL_PushEvent(&event) < 0)
            s40_error("Replay input failed");
        replay_read();
    }
    if (eof && next_frame < frame) {
        event.type = SDL_QUIT;
        SDL_PushEvent(&event);
    }
}
uint32_t s40_uptime_ms(void) { return replay ? 1000 + frame * 50 : SDL_GetTicks(); }
void s40_sleep_ms(uint32_t delay) {
    if (!replay) {
        SDL_Delay(delay);
        return;
    }
    if (record && fwrite(pixels, sizeof(pixels), 1, record) != 1)
        s40_error("Frame write failed");
    if (sound_track) {
        int16_t samples[552] = {0};
        unsigned count = ((frame + 1ULL) * 11025 / 20) - (frame * 11025ULL / 20);
        if (capture_audio &&
            SDL_AudioStreamGet(capture_audio, samples, count * sizeof(*samples)) < 0)
            s40_error("Audio capture failed");
        if (fwrite(samples, sizeof(*samples), count, sound_track) != count)
            s40_error("Audio file write failed");
    }
    if (frame % 10 == 0 && P && g_screen == SCR_NONE) {
        fprintf(stderr,
                "frame %u pos %.2f %.2f %.2f yaw %.1f pitch %.1f target %d,%d,%d block %d\n", frame,
                P->x / 65536., P->y / 65536., P->z / 65536., P->yaw / 65536., P->pitch / 65536.,
                g_hitx, g_hity, g_hitz, g_has_hit ? wget(g_hitx, g_hity, g_hitz) : -1);
    }
    frame++;
}

unsigned s40_input_layout(void) { return S40_INPUT_KEYPAD; }
uint32_t s40_launch_options(void) { return 0; }
void s40_on_exit(void (*fn)(void), int on_error) {
    (void)on_error;
    on_exit_game = fn;
}
void s40_error(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    exit(1);
}
int s40_audio_bind_device(void) {
    return replay ? sound_track != NULL : SDL_InitSubSystem(SDL_INIT_AUDIO) == 0;
}
int s40_audio_open(const s40_audio_format* fmt) {
    if (replay) {
        capture_audio = SDL_NewAudioStream(AUDIO_S16SYS, 1, fmt->rate, AUDIO_S16SYS, 1, fmt->rate);
        return capture_audio ? 1 : -1;
    }
    SDL_AudioSpec spec = {0};
    spec.freq = fmt->rate;
    spec.format = AUDIO_S16SYS;
    spec.channels = fmt->channels;
    spec.samples = 512;
    audio = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);
    if (!audio)
        return -1;
    SDL_PauseAudioDevice(audio, 0);
    return 1;
}
unsigned s40_audio_queued(void) {
    return (capture_audio ? (unsigned)SDL_AudioStreamAvailable(capture_audio)
                          : SDL_GetQueuedAudioSize(audio)) /
           sizeof(int16_t);
}
int s40_audio_write(const int16_t* data, unsigned n) {
    int status = capture_audio ? SDL_AudioStreamPut(capture_audio, data, n * sizeof(*data))
                               : SDL_QueueAudio(audio, data, n * sizeof(*data));
    return status < 0 ? -1 : (int)n;
}
void s40_audio_close(void) {
    if (capture_audio)
        SDL_FreeAudioStream(capture_audio);
    capture_audio = NULL;
    if (audio)
        SDL_CloseAudioDevice(audio);
    audio = 0;
}

int s40_app_main(void);
int main(int argc, char** argv) {
    const char* save_dir = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--replay") && i + 1 < argc) {
            replay = fopen(argv[++i], "r");
            if (!replay)
                s40_error("Cannot open replay");
        } else if (!strcmp(argv[i], "--record") && i + 1 < argc) {
            record = fopen(argv[++i], "wb");
            if (!record)
                s40_error("Cannot open frame output");
        } else if (!strcmp(argv[i], "--audio") && i + 1 < argc) {
            sound_track = fopen(argv[++i], "wb");
            if (!sound_track)
                s40_error("Cannot open audio output");
        } else if (!strcmp(argv[i], "--save-dir") && i + 1 < argc) {
            save_dir = argv[++i];
        } else
            s40_error(
                    "Usage: %s [--save-dir DIR] [--replay INPUT [--record BGRA_FILE] [--audio PCM_FILE]]",
                    argv[0]);
    }
    if ((record || sound_track) && !replay)
        s40_error("Capture requires --replay");
    if (replay)
        SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    if (SDL_Init(SDL_INIT_TIMER | SDL_INIT_VIDEO) < 0)
        s40_error("%s", SDL_GetError());
    char* pref = NULL;
    if (!save_dir) {
        pref = SDL_GetPrefPath("s40homebrew", "mcpe");
        save_dir = pref;
    }
    if (!save_dir || (mkdir(save_dir, 0777) && errno != EEXIST) || chdir(save_dir))
        s40_error("Cannot open save directory");
    SDL_free(pref);
    if (replay)
        replay_read();
    {
        window = SDL_CreateWindow("Minecraft S40", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  WIDTH * 2, HEIGHT * 2,
                                  replay ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE);
        if (!window)
            s40_error("%s", SDL_GetError());
        renderer =
                SDL_CreateRenderer(window, -1,
                                   replay ? SDL_RENDERER_SOFTWARE
                                          : SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!renderer)
            renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        if (!renderer || SDL_RenderSetLogicalSize(renderer, WIDTH, HEIGHT) < 0)
            s40_error("%s", SDL_GetError());
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                    WIDTH, HEIGHT);
        if (!texture)
            s40_error("%s", SDL_GetError());
    }
    int result = s40_app_main();
    if (on_exit_game)
        on_exit_game();
    if (record && fclose(record))
        s40_error("Frame output incomplete");
    if (sound_track && fclose(sound_track))
        s40_error("Audio output incomplete");
    if (replay)
        fclose(replay);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
