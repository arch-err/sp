#define _GNU_SOURCE
#include "sp.h"
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <png.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <stdint.h>
#include <unistd.h>
#include "avatar.h"

static char *encode64(const unsigned char *data, size_t size) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (size > 8 * 1024 * 1024) return NULL;
    size_t length = 4 * ((size + 2) / 3);
    char *result = malloc(length + 1);
    if (!result) return NULL;
    for (size_t i = 0, out = 0; i < size; i += 3) {
        unsigned int value = (unsigned int)data[i] << 16;
        if (i + 1 < size) value |= (unsigned int)data[i + 1] << 8;
        if (i + 2 < size) value |= data[i + 2];
        result[out++] = digits[(value >> 18) & 63]; result[out++] = digits[(value >> 12) & 63];
        result[out++] = i + 1 < size ? digits[(value >> 6) & 63] : '=';
        result[out++] = i + 2 < size ? digits[value & 63] : '=';
    }
    result[length] = 0;
    return result;
}

static int transmit(int id, const unsigned char *rgba, int width, int height) {
    char *encoded = encode64(rgba, (size_t)width * height * 4);
    if (!encoded) return -1;
    size_t length = strlen(encoded);
    for (size_t offset = 0; offset < length; offset += 4096) {
        size_t chunk = length - offset > 4096 ? 4096 : length - offset;
        if (!offset) printf("\033_Ga=T,U=1,p=1,c=1,r=1,f=32,s=%d,v=%d,i=%d,q=2,m=%d;", width, height, id, offset + chunk < length);
        else printf("\033_Gm=%d,q=2;", offset + chunk < length);
        if (fwrite(encoded + offset, 1, chunk, stdout) != chunk) { free(encoded); return -1; }
        fputs("\033\\", stdout);
    }
    free(encoded);
    return ferror(stdout) ? -1 : 0;
}

static void utf8(uint32_t value) {
    unsigned char bytes[4]; size_t length;
    if (value < 0x80) { bytes[0] = (unsigned char)value; length = 1; }
    else if (value < 0x800) { bytes[0] = 0xc0 | (value >> 6); bytes[1] = 0x80 | (value & 63); length = 2; }
    else if (value < 0x10000) { bytes[0] = 0xe0 | (value >> 12); bytes[1] = 0x80 | ((value >> 6) & 63); bytes[2] = 0x80 | (value & 63); length = 3; }
    else { bytes[0] = 0xf0 | (value >> 18); bytes[1] = 0x80 | ((value >> 12) & 63); bytes[2] = 0x80 | ((value >> 6) & 63); bytes[3] = 0x80 | (value & 63); length = 4; }
    if (fwrite(bytes, 1, length, stdout) != length) return;
}

void graphics_place(int id, int row, int col, int cols, int rows) {
    // Virtual placements survive text clears; placeholders keep images attached
    // to the same grid as the native terminal UI.
    static const uint32_t marks[] = { 0x0305,0x030d,0x030e,0x0310,0x0312,0x033d,0x033e,0x033f,0x0346,0x034a,0x034b,0x034c,0x0350,0x0351,0x0352,0x0357,0x035b,0x0363,0x0364,0x0365,0x0366,0x0367,0x0368,0x0369 };
    if (cols > 24 || rows > 24) return;
    printf("\033_Ga=p,U=1,i=%d,p=1,c=%d,r=%d,q=2;\033\\", id, cols, rows);
    for (int y = 0; y < rows; ++y) {
        ui_position(row + y, col);
        printf("\033[38;2;%d;%d;%dm", (id >> 16) & 255, (id >> 8) & 255, id & 255);
        for (int x = 0; x < cols; ++x) { utf8(0x10eeee); utf8(marks[y]); utf8(marks[x]); }
    }
    fputs("\033[38;2;231;231;231m", stdout);
}

void graphics_delete(void) {
    printf("\033_Ga=d,d=I,i=%d,q=2;\033\\\033_Ga=d,d=I,i=%d,q=2;\033\\", SP_AVATAR_ID, SP_CLOCK_ID);
}

void screen_size(struct screen *screen) {
    struct winsize size = { 0 };
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0) {
        screen->cols = size.ws_col; screen->rows = size.ws_row;
        screen->cell_width = size.ws_col && size.ws_xpixel ? size.ws_xpixel / size.ws_col : 8;
        screen->cell_height = size.ws_row && size.ws_ypixel ? size.ws_ypixel / size.ws_row : 16;
    }
    if (screen->cell_width < 1) screen->cell_width = 8;
    if (screen->cell_height < 1) screen->cell_height = 16;
    screen->avatar_cols = (112 + screen->cell_width - 1) / screen->cell_width;
    screen->avatar_rows = (112 + screen->cell_height - 1) / screen->cell_height;
    if (screen->avatar_cols > 24) screen->avatar_cols = 24;
    if (screen->avatar_rows > 12) screen->avatar_rows = 12;
}

