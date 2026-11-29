// A tiny Wayland background: one color over every output, with one image in
// the middle. Omarchy's agent mode shows the logo and "AGENT" with it.
//
// Usage: omarchy-tiny-background <image.pam>
//
// The image is an 8-bit PAM file (magick in.png -depth 8 PAM:out.pam), shown
// centered at half its pixel size so it stays sharp on a 2x display. Its
// top-left pixel's color fills the rest. Nothing here decodes images or draws
// text, and the color fill is a single pixel the compositor stretches to the
// output (wp_viewporter), so the whole thing costs a few hundred kilobytes
// beyond the image itself.
#define _GNU_SOURCE
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

#include "viewporter-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

static struct wl_compositor *compositor;
static struct wl_subcompositor *subcompositor;
static struct wl_shm *shm;
static struct zwlr_layer_shell_v1 *layer_shell;
static struct wp_viewporter *viewporter;
static struct wl_buffer *color_buffer, *image_buffer;
static int image_width, image_height;
static int ready;  // set once the buffers exist; outputs announced before wait for it

struct output {
  struct output *next;
  uint32_t name;  // the registry global, to find it again when it goes away
  struct wl_output *wl_output;
  struct wl_surface *surface, *image_surface;
  struct wl_subsurface *subsurface;
  struct zwlr_layer_surface_v1 *layer_surface;
  struct wp_viewport *viewport, *image_viewport;
};

// A buffer holding a copy of these pixels. The compositor keeps the memory;
// this side lets go of its file and mapping once the pixels are in.
static struct wl_buffer *shm_buffer(int width, int height, const uint32_t *pixels) {
  size_t size = (size_t)width * height * 4;
  struct wl_buffer *buffer = NULL;
  int fd = memfd_create("omarchy-tiny-background", MFD_CLOEXEC);
  if (fd < 0)
    return NULL;
  void *data = ftruncate(fd, size) == 0 ? mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
  if (data != MAP_FAILED) {
    memcpy(data, pixels, size);
    munmap(data, size);
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
    buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width * 4, WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool);
  }
  close(fd);
  return buffer;
}

static void layer_configure(void *data, struct zwlr_layer_surface_v1 *layer_surface, uint32_t serial, uint32_t width, uint32_t height) {
  struct output *o = data;
  zwlr_layer_surface_v1_ack_configure(layer_surface, serial);
  if (width == 0 || height == 0)
    return;  // a size of 0 would be a viewporter protocol error
  wl_surface_attach(o->surface, color_buffer, 0, 0);
  wl_surface_damage(o->surface, 0, 0, INT32_MAX, INT32_MAX);
  wp_viewport_set_destination(o->viewport, width, height);
  if (o->image_surface) {
    // Half size, rounded up, so a 1-pixel side doesn't become a protocol error.
    int w = (image_width + 1) / 2, h = (image_height + 1) / 2;
    wl_subsurface_set_position(o->subsurface, ((int)width - w) / 2, ((int)height - h) / 2);
    wl_surface_attach(o->image_surface, image_buffer, 0, 0);
    wl_surface_damage(o->image_surface, 0, 0, INT32_MAX, INT32_MAX);
    wp_viewport_set_destination(o->image_viewport, w, h);
    wl_surface_commit(o->image_surface);
  }
  wl_surface_commit(o->surface);
}

static struct output *outputs;

// Everything shown on an output, released when its monitor goes away (or the
// compositor closes the surface), so plugging monitors in and out for days
// leaves nothing behind.
static void hide_on(struct output *o) {
  if (o->layer_surface)
    zwlr_layer_surface_v1_destroy(o->layer_surface);
  if (o->subsurface)
    wl_subsurface_destroy(o->subsurface);
  if (o->image_viewport)
    wp_viewport_destroy(o->image_viewport);
  if (o->image_surface)
    wl_surface_destroy(o->image_surface);
  if (o->viewport)
    wp_viewport_destroy(o->viewport);
  if (o->surface)
    wl_surface_destroy(o->surface);
  o->layer_surface = NULL;
  o->subsurface = NULL;
  o->image_viewport = o->viewport = NULL;
  o->image_surface = o->surface = NULL;
}

