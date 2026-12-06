#include <stdio.h>
#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>

#define WINDOW_PADDING 100
#define INITIAL_GRID_SIZE 5
#define INITIAL_SPEED 4.0f

typedef struct {
    int x;
    int y;
} Point;

typedef enum {
    DIR_UP,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT
} Direction;

typedef struct {
    Point *data;
    size_t capacity;
    size_t head;
    size_t tail;
    size_t length;
} PointQueue;

typedef struct {
    uint64_t starting_counter;
    double duration;
    bool active;
    int animation_start;
} Animation;

typedef struct {
    PointQueue snake;
    Point food;
    Direction direction;
    Direction queued_direction;
    int grid_size;
    float speed;
    Animation growing_animation;
} Game;

void queue_init(PointQueue *queue, size_t initial_size);
void queue_free(PointQueue *queue);
void queue_push(PointQueue *queue, Point point);
Point* queue_pop(PointQueue *queue);
Point* get_item(PointQueue *queue, size_t index);
void queue_resize(PointQueue *queue, size_t new_size);
void game_init(Game *game);
void game_reset(Game *game);
void game_set_direction(Game *game, Direction direction, Direction frame_start_direction);
void game_update(Game *game, Point *last_tail);
void set_pixel(uint32_t *pixels, int window_size, int x, int y, uint32_t color);
void clear_pixels(uint32_t *pixels, int window_size, uint32_t color);
void draw_rectangle(uint32_t *pixels, int window_size, float x, float y, float width, float height, uint32_t color);
void draw_square(uint32_t *pixels, int window_size, float x, float y, float size, uint32_t color);
void draw_tile(uint32_t *pixels, int window_size, float window_offset, int tile_x, int tile_y, float tile_size, uint32_t color);
void draw_snake(uint32_t *pixels, int window_size, float window_offset, PointQueue *snake, float tile_size, uint32_t color);
bool move_snake(PointQueue *snake, Direction direction, Point *food, int grid_size);
void shift_snake(PointQueue *snake, int dx, int dy);
void draw_partial_tile(uint32_t *pixels, int window_size, float window_offset, int tile_x, int tile_y, float tile_size, uint32_t color, float fill_ratio, Direction direction);
void spawn_food(Point *food, int grid_size, PointQueue *snake);
void draw_grid(SDL_Renderer *renderer, int window_size, int grid_size, float window_offset, float tile_size);
void handle_event(
    const SDL_Event *event,
    SDL_Window *window,
    Game *game,
    Direction frame_start_direction,
    bool *running
);
void render_frame(
    uint32_t *pixels,
    SDL_Renderer *renderer,
    SDL_Texture *texture,
    Game *game,
    int window_size,
    Point last_tail,
    uint64_t last_tail_counter,
    uint64_t current_counter,
    double frequency
);
void animation_init(Animation *animation, double duration);
float get_eased_animation_fraction(Animation *animation, uint64_t current_counter, double frequency);

