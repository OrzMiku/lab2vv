#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_TGA
#define STBI_ONLY_PNG
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

// === macros ===
#define NORMAL_STRENGTH 1.0f

// === structs ===
typedef struct {
  int w;
  int h;
  unsigned char *pixels;
} ImageRGBA;

typedef struct {
  float x;
  float y;
  float z;
} Normal;

// === enums ===
typedef enum {
  MODE_MERS,
  MODE_NORMAL_FROM_HEIGHT,
} ConversionMode;

// === function declarations ===
void print_usage(const char *argv0);
ConversionMode parse_mode(const char *mode_str);
bool parse_strength(const char *strength_str, float *strength);
bool parse_scale(const char *scale_str, int *scale);
bool labpbr_to_vv(const char *src_path, const char *dst_path,
                  const ConversionMode mode, const float strength,
                  const int scale);
bool labpbr_s_to_mers(const char *src_path, const char *dst_path);
bool load_rgba(const char *path, ImageRGBA *image);
void free_rgba(ImageRGBA *image);
bool save_image(const char *path, const int w, const int h, const int channels,
                const unsigned char *pixels);
float get_height(const ImageRGBA *image, int x, int y);
void normalize(Normal *normal);
bool upscale(const ImageRGBA *src_image, ImageRGBA *dist_image, size_t factor);
bool labpbr_height_to_normal_scaled(const char *src_path, const char *dst_path,
                                    const float strength, const int scale);

