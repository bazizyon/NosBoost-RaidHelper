#pragma once
#include "EntityType.h"
#include <string>

namespace Packet {
    class SayPacket {
    public:
        static constexpr const char* Header = "say";

        EntityType entityType = EntityType::Player;
        long entityID = 0;
        int speakType = 0;
        std::string message;
    };
}