int main(int argc, char *args[]) {
    (void)argc;
    (void)args;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "Could not initialize SDL: %s\n", SDL_GetError());
        return EXIT_FAILURE;
    }

    SDL_Rect display_bounds;
    SDL_DisplayID primary_display = SDL_GetPrimaryDisplay();
    if (!SDL_GetDisplayUsableBounds(primary_display, &display_bounds)) {
        fprintf(stderr, "Could not get display dimensions: %s\n", SDL_GetError());
        SDL_Quit();
        return EXIT_FAILURE;
    }

    int WINDOW_SIZE;
    if (display_bounds.h > display_bounds.w)
        WINDOW_SIZE = display_bounds.w - WINDOW_PADDING;
    else
        WINDOW_SIZE = display_bounds.h - WINDOW_PADDING;
    if (WINDOW_SIZE <= 0) {
        fprintf(stderr, "Display height is too small for the game window\n");
        SDL_Quit();
        return EXIT_FAILURE;
    }

    SDL_Window *window = SDL_CreateWindow(
        "Snake game", WINDOW_SIZE, WINDOW_SIZE, SDL_WINDOW_RESIZABLE
    );
    SDL_Renderer *renderer = SDL_CreateRenderer(window, NULL);
    SDL_Texture *texture = SDL_CreateTexture(
        renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, WINDOW_SIZE, WINDOW_SIZE
    );
    if (!SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND)) {
        fprintf(stderr, "Could not enable texture blending: %s\n", SDL_GetError());
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return EXIT_FAILURE;
    }

    // Your raw pixel buffer (Format: 0xAARRGGBB)
    size_t pixel_count = (size_t)WINDOW_SIZE * WINDOW_SIZE;
    uint32_t *pixels = calloc(pixel_count, sizeof(*pixels));
    if (pixels == NULL) {
        fprintf(stderr, "Could not allocate pixel buffer\n");
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return EXIT_FAILURE;
    }

    bool running = true;
    SDL_Event event;

    Game game;
    srand((unsigned int)time(NULL));
    game_init(&game);

    uint64_t last_counter = SDL_GetPerformanceCounter();
    double frequency = (double)SDL_GetPerformanceFrequency();
    float time_passed = 0.0f;

    Point last_tail = *get_item(&game.snake, 0);
    uint64_t last_tail_counter = last_counter;
    Direction frame_start_direction = game.direction;

    while (running) {
        while (SDL_PollEvent(&event)) {
            handle_event(&event, window, &game, frame_start_direction, &running);
        }

        uint64_t current_counter = SDL_GetPerformanceCounter();
        float delta_time = (float)((current_counter - last_counter) / frequency);
        // printf("fps: %f.2\n", 1.0/delta_time);
        last_counter = current_counter;
        if (delta_time > 0.05f) {
            delta_time = 0.05f;
        }
        time_passed += delta_time;
        if (time_passed >= 1.0f / game.speed) {
            frame_start_direction = game.direction;
            last_tail = *get_item(&game.snake, 0);
            last_tail_counter = current_counter;
            game_update(&game, &last_tail);
            time_passed -= 1.0f / game.speed;
            game_set_direction(&game, game.queued_direction, game.direction);
        }

        render_frame(
            pixels, renderer, texture, &game, WINDOW_SIZE, last_tail,
            last_tail_counter, current_counter, frequency
        );
    }

    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    queue_free(&game.snake);
    free(pixels);
    return 0;
}

void animation_init(Animation *animaiton, double duration) {
    animaiton->starting_counter = 0;
    animaiton->duration = duration;
    animaiton->active = false;
    animaiton->animation_start = 0;
}

float get_eased_animation_fraction(Animation *animation, uint64_t current_counter, double frequency)
{
    if (current_counter < animation->starting_counter) {
        return 0.0f;
    }

    double delta_time = (double)(current_counter - animation->starting_counter) / frequency;
    float progress = (float)(delta_time / animation->duration);
    if (progress >= 1.0f) {
        return 1.0f;
    }

    return progress * progress * (3.0f - 2.0f * progress);
}

void game_init(Game *game) {
    game->grid_size = INITIAL_GRID_SIZE;
    game->speed = INITIAL_SPEED; 
    game->direction = DIR_RIGHT;
    game->queued_direction = game->direction;
    queue_init(&game->snake, 2);
    queue_push(&game->snake, (Point){0, ceil((float)game->grid_size / 2) - 1});
    spawn_food(&game->food, game->grid_size, &game->snake);
    double growing_animation_duration = 0.5;
    animation_init(&(game->growing_animation), growing_animation_duration);
}

void game_reset(Game *game) {
    queue_free(&game->snake);
    game_init(game);
}

void game_set_direction(Game *game, Direction direction, Direction frame_start_direction) {
    bool reversing =
        (frame_start_direction == DIR_UP && direction == DIR_DOWN) ||
        (frame_start_direction == DIR_DOWN && direction == DIR_UP) ||
        (frame_start_direction == DIR_LEFT && direction == DIR_RIGHT) ||
        (frame_start_direction == DIR_RIGHT && direction == DIR_LEFT);

    if (!reversing) {
        game->direction = direction;
    }
    game->queued_direction = direction;
}

void game_update(Game *game, Point *last_tail) {
    if (!move_snake(&game->snake, game->direction, &game->food, game->grid_size)) {
        game_reset(game);
        return;
    }

    if (game->snake.length > game->grid_size * game->grid_size / 6) {
        game->growing_animation.animation_start = game->grid_size;
        game->growing_animation.starting_counter = SDL_GetPerformanceCounter();
        game->growing_animation.active = true;
        game->grid_size += 2;
        int shift_amount = 1;
        shift_snake(&game->snake, shift_amount, shift_amount);
        game->speed += 1.0f;
        game->food.x += shift_amount;
        game->food.y += shift_amount;
        last_tail->x += shift_amount;
        last_tail->y += shift_amount;
    }
}

