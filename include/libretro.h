#ifndef LIBRETRO_H__
#define LIBRETRO_H__
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define RETRO_API_VERSION 1
#define RETRO_ENVIRONMENT_SET_PIXEL_FORMAT 10
#define RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY 9
#define RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY 31
#define RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS 11
#define RETRO_PIXEL_FORMAT_0RGB1555 0
#define RETRO_PIXEL_FORMAT_XRGB8888 1
#define RETRO_PIXEL_FORMAT_RGB565 2

#define RETRO_DEVICE_JOYPAD 1
#define RETRO_DEVICE_ID_JOYPAD_B 0
#define RETRO_DEVICE_ID_JOYPAD_Y 1
#define RETRO_DEVICE_ID_JOYPAD_SELECT 2
#define RETRO_DEVICE_ID_JOYPAD_START 3
#define RETRO_DEVICE_ID_JOYPAD_UP 4
#define RETRO_DEVICE_ID_JOYPAD_DOWN 5
#define RETRO_DEVICE_ID_JOYPAD_LEFT 6
#define RETRO_DEVICE_ID_JOYPAD_RIGHT 7
#define RETRO_DEVICE_ID_JOYPAD_A 8
#define RETRO_DEVICE_ID_JOYPAD_X 9
#define RETRO_DEVICE_ID_JOYPAD_L 10
#define RETRO_DEVICE_ID_JOYPAD_R 11
#define RETRO_DEVICE_ID_JOYPAD_L2 12
#define RETRO_DEVICE_ID_JOYPAD_R2 13
#define RETRO_DEVICE_ID_JOYPAD_L3 14
#define RETRO_DEVICE_ID_JOYPAD_R3 15

struct retro_game_info {
  const char *path;
  const void *data;
  size_t size;
  const char *meta;
};
struct retro_system_info {
  const char *library_name;
  const char *library_version;
  const char *valid_extensions;
  bool need_fullpath;
  bool block_extract;
};
struct retro_game_geometry {
  unsigned base_width, base_height, max_width, max_height;
  float aspect_ratio;
};
struct retro_system_timing {
  double fps;
  double sample_rate;
};
struct retro_system_av_info {
  struct retro_game_geometry geometry;
  struct retro_system_timing timing;
};

typedef bool (*retro_environment_t)(unsigned cmd, void *data);
typedef void (*retro_video_refresh_t)(const void *data, unsigned width, unsigned height, size_t pitch);
typedef void (*retro_audio_sample_t)(int16_t left, int16_t right);
typedef size_t (*retro_audio_sample_batch_t)(const int16_t *data, size_t frames);
typedef void (*retro_input_poll_t)(void);
typedef int16_t (*retro_input_state_t)(unsigned port, unsigned device, unsigned index, unsigned id);

typedef void (*pfn_retro_init)(void);
typedef void (*pfn_retro_deinit)(void);
typedef unsigned (*pfn_retro_api_version)(void);
typedef void (*pfn_retro_get_system_info)(struct retro_system_info *);
typedef void (*pfn_retro_get_system_av_info)(struct retro_system_av_info *);
typedef void (*pfn_retro_set_environment)(retro_environment_t);
typedef void (*pfn_retro_set_video_refresh)(retro_video_refresh_t);
typedef void (*pfn_retro_set_audio_sample)(retro_audio_sample_t);
typedef void (*pfn_retro_set_audio_sample_batch)(retro_audio_sample_batch_t);
typedef void (*pfn_retro_set_input_poll)(retro_input_poll_t);
typedef void (*pfn_retro_set_input_state)(retro_input_state_t);
typedef void (*pfn_retro_set_controller_port_device)(unsigned, unsigned);
typedef bool (*pfn_retro_load_game)(const struct retro_game_info *);
typedef void (*pfn_retro_unload_game)(void);
typedef void (*pfn_retro_run)(void);
typedef void (*pfn_retro_reset)(void);

#endif
