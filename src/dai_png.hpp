// Pictures in files and in memory: PNG in and out, JPEG in.
#ifndef DAI_PNG_HPP
#define DAI_PNG_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace daiimg {

/* A note inside the file, for tools: a tEXt chunk in front of the pixels. */
struct PngText {
    std::string key, value;
};

/* 8 bit RGB from tightly packed RGBA rows; alpha is dropped. */
std::vector<uint8_t> encode_png_rgb(const uint8_t *rgba, uint32_t w, uint32_t h, const PngText *text = nullptr);
/* The same with its alpha: pictures of leaves, which are cut out along it. */
std::vector<uint8_t> encode_png_rgba(const uint8_t *rgba, uint32_t w, uint32_t h, const PngText *text = nullptr);
bool write_png_rgba(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h, const PngText *text = nullptr);
bool write_png_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h, const PngText *text = nullptr);

/* The note with this key without reading the pixels, or nothing. */
std::string read_png_text(const char *path, const std::string &key);

/* PNG or JPEG, told apart by their first bytes, as RGBA8. */
bool read_png(const uint8_t *file, size_t size, std::vector<uint8_t> &rgba, uint32_t *w, uint32_t *h, char *err,
              size_t err_len);
bool read_png_file(const char *path, std::vector<uint8_t> &rgba, uint32_t *w, uint32_t *h, char *err,
                   size_t err_len);

/* The first channel of a PNG with all its 16 bits, for measured values such as
 * heights; 8 bit files are stretched to the full range. */
bool read_png_grey16(const uint8_t *file, size_t size, std::vector<uint16_t> &grey, uint32_t *w, uint32_t *h, char *err,
                     size_t err_len);

bool read_jpeg(const uint8_t *file, size_t size, std::vector<uint8_t> &rgba, uint32_t *w, uint32_t *h, char *err,
               size_t err_len);
bool read_jpeg_file(const char *path, std::vector<uint8_t> &rgba, uint32_t *w, uint32_t *h, char *err,
                    size_t err_len);

/* What inflate wants free behind its output while it works: `out` with this much
 * more reserved than comes out of it never has to move. */
const size_t INFLATE_ROOM = 320;
/* A bare DEFLATE stream, src/dai_inflate.cpp; gives up once `out` holds more than `limit`. */
bool inflate_raw(const uint8_t *data, size_t size, std::vector<uint8_t> &out, size_t limit);
/* The packed bytes of a zlib stream. */
bool inflate_zlib(const uint8_t *data, size_t size, std::vector<uint8_t> &out);

bool write_ppm_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);

} // namespace daiimg

#endif