void handle_event(
    const SDL_Event *event,
    SDL_Window *window,
    Game *game,
    Direction frame_start_direction,
    bool *running
) {
    if (event->type == SDL_EVENT_QUIT) {
        *running = false;
        return;
    }

    if (event->type == SDL_EVENT_WINDOW_RESIZED) {
        int width = event->window.data1;
        int height = event->window.data2;
        int square_size = width < height ? width : height;

        if (width > 0 && height > 0 && width != height) {
            SDL_SetWindowSize(window, square_size, square_size);
        }
        return;
    }

    if (event->type != SDL_EVENT_KEY_DOWN) {
        return;
    }

    switch (event->key.key) {
        case SDLK_ESCAPE:
            *running = false;
            break;
        case SDLK_UP:
            game_set_direction(game, DIR_UP, frame_start_direction);
            break;
        case SDLK_DOWN:
            game_set_direction(game, DIR_DOWN, frame_start_direction);
            break;
        case SDLK_LEFT:
            game_set_direction(game, DIR_LEFT, frame_start_direction);
            break;
        case SDLK_RIGHT:
            game_set_direction(game, DIR_RIGHT, frame_start_direction);
            break;
    }
}

void render_frame(
    uint32_t *pixels,
    SDL_Renderer *renderer,
    SDL_Texture *texture,
    Game *game,
    int window_size,
    Point last_tail,
    uint64_t last_tail_counter,
    uint64_t current_counter,
    double frequency
) {
    const uint32_t transparent_color = 0x00000000;
    const uint32_t snake_color = 0xFF999999;
    const uint32_t food_color = 0xFF990000;

    clear_pixels(pixels, window_size, transparent_color);
    float fill_ratio =
        1.0f - game->speed * (float)(current_counter - last_tail_counter) / (float)frequency;
    Point tail = *get_item(&game->snake, 0);
    Direction tail_direction = DIR_UP;
    if (tail.x > last_tail.x) {
        tail_direction = DIR_LEFT;
    } else if (tail.x < last_tail.x) {
        tail_direction = DIR_RIGHT;
    } else if (tail.y > last_tail.y) {
        tail_direction = DIR_UP;
    } else if (tail.y < last_tail.y) {
        tail_direction = DIR_DOWN;
    }

    Point head = *get_item(&game->snake, game->snake.length - 1);
    Direction head_direction = DIR_UP;
    if (1.3f - fill_ratio > 1.0f) {
        head_direction = game->direction;
    } else if (game->snake.length <= 1) {
        switch (tail_direction)
        {
        case DIR_UP:
            head_direction = DIR_DOWN;
            break;
        case DIR_DOWN:
            head_direction = DIR_UP;
            break;
        case DIR_LEFT:
            head_direction = DIR_RIGHT;
            break;
        case DIR_RIGHT:
            head_direction = DIR_LEFT;
            break;
        }
    } else {
        Point last_head = *get_item(&game->snake, game->snake.length - 2);
        if (head.x > last_head.x) {
            head_direction = DIR_RIGHT;
        } else if (head.x < last_head.x) {
            head_direction = DIR_LEFT;
        } else if (head.y > last_head.y) {
            head_direction = DIR_DOWN;
        } else if (head.y < last_head.y) {
            head_direction = DIR_UP;
        }
    }

    float tile_size = window_size / (float)game->grid_size;
    float tile_animation_size = tile_size;
    float window_offset = 0.0f;
    if (game->growing_animation.active) {
        float growing_animation_fraction = get_eased_animation_fraction(&game->growing_animation, current_counter, frequency);
        if (growing_animation_fraction >= 1) {
            growing_animation_fraction = 1;
            game->growing_animation.active = false;
        }
        int last_grid_size = game->growing_animation.animation_start;
        float animated_grid_size =
            last_grid_size + (game->grid_size - last_grid_size) * growing_animation_fraction;
        tile_animation_size = window_size / animated_grid_size;
        window_offset = -(game->grid_size - last_grid_size) *
            (1 - growing_animation_fraction) * tile_animation_size / 2;
    }

    draw_partial_tile(
        pixels, window_size, window_offset, last_tail.x, last_tail.y, tile_animation_size,
        snake_color, fill_ratio, tail_direction
    );
    draw_partial_tile(
        pixels, window_size, window_offset, head.x, head.y, tile_animation_size,
        snake_color, 1.3f - fill_ratio, head_direction
    );
    draw_snake(pixels, window_size, window_offset, &game->snake, tile_animation_size, snake_color);
    draw_tile(pixels, window_size, window_offset, game->food.x, game->food.y, tile_animation_size, food_color);

    SDL_UpdateTexture(texture, NULL, pixels, window_size * sizeof(uint32_t));
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    draw_grid(renderer, window_size, game->grid_size, window_offset, tile_animation_size);
    SDL_RenderTexture(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
}

void queue_init(PointQueue *queue, size_t initial_size) {
    queue->data = malloc(initial_size * sizeof(Point));
    if (queue->data == NULL) {
        fprintf(stderr, "Failed to allocate memory for queue\n");
        exit(EXIT_FAILURE);
    }
    queue->capacity = initial_size;
    queue->head = 0;
    queue->tail = 0;
    queue->length = 0;
}

void queue_free(PointQueue *queue) {
    free(queue->data);
    queue->data = NULL;
    queue->capacity = 0;
    queue->head = 0;
    queue->tail = 0;
    queue->length = 0;
}

void queue_push(PointQueue *queue, Point point) {
    if (queue->length == queue->capacity) {
        queue_resize(queue, queue->capacity * 2);
    }

    queue->data[queue->head] = point;
    queue->head = (queue->head + 1) % queue->capacity;
    queue->length++;
}

Point* queue_pop(PointQueue *queue) {
    if (queue->length == 0) {
        fprintf(stderr, "PointQueue is empty\n");
        exit(EXIT_FAILURE);
    }

    Point *point = &(queue->data[queue->tail]);
    queue->tail = (queue->tail + 1) % queue->capacity;
    queue->length--;
    return point;
}

Point* get_item(PointQueue *queue, size_t index) {
    if (index >= queue->length) {
        fprintf(stderr, "Index out of bounds\n");
        exit(EXIT_FAILURE);
    }
    return &(queue->data[(queue->tail + index) % queue->capacity]);
}

void queue_resize(PointQueue *queue, size_t new_size) {
    Point *new_data = malloc(new_size * sizeof(Point));
    if (new_data == NULL) {
        fprintf(stderr, "Failed to allocate memory for queue resize\n");
        exit(EXIT_FAILURE);
    }

    if (queue->length > new_size) {
        fprintf(stderr, "New size is smaller than current length\n");
        exit(EXIT_FAILURE);
    }

    for (size_t i = 0; i < queue->length; i++) {
        new_data[i] = queue->data[(queue->tail + i) % queue->capacity];
    }

    free(queue->data);
    queue->data = new_data;
    queue->capacity = new_size;
    queue->head = queue->length;
    queue->tail = 0;
}

void set_pixel(uint32_t *pixels, int window_size, int x, int y, uint32_t color) {
    if (x >= 0 && x < window_size && y >= 0 && y < window_size) {
        pixels[y * window_size + x] = color;
    }
}

void clear_pixels(uint32_t *pixels, int window_size, uint32_t color) {
    for (int i = 0; i < window_size * window_size; i++) {
        pixels[i] = color;
    }
}

void draw_grid(SDL_Renderer *renderer, int window_size, int grid_size, float window_offset, float tile_size) {
    int output_width;
    int output_height;
    if (!SDL_GetCurrentRenderOutputSize(renderer, &output_width, &output_height)) {
        fprintf(stderr, "Could not get renderer output size: %s\n", SDL_GetError());
        return;
    }
    if (output_width <= 0 || output_height <= 0) {
        return;
    }

    SDL_SetRenderDrawColor(renderer, 51, 51, 51, 255);
    for (int i = 0; i <= grid_size; i++) {
        float x = (i * tile_size + window_offset) * output_width / window_size;
        float y = (i * tile_size + window_offset) * output_height / window_size;
        SDL_RenderLine(renderer, x, 0, x, (float)(output_height - 1));
        SDL_RenderLine(renderer, 0, y, (float)(output_width - 1), y);
    }
}

void draw_rectangle(uint32_t *pixels, int window_size, float x, float y, float width, float height, uint32_t color) {
    int left = (int)floorf(x);
    int top = (int)floorf(y);
    int right = (int)ceilf(x + width);
    int bottom = (int)ceilf(y + height);
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > window_size) right = window_size;
    if (bottom > window_size) bottom = window_size;
    for (int pixel_x = left; pixel_x < right; pixel_x++) {
        for (int pixel_y = top; pixel_y < bottom; pixel_y++) {
            pixels[pixel_y * window_size + pixel_x] = color;
        }
    }
}

