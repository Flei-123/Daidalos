// Finishes pictures and writes them into the film's file on a thread of its own, while
// the renderer is already drawing the next ones.
#ifndef DAI_FILM_DARKROOM_HPP
#define DAI_FILM_DARKROOM_HPP

#include "encoder.hpp"
#include "finisher.hpp"
#include "spent.hpp"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace daifilm {

class Darkroom {
public:
    // The titles belong to the darkroom's thread until it is closed.
    Darkroom(const Film &film, Titles &titles, Encoder &encoder);
    // Drops what is still waiting; close() is the way to keep it.
    ~Darkroom();
    Darkroom(const Darkroom &) = delete;
    Darkroom &operator=(const Darkroom &) = delete;

    // Plates in the order of their pictures. Waits while there is too much to do. False
    // once anything has failed.
    bool take(Plate &&plate, std::string *error);
    // Waits until everything is written.
    bool close(std::string *error);

    // The clocks `finish` and `encode`, once it is closed.
    const Spent &spent() const { return spent_; }

private:
    void work();
    bool develop(const Plate &plate);
    void stop(bool at_once);

    Finisher finisher_;
    Encoder &encoder_;
    Spent spent_;
    std::mutex mutex_;                  // guards what follows
    std::condition_variable changed_;
    std::deque<Plate> waiting_;
    bool closed_ = false, failed_ = false;
    std::string problem_;
    std::thread thread_;
};

}  // namespace daifilm

#endif