int main(int argc, char **argv) {
  float strength = NORMAL_STRENGTH;
  int scale = 1;

  if ((argc >= 2 &&
       (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) ||
      argc < 4) {
    print_usage(argv[0]);
    return 1;
  }

  // parse mode
  const ConversionMode mode = parse_mode(argv[3]);
  if (mode == -1) {
    print_usage(argv[0]);
    return 1;
  }

  if (argc >= 5 && !parse_strength(argv[4], &strength)) {
    print_usage(argv[0]);
    return 1;
  }

  if (argc >= 6 && !parse_scale(argv[5], &scale)) {
    print_usage(argv[0]);
    return 1;
  }

  // convert
  if (labpbr_to_vv(argv[1], argv[2], mode, strength, scale)) {
    fprintf(stdout, "success: '%s' -> '%s'\n", argv[1], argv[2]);
  } else {
    fprintf(stderr, "conversion failed for '%s' -> '%s'\n", argv[1], argv[2]);
  }

  return 1;
}

void print_usage(const char *argv0) {
  fprintf(stderr, "usage: %s <src_path> <dst_path> <mode> [...args]\n", argv0);
  fprintf(stderr, "modes: \n");
  fprintf(stderr, " normal-from-height  convert labpbr height to vv normal\n");
  fprintf(stderr, "  args: \n");
  fprintf(stderr, "   - strength: positive float, default is %.3f\n",
          NORMAL_STRENGTH);
  fprintf(stderr, "   - scale:    positive integer, default is 1\n");
  fprintf(stderr, " mers                convert labpbr _s to vv mers\n");
}

ConversionMode parse_mode(const char *mode_str) {
  if (strcmp(mode_str, "mers") == 0) {
    return MODE_MERS;
  } else if (strcmp(mode_str, "normal-from-height") == 0) {
    return MODE_NORMAL_FROM_HEIGHT;
  } else {
    fprintf(stderr, "mode %s undefined\n", mode_str);
    return -1;
  };
}

bool parse_strength(const char *strength_str, float *strength) {
  char *end = NULL;
  float value = strtof(strength_str, &end);
  if (strength_str[0] == '\0' || end == strength_str || *end != '\0' ||
      value <= 0.0f) {
    fprintf(stderr, "invalid strength: %s\n", strength_str);
    return false;
  }

  *strength = value;
  return true;
}

bool parse_scale(const char *scale_str, int *scale) {
  char *end = NULL;
  long value = strtol(scale_str, &end, 10);
  if (scale_str[0] == '\0' || end == scale_str || *end != '\0' || value < 1 ||
      value > INT_MAX) {
    fprintf(stderr, "invalid scale: %s\n", scale_str);
    return false;
  }

  *scale = (int)value;
  return true;
}

bool labpbr_to_vv(const char *src_path, const char *dst_path,
                  const ConversionMode mode, const float strength,
                  const int scale) {
  switch (mode) {
  case MODE_MERS:
    return labpbr_s_to_mers(src_path, dst_path);
  case MODE_NORMAL_FROM_HEIGHT:
    return labpbr_height_to_normal_scaled(src_path, dst_path, strength, scale);
  default:
    return false;
  }
}

bool labpbr_s_to_mers(const char *src_path, const char *dst_path) {
  ImageRGBA src_image = {0, 0, NULL};
  unsigned char *dst_image = NULL;
  size_t pixel_count = 0;
  int ok = 0;

  // read from src_path
  if (!load_rgba(src_path, &src_image)) {
    fprintf(stderr, "failed to load %s\n", src_path);
    return false;
  }

  // conversion
  pixel_count = (size_t)src_image.w * (size_t)src_image.h;
  dst_image = (unsigned char *)malloc(pixel_count * 4); // 4 channels
  if (!dst_image) {
    fprintf(stderr, "failed to malloc memories for %s\n", dst_path);
    free_rgba(&src_image);
    return false;
  }

  for (size_t i = 0; i < pixel_count; i++) {
    // locate to current pixel start
    const unsigned char *s = src_image.pixels + (i * 4);
    unsigned char *d = dst_image + (i * 4);

    // convert _s to mers
    d[0] = s[1];
    d[1] = (s[3] == 0 || s[3] == 255) ? 0 : s[3];
    d[2] = 255 - s[0];
    d[3] = (s[2] >= 65) ? (unsigned char)(((s[2] - 65) * 255) / 190) : 0;
  }

  // save to dst_path
  ok = save_image(dst_path, src_image.w, src_image.h, 4, dst_image);

  if (!ok) {
    fprintf(stderr, "failed to write file %s\n", dst_path);
  }

  free(dst_image);
  free_rgba(&src_image);
  return ok;
}

bool labpbr_height_to_normal_scaled(const char *src_path, const char *dst_path,
                                    const float strength, const int scale) {
  ImageRGBA src_image = {0, 0, NULL};
  ImageRGBA src_image_scaled = {0, 0, NULL};
  const ImageRGBA *working_image = &src_image;
  unsigned char *dst_image = NULL;
  size_t pixel_count = 0;
  int ok = 0;

  // read from src_path
  if (!load_rgba(src_path, &src_image)) {
    fprintf(stderr, "failed to load %s\n", src_path);
    return false;
  }

  if (scale > 1) {
    if (!upscale(&src_image, &src_image_scaled, (size_t)scale)) {
      fprintf(stderr, "failed to upscale %s\n", src_path);
      free_rgba(&src_image);
      return false;
    }
    working_image = &src_image_scaled;
  }

  // conversion
  pixel_count = (size_t)working_image->w * (size_t)working_image->h;
  dst_image = (unsigned char *)malloc(pixel_count * 4); // 4 channels
  if (!dst_image) {
    fprintf(stderr, "failed to malloc memories for %s\n", dst_path);
    free_rgba(&src_image);
    if (working_image == &src_image_scaled) {
      free_rgba(&src_image_scaled);
    }
    return false;
  }

  const float inv_255 = 1.0f / 255.0f;
  const float sobel_scale = 1.0f / 8.0f;
  for (int y = 0; y < working_image->h; y++) {
    for (int x = 0; x < working_image->w; x++) {
      float tl = get_height(working_image, x - 1, y + 1); // Top Left
      float tc = get_height(working_image, x, y + 1);     // Top Center
      float tr = get_height(working_image, x + 1, y + 1); // Top Right
      float ml = get_height(working_image, x - 1, y);     // Mid Left
      float mr = get_height(working_image, x + 1, y);     // Mid Right
      float bl = get_height(working_image, x - 1, y - 1); // Bottom Left
      float bc = get_height(working_image, x, y - 1);     // Bottom Center
      float br = get_height(working_image, x + 1, y - 1); // Bottom Right

      // Sobel
      // dx = (tr + 2*mr + br) - (tl + 2*ml + bl)
      float dx = (tl + 2.0f * ml + bl) - (tr + 2.0f * mr + br);
      // dy = (bl + 2*bc + br) - (tl + 2*tc + tr)
      float dy = (bl + 2.0f * bc + br) - (tl + 2.0f * tc + tr);
      float strength_factor = strength * inv_255 * sobel_scale;

      float nx = dx * strength_factor;
      float ny = dy * strength_factor;
      float nz = 1.0f;

      Normal normal = {nx, ny, nz};
      normalize(&normal);

      size_t idx = ((size_t)y * working_image->w + x) * 4;
      dst_image[idx + 0] = (unsigned char)((normal.x * 0.5f + 0.5f) * 255.0f);
      dst_image[idx + 1] = (unsigned char)((normal.y * 0.5f + 0.5f) * 255.0f);
      dst_image[idx + 2] = (unsigned char)((normal.z * 0.5f + 0.5f) * 255.0f);
      dst_image[idx + 3] = 255;
    }
  }

  // save to dst_path
  ok = save_image(dst_path, working_image->w, working_image->h, 4, dst_image);

  if (!ok) {
    fprintf(stderr, "failed to write file %s\n", dst_path);
  }

  free(dst_image);
  free_rgba(&src_image);
  if (working_image == &src_image_scaled) {
    free_rgba(&src_image_scaled);
  }
  return ok;
}

bool load_rgba(const char *path, ImageRGBA *image) {
  // channels is unused, but is needed by stbi_load
  int _channels = 0;
  image->pixels =
      stbi_load(path, &image->w, &image->h, &_channels, STBI_rgb_alpha);
  return image->pixels != NULL;
}

void free_rgba(ImageRGBA *image) {
  if (image->pixels) {
    stbi_image_free(image->pixels);
    image->pixels = NULL;
  }
}

bool save_image(const char *path, const int w, const int h, const int channels,
                const unsigned char *pixels) {
  const char *ft = strrchr(path, '.');

  if (!ft) {
    fprintf(stderr, "unknown output filetype\n");
    return false;
  }

  if (strcmp(ft, ".tga") == 0) {
    return stbi_write_tga(path, w, h, channels, pixels) != 0;
  }

  if (strcmp(ft, ".png") == 0) {
    return stbi_write_png(path, w, h, channels, pixels, w * channels) != 0;
  }

  fprintf(stderr, "unknown output filetype %s\n", ft);
  return false;
}

float get_height(const ImageRGBA *image, int x, int y) {
  // todo: clamp function
  x = x < 0 ? 0 : x >= image->w ? image->w - 1 : x;
  y = y < 0 ? 0 : y >= image->h ? image->h - 1 : y;
  return image->pixels[(y * image->w + x) * 4 + 3];
}

void normalize(Normal *normal) {
  float xx = normal->x * normal->x;
  float yy = normal->y * normal->y;
  float zz = normal->z * normal->z;
  float len = sqrtf(xx + yy + zz);
  normal->x /= len;
  normal->y /= len;
  normal->z /= len;
}

bool upscale(const ImageRGBA *src_image, ImageRGBA *dst_image, size_t factor) {
  dst_image->w = src_image->w * factor;
  dst_image->h = src_image->h * factor;
  dst_image->pixels = (unsigned char *)malloc(4 * dst_image->w * dst_image->h);
  if (dst_image->pixels == NULL) {
    fprintf(stderr, "failed to malloc memories");
    return false;
  }
  for (size_t src_y = 0; src_y < src_image->h; src_y++) {
    for (size_t src_x = 0; src_x < src_image->w; src_x++) {
      unsigned char *src_pixel =
          src_image->pixels + (src_y * src_image->w + src_x) * 4;
      for (size_t dst_y = src_y * factor;
           dst_y < src_y * factor + factor && dst_y < dst_image->h; dst_y++) {
        for (size_t dst_x = src_x * factor;
             dst_x < src_x * factor + factor && dst_x < dst_image->w; dst_x++) {
          unsigned char *dst_pixel =
              dst_image->pixels + (dst_y * dst_image->w + dst_x) * 4;
          memcpy(dst_pixel, src_pixel, 4 * sizeof(char));
        }
      }
    }
  }
  return true;
}