void draw_square(uint32_t *pixels, int window_size, float x, float y, float size, uint32_t color) {
    draw_rectangle(pixels, window_size, x, y, size, size, color);
}

void draw_tile(uint32_t *pixels, int window_size, float window_offset, int tile_x, int tile_y, float tile_size, uint32_t color) {
    float x = tile_x * tile_size + window_offset;
    float y = tile_y * tile_size + window_offset;
    draw_square(pixels, window_size, x, y, tile_size, color);
}

void draw_partial_tile(uint32_t *pixels, int window_size, float window_offset, int tile_x, int tile_y, float tile_size, uint32_t color, float fill_ratio, Direction direction) {
    float x = tile_x * tile_size + window_offset;
    float y = tile_y * tile_size + window_offset;
    float filled_size = tile_size * fill_ratio;
    float size_y = tile_size;
    float size_x = tile_size;

    switch (direction) {
        case DIR_UP:
            y += tile_size - filled_size;
            size_y = filled_size;
            break;
        case DIR_DOWN:
            size_y = filled_size;
            break;
        case DIR_RIGHT:
            size_x = filled_size;
            break;
        case DIR_LEFT:
            x += tile_size - filled_size;
            size_x = filled_size;
            break;
    }

    draw_rectangle(pixels, window_size, x, y, size_x, size_y, color);
}

