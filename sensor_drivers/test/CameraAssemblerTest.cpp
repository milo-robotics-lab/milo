#include "CameraAssembler.h"
#include <gtest/gtest.h>
#include <array>

namespace {
using milo::CameraAssembler;
using Packet = std::array<std::uint8_t, CameraAssembler::packetSize>;

Packet packet(unsigned sequence, unsigned index) {
    Packet data{'M', 'L', '0', '1'};
    data[11] = static_cast<std::uint8_t>(sequence);
    data[13] = static_cast<std::uint8_t>(index);
    std::fill(data.begin() + 14, data.end(), static_cast<std::uint8_t>(index));
    return data;
}

TEST(CameraAssemblerTest, PublishesOnlyAfterAllChunksArriveInAnyOrder) {
    CameraAssembler assembler;
    for (int i = 15; i > 0; --i)
        EXPECT_FALSE(assembler.accept(packet(1, i).data(), Packet{}.size()));
    auto frame = assembler.accept(packet(1, 0).data(), Packet{}.size());
    ASSERT_TRUE(frame);
    EXPECT_EQ(frame->sequence, 1u);
    ASSERT_EQ(frame->rgb8->size(), 921600u);
    for (unsigned i = 0; i < 16; ++i)
        EXPECT_EQ(frame->rgb8->at(i * CameraAssembler::payload), i);
}

TEST(CameraAssemblerTest, DuplicatesCannotCompleteOrRepublishAFrame) {
    CameraAssembler assembler;
    for (unsigned i = 0; i < 16; ++i) {
        auto data = packet(2, i);
        EXPECT_EQ(assembler.accept(data.data(), data.size()).has_value(), i == 15);
        EXPECT_FALSE(assembler.accept(data.data(), data.size()));
    }
}

TEST(CameraAssemblerTest, NewFrameDiscardsAnIncompletePredecessor) {
    CameraAssembler assembler;
    for (unsigned i = 0; i < 15; ++i)
        EXPECT_FALSE(assembler.accept(packet(1, i).data(), Packet{}.size()));
    EXPECT_FALSE(assembler.accept(packet(2, 15).data(), Packet{}.size()));
    EXPECT_FALSE(assembler.accept(packet(1, 15).data(), Packet{}.size()));
    for (unsigned i = 0; i < 15; ++i)
        EXPECT_EQ(assembler.accept(packet(2, i).data(), Packet{}.size()).has_value(), i == 14);
}

TEST(CameraAssemblerTest, MalformedPacketsCannotAdvanceSequence) {
    CameraAssembler assembler;
    auto bad = packet(9, 16);
    EXPECT_FALSE(assembler.accept(bad.data(), bad.size()));
    bad[13] = 0;
    EXPECT_FALSE(assembler.accept(bad.data(), bad.size() - 1));
    bad[0] = 0;
    EXPECT_FALSE(assembler.accept(bad.data(), bad.size()));
    for (unsigned i = 0; i < 16; ++i)
        EXPECT_EQ(assembler.accept(packet(1, i).data(), Packet{}.size()).has_value(), i == 15);
}
} // namespace