int graphics_avatar(struct screen *screen) {
    png_image image = { .version = PNG_IMAGE_VERSION };
    if (!png_image_begin_read_from_memory(&image, avatar_png, sizeof(avatar_png))) return -1;
    if (image.width > 2048 || image.height > 2048) { png_image_free(&image); return -1; }
    image.format = PNG_FORMAT_RGBA;
    unsigned char *pixels = malloc(PNG_IMAGE_SIZE(image));
    if (!pixels) { png_image_free(&image); return -1; }
    if (!png_image_finish_read(&image, NULL, pixels, 0, NULL)) {
        free(pixels); png_image_free(&image); return -1;
    }
    const int side = 128;
    unsigned char *circle = calloc((size_t)side * side, 4);
    if (!circle) { free(pixels); png_image_free(&image); return -1; }
    for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
        unsigned int sx = (unsigned int)x * image.width / side;
        unsigned int sy = (unsigned int)y * image.height / side;
        size_t src = ((size_t)sy * image.width + sx) * 4, dst = ((size_t)y * side + x) * 4;
        memcpy(circle + dst, pixels + src, 4);
        double dx = x + 0.5 - side / 2.0, dy = y + 0.5 - side / 2.0;
        double distance = sqrt(dx * dx + dy * dy);
        double alpha = fmax(0, fmin(1, side / 2.0 - distance));
        circle[dst + 3] = (unsigned char)(pixels[src + 3] * alpha);
        if (distance > side / 2.0 - 1.5 && alpha > 0) {
            circle[dst] = circle[dst + 1] = circle[dst + 2] = 34;
        }
    }
    int status = transmit(SP_AVATAR_ID, circle, side, side);
    free(circle); free(pixels); png_image_free(&image);
    screen->image_uploaded = status == 0;
    return status;
}

int graphics_clock(struct screen *screen, const char *clock, int row, int col) {
    if (strcmp(clock, screen->clock_value) != 0) {
        FT_Library library = NULL;
        FT_Face face = NULL;
        FcPattern *pattern = FcNameParse((const FcChar8 *)"monospace");
        if (!pattern) return -1;
        FcConfigSubstitute(NULL, pattern, FcMatchPattern); FcDefaultSubstitute(pattern);
        FcResult match_result;
        FcPattern *match = FcFontMatch(NULL, pattern, &match_result);
        FcPatternDestroy(pattern);
        FcChar8 *filename = NULL;
        if (!match || FcPatternGetString(match, FC_FILE, 0, &filename) != FcResultMatch) {
            if (match) FcPatternDestroy(match);
            return -1;
        }
        int width = screen->cell_width * SP_CLOCK_COLUMNS, height = screen->cell_height * 2;
        unsigned char *pixels = calloc((size_t)width * height, 4);
        int result = -1;
        if (!pixels || FT_Init_FreeType(&library) || FT_New_Face(library, (const char *)filename, 0, &face) ||
            FT_Set_Pixel_Sizes(face, 0, (FT_UInt)(height * 3 / 4))) goto cleanup;
        int advances = 0;
        for (const char *p = clock; *p; ++p) {
            if (FT_Load_Char(face, (unsigned char)*p, FT_LOAD_DEFAULT)) goto cleanup;
            advances += (int)(face->glyph->advance.x >> 6);
        }
        int pen = (width - advances) / 2;
        int baseline = height / 2 + (int)((face->size->metrics.ascender + face->size->metrics.descender) >> 7);
        for (const char *p = clock; *p; ++p) {
            if (FT_Load_Char(face, (unsigned char)*p, FT_LOAD_RENDER)) goto cleanup;
            FT_GlyphSlot glyph = face->glyph;
            for (unsigned int y = 0; y < glyph->bitmap.rows; ++y) for (unsigned int x = 0; x < glyph->bitmap.width; ++x) {
                int px = pen + glyph->bitmap_left + (int)x, py = baseline - glyph->bitmap_top + (int)y;
                if (px < 0 || px >= width || py < 0 || py >= height) continue;
                size_t index = ((size_t)py * width + (unsigned int)px) * 4;
                pixels[index] = pixels[index + 1] = pixels[index + 2] = 231;
                pixels[index + 3] = glyph->bitmap.buffer[(size_t)y * (size_t)glyph->bitmap.pitch + x];
            }
            pen += (int)(glyph->advance.x >> 6);
        }
        result = transmit(SP_CLOCK_ID, pixels, width, height);
        if (!result) snprintf(screen->clock_value, sizeof(screen->clock_value), "%s", clock);
cleanup:
        if (face) FT_Done_Face(face);
        if (library) FT_Done_FreeType(library);
        free(pixels); FcPatternDestroy(match);
        if (result) return -1;
    }
    graphics_place(SP_CLOCK_ID, row, col, SP_CLOCK_COLUMNS, 2);
    return 0;
}