void draw_snake(uint32_t *pixels, int window_size, float window_offset, PointQueue *snake, float tile_size, uint32_t color) {
    for (size_t i = 0; i < snake->length - 1; i++) {
        Point *point = get_item(snake, i);
        draw_tile(pixels, window_size, window_offset, point->x, point->y, tile_size, color);
    }
}

bool move_snake(PointQueue *snake, Direction direction, Point *food, int grid_size) {
    Point *head = get_item(snake, snake->length - 1);
    Point new_head = *head;

    switch (direction) {
        case DIR_UP:
            new_head.y -= 1;
            break;
        case DIR_DOWN:
            new_head.y += 1;
            break;
        case DIR_LEFT:
            new_head.x -= 1;
            break;
        case DIR_RIGHT:
            new_head.x += 1;
            break;
    }

    bool spawn_new_food = false;
    if (new_head.x == food->x && new_head.y == food->y) {
        spawn_new_food = true;
    } else {
        queue_pop(snake);
    }

    if (new_head.x < 0 || new_head.x >= grid_size || new_head.y < 0 || new_head.y >= grid_size) {
        return false; // Snake has hit the wall
    }
    for (size_t i = 0; i < snake->length; i++) {
        Point *point = get_item(snake, i);
        if (new_head.x == point->x && new_head.y == point->y) {
            return false; // Snake has hit itself
        }
    }

    queue_push(snake, new_head);
    if (spawn_new_food) {
        spawn_food(food, grid_size, snake);
    }
    return true;
}

void shift_snake(PointQueue *snake, int dx, int dy) {
    for (size_t i = 0; i < snake->length; i++) {
        Point *point = get_item(snake, i);
        point->x += dx;
        point->y += dy;
    }
}

void spawn_food(Point *food, int grid_size, PointQueue *snake) {
    bool valid_position = false;
    while (!valid_position) {
        food->x = rand() % grid_size;
        food->y = rand() % grid_size;
        valid_position = true;
        for (size_t i = 0; i < snake->length; i++) {
            Point *point = get_item(snake, i);
            if (food->x == point->x && food->y == point->y) {
                valid_position = false;
                break;
            }
        }
    }
}
