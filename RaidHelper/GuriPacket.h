#pragma once
#include <string>
#include <vector>

namespace Packet {
    class GuriPacket {
    public:
        static constexpr const char* Header = "guri";

        int type = 0;
        std::vector<std::string> fields;
    };
}
