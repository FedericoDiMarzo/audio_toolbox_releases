#include "audio_toolbox/static/seekable_audio_buffer_static.hpp"

#include <gtest/gtest.h>

#include "test_utilities.hpp"

using namespace audio_toolbox;

const uint32_t BUFF_LEN = 256;
const uint32_t BLOCK_LEN = 16;

class SeekableAudioBufferStaticTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        white_noise.process(mono_buff.get_write_ptr(), BUFF_LEN, 1.0f);
    }

    void TearDown() override {}

    WhiteNoiseGen white_noise;
    unsigned int sample_rate = 16000;
    SeekableAudioBufferStatic<BUFF_LEN, BLOCK_LEN> mono_buff;
    std::array<real_type, BLOCK_LEN> block_buff;
};

TEST_F(SeekableAudioBufferStaticTest, Constructor)
{
    EXPECT_EQ(mono_buff.get_len(), BUFF_LEN);
    EXPECT_EQ(mono_buff.get_block_len(), BLOCK_LEN);
    EXPECT_EQ(mono_buff.get_samples_left(), BUFF_LEN);
    EXPECT_EQ(mono_buff.get_channels(), 1);
}

TEST_F(SeekableAudioBufferStaticTest, Update)
{
    auto* ptr_0 = mono_buff.get_seek_ptr();
    mono_buff.update();
    auto* ptr_1 = mono_buff.get_seek_ptr();
    EXPECT_EQ(ptr_0 + BLOCK_LEN, ptr_1);
    EXPECT_EQ(mono_buff.get_samples_left(), BUFF_LEN - BLOCK_LEN);
}

TEST_F(SeekableAudioBufferStaticTest, Reset)
{
    auto* ptr_0 = mono_buff.get_seek_ptr();
    mono_buff.update();
    mono_buff.reset();
    auto* ptr_1 = mono_buff.get_seek_ptr();
    EXPECT_EQ(ptr_0, ptr_1);
    EXPECT_EQ(mono_buff.get_samples_left(), BUFF_LEN);
}

TEST_F(SeekableAudioBufferStaticTest, CopyBlockTo)
{
    mono_buff.update();
    mono_buff.copy_block_to(block_buff.data());
    expect_all_near(block_buff.data(), mono_buff.get_seek_ptr(), BLOCK_LEN, 1e-6);
}

/**
 * @brief Steps through two full loops and checks that every block copied by
 * copy_block_to() lies inside the loop and matches the buffer contents.
 */
template <uint32_t LEN, uint32_t CHANNELS>
static void expect_blocks_inside_loop(SeekableAudioBufferStatic<LEN, BLOCK_LEN, CHANNELS>& buff, uint32_t loop_len)
{
    const real_type* start = buff.get_read_ptr();
    std::array<real_type, BLOCK_LEN * CHANNELS> block;
    const uint32_t num_updates = 2 * (loop_len / BLOCK_LEN + 1);
    for (uint32_t i = 0; i < num_updates; ++i)
    {
        const auto offset = static_cast<uint32_t>(buff.get_seek_ptr() - start);
        ASSERT_LE(offset + BLOCK_LEN * CHANNELS, loop_len * CHANNELS) << "update " << i;
        EXPECT_EQ(buff.get_samples_left(), loop_len - offset / CHANNELS) << "update " << i;
        buff.copy_block_to(block.data());
        expect_all_near(block.data(), start + offset, BLOCK_LEN * CHANNELS, 1e-6);
        buff.update();
    }
}

TEST(SeekableAudioBufferStaticLoopTest, BufferLenNotMultipleOfBlock)
{
    SeekableAudioBufferStatic<250, BLOCK_LEN> buff;
    expect_blocks_inside_loop(buff, 250);
}

TEST(SeekableAudioBufferStaticLoopTest, BufferLenMultipleOfBlock)
{
    SeekableAudioBufferStatic<BUFF_LEN, BLOCK_LEN> buff;
    expect_blocks_inside_loop(buff, BUFF_LEN);
}

TEST(SeekableAudioBufferStaticLoopTest, StereoBufferLenNotMultipleOfBlock)
{
    SeekableAudioBufferStatic<250, BLOCK_LEN, 2> buff;
    expect_blocks_inside_loop(buff, 250);
}

TEST(SeekableAudioBufferStaticLoopTest, LoopLenNotMultipleOfBlock)
{
    SeekableAudioBufferStatic<BUFF_LEN, BLOCK_LEN> buff;
    buff.set_loop_len(40);
    expect_blocks_inside_loop(buff, 40);
}

TEST(SeekableAudioBufferStaticLoopTest, LoopShorterThanBlockIsZeroPadded)
{
    const uint32_t len = 10;
    SeekableAudioBufferStatic<len, BLOCK_LEN> buff;
    std::fill(buff.get_write_ptr(), buff.get_write_ptr() + len, 1.0f);
    std::array<real_type, BLOCK_LEN> block;
    block.fill(-1.0f);
    for (uint32_t i = 0; i < 3; ++i)
    {
        buff.copy_block_to(block.data());
        for (uint32_t n = 0; n < BLOCK_LEN; ++n)
        {
            EXPECT_EQ(block[n], n < len ? 1.0f : 0.0f) << "update " << i << " sample " << n;
        }
        buff.update();
        EXPECT_EQ(buff.get_seek_ptr(), buff.get_read_ptr());
    }
}
