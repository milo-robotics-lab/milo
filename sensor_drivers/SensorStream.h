#pragma once

#include <cmath>
#include <cstdint>
#include <istream>
#include <string>

namespace milo {

// Each receiver owns one of these on its UDP worker. Commit the cursor
// only after validating the complete payload.
class SensorStream {
public:
    template<class Sample>
    bool header(std::istream& in, const char* expected, Sample& sample) const {
        std::string tag, frame;
        std::int64_t session, sequence;
        if (!(in >> tag >> session >> sequence >> sample.simulation_s >> frame) ||
            tag != expected || frame != Sample::frame_id || session <= 0 || sequence <= 0 ||
            !std::isfinite(sample.simulation_s) || sample.simulation_s < 0) return false;
        sample.session = session;
        sample.sequence = sequence;
        return sample.session > session_ ||
               (sample.session == session_ && sample.sequence > sequence_ && sample.simulation_s > time_);
    }

    template<class Sample>
    bool finish(std::istream& in, const Sample& sample) {
        std::string extra;
        if (in >> extra) return false;
        session_ = sample.session;
        sequence_ = sample.sequence;
        time_ = sample.simulation_s;
        return true;
    }

private:
    std::uint64_t session_ = 0, sequence_ = 0;
    double time_ = 0;
};

} // namespace milo
