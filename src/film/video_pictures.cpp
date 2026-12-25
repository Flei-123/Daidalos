// A recording as PNG or JPEG pictures: a numbered folder, or one still picture.
#include "video_source.hpp"

#include "gputex/picture.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <dirent.h>

namespace daifilm {
namespace {

// Runs of digits compare as numbers, so that f9 comes before f10.
bool in_reading_order(const std::string &a, const std::string &b) {
    size_t i = 0, k = 0;
    const auto digit = [](char c) { return std::isdigit((unsigned char)c) != 0; };
    while (i < a.size() && k < b.size()) {
        if (!digit(a[i]) || !digit(b[k])) {
            if (a[i] != b[k]) return a[i] < b[k];
            ++i;
            ++k;
            continue;
        }
        size_t end_a = i, end_b = k;
        while (end_a < a.size() && digit(a[end_a])) ++end_a;
        while (end_b < b.size() && digit(b[end_b])) ++end_b;
        while (i + 1 < end_a && a[i] == '0') ++i;
        while (k + 1 < end_b && b[k] == '0') ++k;
        if (end_a - i != end_b - k) return end_a - i < end_b - k;
        const int order = a.compare(i, end_a - i, b, k, end_b - k);
        if (order) return order < 0;
        i = end_a;
        k = end_b;
    }
    return a.size() - i < b.size() - k;
}

bool read_file(const std::string &path, std::vector<uint8_t> *out) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out->clear();
    uint8_t buffer[65536];
    for (size_t n; (n = std::fread(buffer, 1, sizeof(buffer), f)) > 0;) out->insert(out->end(), buffer, buffer + n);
    std::fclose(f);
    return true;
}

class Pictures : public VideoSource {
public:
    bool open(const std::string &path, double fps, std::string *error) {
        DIR *dir = opendir(path.c_str());
        if (dir) {
            for (const dirent *e = readdir(dir); e; e = readdir(dir))
                if (is_picture_name(e->d_name)) files_.push_back(path + "/" + e->d_name);
            closedir(dir);
        } else {
            files_.push_back(path);
        }
        if (files_.empty()) {
            *error = "no PNG or JPEG pictures in " + path;
            return false;
        }
        std::sort(files_.begin(), files_.end(), in_reading_order);
        count_ = (long)files_.size();
        rate_ = fps;
        const Frame *first = read(0, error);
        if (!first) return false;
        width_ = first->width;
        height_ = first->height;
        return true;
    }

    const Frame *read(long index, std::string *error) override {
        if (index == current_) return &frame_;
        const std::string &path = files_[(size_t)index];
        std::vector<uint8_t> bytes;
        gputex::Picture picture;
        std::string why;
        if (!read_file(path, &bytes) || !gputex::read_picture(bytes.data(), bytes.size(), &picture, &why)) {
            *error = "cannot read " + path + (why.empty() ? "" : ": " + why);
            return nullptr;
        }
        if (width_ && (picture.w != width_ || picture.h != height_)) {
            *error = path + " has another size than the first picture";
            return nullptr;
        }
        frame_.width = picture.w;
        frame_.height = picture.h;
        frame_.rgb.resize((size_t)picture.w * picture.h * 3);
        for (size_t i = 0; i < frame_.rgb.size() / 3; ++i)
            std::copy_n(&picture.rgba[i * 4], 3, &frame_.rgb[i * 3]);
        current_ = index;
        return &frame_;
    }

private:
    std::vector<std::string> files_;
    Frame frame_;
    long current_ = -1;
};

}  // namespace

bool is_picture_name(const std::string &name) {
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos) return false;
    std::string end = name.substr(dot + 1);
    for (char &c : end) c = (char)std::tolower((unsigned char)c);
    return end == "png" || end == "jpg" || end == "jpeg";
}

std::unique_ptr<VideoSource> open_pictures(const std::string &path, double fps, std::string *error) {
    auto pictures = std::make_unique<Pictures>();
    if (!pictures->open(path, fps, error)) return nullptr;
    return pictures;
}

}  // namespace daifilm