static void layer_closed(void *data, struct zwlr_layer_surface_v1 *layer_surface) {
  (void)layer_surface;
  hide_on(data);
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {layer_configure, layer_closed};

static void show_on(struct output *o) {
  struct wl_region *empty = wl_compositor_create_region(compositor);
  o->surface = wl_compositor_create_surface(compositor);
  o->viewport = wp_viewporter_get_viewport(viewporter, o->surface);
  wl_surface_set_input_region(o->surface, empty);
  if (image_buffer) {
    o->image_surface = wl_compositor_create_surface(compositor);
    o->image_viewport = wp_viewporter_get_viewport(viewporter, o->image_surface);
    o->subsurface = wl_subcompositor_get_subsurface(subcompositor, o->image_surface, o->surface);
    wl_surface_set_input_region(o->image_surface, empty);
  }
  wl_region_destroy(empty);
  o->layer_surface = zwlr_layer_shell_v1_get_layer_surface(layer_shell, o->surface, o->wl_output,
                                                           ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "omarchy-tiny-background");
  zwlr_layer_surface_v1_set_anchor(o->layer_surface, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
                                                         ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
  zwlr_layer_surface_v1_set_exclusive_zone(o->layer_surface, -1);
  zwlr_layer_surface_v1_add_listener(o->layer_surface, &layer_listener, o);
  wl_surface_commit(o->surface);
}

static void registry_global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version) {
  if (strcmp(interface, wl_compositor_interface.name) == 0) {
    compositor = wl_registry_bind(registry, name, &wl_compositor_interface, version < 4 ? version : 4);
  } else if (strcmp(interface, wl_subcompositor_interface.name) == 0) {
    subcompositor = wl_registry_bind(registry, name, &wl_subcompositor_interface, 1);
  } else if (strcmp(interface, wl_shm_interface.name) == 0) {
    shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
  } else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
    layer_shell = wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, 1);
  } else if (strcmp(interface, wp_viewporter_interface.name) == 0) {
    viewporter = wl_registry_bind(registry, name, &wp_viewporter_interface, 1);
  } else if (strcmp(interface, wl_output_interface.name) == 0) {
    struct output *o = calloc(1, sizeof *o);
    if (!o)
      return;
    o->name = name;
    // Version 3 lets the output be released when its monitor goes.
    o->wl_output = wl_registry_bind(registry, name, &wl_output_interface, version < 3 ? version : 3);
    o->next = outputs;
    outputs = o;
    // A monitor plugged in later is shown at once; the ones there at start
    // wait until the buffers exist.
    if (ready)
      show_on(o);
  }
}

static void registry_global_remove(void *data, struct wl_registry *registry, uint32_t name) {
  (void)data;
  (void)registry;
  for (struct output **link = &outputs; *link; link = &(*link)->next) {
    struct output *o = *link;
    if (o->name == name) {
      hide_on(o);
      if (wl_output_get_version(o->wl_output) >= 3)
        wl_output_release(o->wl_output);
      else
        wl_output_destroy(o->wl_output);
      *link = o->next;
      free(o);
      return;
    }
  }
}

static const struct wl_registry_listener registry_listener = {registry_global, registry_global_remove};

// Reads a PAM image (what `magick in.png PAM:out.pam` writes): a short text
// header giving WIDTH, HEIGHT and DEPTH (3 for RGB, 4 for RGBA, at MAXVAL 255),
// then the pixels, which come back as XRGB8888 for the compositor. Alpha is
// ignored: the image should already be drawn on its background.
static uint32_t *load_pam(const char *path, int *width, int *height) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  char line[128];
  int depth = 0, maxval = 0, ok = fgets(line, sizeof line, f) && strncmp(line, "P7", 2) == 0;
  *width = *height = 0;
  while (ok && fgets(line, sizeof line, f) && strncmp(line, "ENDHDR", 6) != 0) {
    sscanf(line, "WIDTH %d", width);
    sscanf(line, "HEIGHT %d", height);
    sscanf(line, "DEPTH %d", &depth);
    sscanf(line, "MAXVAL %d", &maxval);
  }
  uint32_t *pixels = NULL;
  if (ok && *width > 0 && *height > 0 && *width <= 16384 && *height <= 16384 && depth >= 1 && depth <= 4 && maxval == 255) {
    size_t count = (size_t)*width * *height;
    unsigned char *raw = malloc(count * depth);
    pixels = malloc(count * 4);
    if (raw && pixels && fread(raw, depth, count, f) == count) {
      for (size_t i = 0; i < count; i++) {
        // Grayscale (DEPTH 1, or 2 with alpha) or RGB (3, or 4 with alpha).
        unsigned char *p = raw + i * depth;
        unsigned char *rgb = depth < 3 ? (unsigned char[]){p[0], p[0], p[0]} : p;
        pixels[i] = 0xff000000u | (uint32_t)rgb[0] << 16 | (uint32_t)rgb[1] << 8 | rgb[2];
      }
    } else {
      free(pixels);
      pixels = NULL;
    }
    free(raw);
  }
  fclose(f);
  return pixels;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "Usage: %s <image.pam>\n", argv[0]);
    return 2;
  }
  // The rest of the screen takes the image's top-left color; without a
  // readable image, it's black.
  uint32_t *image = load_pam(argv[1], &image_width, &image_height);
  uint32_t color = image ? image[0] : 0xff000000u;

  struct wl_display *display = wl_display_connect(NULL);
  if (!display) {
    fprintf(stderr, "No Wayland display\n");
    return 1;
  }
  struct wl_registry *registry = wl_display_get_registry(display);
  wl_registry_add_listener(registry, &registry_listener, NULL);
  wl_display_roundtrip(display);
  if (!compositor || !subcompositor || !shm || !layer_shell || !viewporter) {
    fprintf(stderr, "The compositor lacks layer shell or viewporter\n");
    return 1;
  }

  color_buffer = shm_buffer(1, 1, &color);
  if (!color_buffer) {
    fprintf(stderr, "Couldn't make a shared memory buffer\n");
    return 1;
  }
  if (image) {
    image_buffer = shm_buffer(image_width, image_height, image);
    free(image);
    malloc_trim(0);  // the decoded copy is in the shared buffer now; give it back
  }

  ready = 1;
  for (struct output *o = outputs; o; o = o->next)
    show_on(o);
  while (wl_display_dispatch(display) != -1) {
  }
  return 0;
}
