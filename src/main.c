#include <math.h>
#include <stdbool.h>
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
#define NORMAL_STRENGTH 1.0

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
bool labpbr_to_vv(const char *src_path, const char *dst_path,
                  const ConversionMode mode);
bool labpbr_s_to_mers(const char *src_path, const char *dst_path);
bool labpbr_height_to_normal(const char *src_path, const char *dst_path);
bool load_rgba(const char *path, ImageRGBA *image);
void free_rgba(ImageRGBA *image);
bool save_image(const char *path, const int w, const int h, const int channels,
                const unsigned char *pixels);
float get_height(const ImageRGBA *image, int x, int y);
void normalize(Normal *normal);

int main(int argc, char **argv) {
  if (argc != 4 || strcmp(argv[1], "-h") == 0 ||
      strcmp(argv[1], "--help") == 0) {
    print_usage(argv[0]);
    return 1;
  }

  // parse mode
  const ConversionMode mode = parse_mode(argv[3]);
  if (mode == -1) {
    print_usage(argv[0]);
    return 1;
  }

  // convert
  if (labpbr_to_vv(argv[1], argv[2], mode)) {
    fprintf(stdout, "success: '%s' -> '%s'\n", argv[1], argv[2]);
  } else {
    fprintf(stderr, "conversion failed for '%s' -> '%s'\n", argv[1], argv[2]);
  }

  return 1;
}

void print_usage(const char *argv0) {
  fprintf(stderr, "usage: %s <src_path> <dst_path> <mode>\n", argv0);
  fprintf(stderr, "modes: \n");
  fprintf(stderr, " normal-from-height  convert labpbr height to vv normal\n");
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

bool labpbr_to_vv(const char *src_path, const char *dst_path,
                  const ConversionMode mode) {
  switch (mode) {
  case MODE_MERS:
    return labpbr_s_to_mers(src_path, dst_path);
  case MODE_NORMAL_FROM_HEIGHT:
    return labpbr_height_to_normal(src_path, dst_path);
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

bool labpbr_height_to_normal(const char *src_path, const char *dst_path) {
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

  for (int y = 0; y < src_image.h; y++) {
    for (int x = 0; x < src_image.w; x++) {
      float hL = get_height(&src_image, x - 1, y);
      float hR = get_height(&src_image, x + 1, y);
      float hD = get_height(&src_image, x, y - 1);
      float hU = get_height(&src_image, x, y + 1);

      float dx = (hL - hR) * NORMAL_STRENGTH * 0.003922;
      float dy = (hD - hU) * NORMAL_STRENGTH * 0.003922;
      float dz = 1.0;

      Normal normal = {dx, dy, dz};
      normalize(&normal);

      size_t idx = ((y * src_image.w) + x) * 4;
      dst_image[idx + 0] = (unsigned char)((normal.x * 0.5 + 0.5) * 255);
      dst_image[idx + 1] = (unsigned char)((normal.y * 0.5 + 0.5) * 255);
      dst_image[idx + 2] = (unsigned char)((normal.z * 0.5 + 0.5) * 255);
      dst_image[idx + 3] = 255;
    }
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
