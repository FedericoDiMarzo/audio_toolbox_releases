#include "audio_toolbox/core/seekable_audio_buffer.hpp"

#include <gtest/gtest.h>

#include "test_utilities.hpp"

using namespace audio_toolbox;

const uint32_t BUFF_LEN = 256;
const uint32_t UPDATE_LEN = 16;

class SeekableAudioBufferTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        white_noise.process(mono_buff.get_write_ptr(), BUFF_LEN, 1.0f);
    }

    void TearDown() override {}

    WhiteNoiseGen white_noise;
    unsigned int sample_rate = 16000;
    SeekableAudioBuffer mono_buff{ BUFF_LEN, 1, UPDATE_LEN };
    std::array<real_type, UPDATE_LEN> block_buff;
};

TEST_F(SeekableAudioBufferTest, Constructor)
{
    EXPECT_EQ(mono_buff.get_num_samples(), BUFF_LEN);
    EXPECT_EQ(mono_buff.get_update_block_len(), UPDATE_LEN);
    EXPECT_EQ(mono_buff.get_samples_left(), BUFF_LEN);
    EXPECT_EQ(mono_buff.get_num_channels(), 1);
}

TEST_F(SeekableAudioBufferTest, Update)
{
    auto* ptr_0 = mono_buff.get_seek_ptr();
    mono_buff.update();
    auto* ptr_1 = mono_buff.get_seek_ptr();
    EXPECT_EQ(ptr_0 + UPDATE_LEN, ptr_1);
    EXPECT_EQ(mono_buff.get_samples_left(), BUFF_LEN - UPDATE_LEN);
}

TEST_F(SeekableAudioBufferTest, Reset)
{
    auto* ptr_0 = mono_buff.get_seek_ptr();
    mono_buff.update();
    mono_buff.reset();
    auto* ptr_1 = mono_buff.get_seek_ptr();
    EXPECT_EQ(ptr_0, ptr_1);
    EXPECT_EQ(mono_buff.get_samples_left(), BUFF_LEN);
}

TEST_F(SeekableAudioBufferTest, CopyBlockTo)
{
    mono_buff.update();
    mono_buff.copy_block_to(block_buff.data());
    expect_all_near(block_buff.data(), mono_buff.get_seek_ptr(), UPDATE_LEN, 1e-6);
}

/**
 * @brief Steps through two full loops and checks that every block copied by
 * copy_block_to() lies inside the loop and matches the buffer contents.
 */
static void expect_blocks_inside_loop(SeekableAudioBuffer& buff, uint32_t loop_len)
{
    const uint32_t block_len = buff.get_update_block_len();
    const uint32_t channels = buff.get_num_channels();
    const real_type* start = buff.get_read_ptr();
    std::vector<real_type> block(block_len * channels);
    const uint32_t num_updates = 2 * (loop_len / block_len + 1);
    for (uint32_t i = 0; i < num_updates; ++i)
    {
        const auto offset = static_cast<uint32_t>(buff.get_seek_ptr() - start);
        ASSERT_LE(offset + block_len * channels, loop_len * channels) << "update " << i;
        EXPECT_EQ(buff.get_samples_left(), loop_len - offset / channels) << "update " << i;
        buff.copy_block_to(block.data());
        expect_all_near(block.data(), start + offset, block_len * channels, 1e-6);
        buff.update();
    }
}

TEST(SeekableAudioBufferLoopTest, BufferLenNotMultipleOfBlock)
{
    const uint32_t len = 250;
    SeekableAudioBuffer buff{ len, 1, UPDATE_LEN };
    expect_blocks_inside_loop(buff, len);
}

TEST(SeekableAudioBufferLoopTest, BufferLenMultipleOfBlock)
{
    SeekableAudioBuffer buff{ BUFF_LEN, 1, UPDATE_LEN };
    expect_blocks_inside_loop(buff, BUFF_LEN);
}

TEST(SeekableAudioBufferLoopTest, StereoBufferLenNotMultipleOfBlock)
{
    const uint32_t len = 250;
    SeekableAudioBuffer buff{ len, 2, UPDATE_LEN };
    expect_blocks_inside_loop(buff, len);
}

TEST(SeekableAudioBufferLoopTest, LoopLenNotMultipleOfBlock)
{
    const uint32_t loop_len = 40;
    SeekableAudioBuffer buff{ BUFF_LEN, 1, UPDATE_LEN };
    buff.set_loop_len(loop_len);
    expect_blocks_inside_loop(buff, loop_len);
}

TEST(SeekableAudioBufferLoopTest, LoopLenClampedToBufferLen)
{
    const uint32_t len = 40;
    SeekableAudioBuffer buff{ len, 1, UPDATE_LEN };
    buff.set_loop_len(10 * len);
    expect_blocks_inside_loop(buff, len);
}

TEST(SeekableAudioBufferLoopTest, LoopShorterThanBlockIsZeroPadded)
{
    const uint32_t len = 10;
    SeekableAudioBuffer buff{ len, 1, UPDATE_LEN };
    std::fill(buff.get_write_ptr(), buff.get_write_ptr() + len, 1.0f);
    std::array<real_type, UPDATE_LEN> block;
    block.fill(-1.0f);
    for (uint32_t i = 0; i < 3; ++i)
    {
        buff.copy_block_to(block.data());
        for (uint32_t n = 0; n < UPDATE_LEN; ++n)
        {
            EXPECT_EQ(block[n], n < len ? 1.0f : 0.0f) << "update " << i << " sample " << n;
        }
        buff.update();
        EXPECT_EQ(buff.get_seek_ptr(), buff.get_read_ptr());
    }
}
