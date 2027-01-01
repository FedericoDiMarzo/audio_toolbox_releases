#include "audio_toolbox/core/audio_buffer.hpp"

#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "test_utilities.hpp"

#include <vector>

using namespace audio_toolbox;

const uint32_t BUFF_LEN = 256;

// Const correctness: a const buffer only hands out read-only access.
static_assert(std::is_same_v<decltype(std::declval<AudioBuffer&>()[0]), real_type&>);
static_assert(std::is_same_v<decltype(std::declval<const AudioBuffer&>()[0]), const real_type&>);
static_assert(std::is_same_v<decltype(std::declval<AudioBuffer&>().get_write_ptr()), real_type*>);
static_assert(std::is_same_v<decltype(std::declval<const AudioBuffer&>().get_read_ptr()), const real_type*>);
static_assert(std::is_same_v<decltype(std::declval<const AudioBuffer&>().begin()), const real_type*>);
static_assert(std::is_same_v<decltype(std::declval<const AudioBuffer&>().end()), const real_type*>);
template <typename T>
concept HasWritePtr = requires(T& b) { b.get_write_ptr(); };
template <typename T>
concept HasCopyTo = requires(T& b, real_type* out) { b.copy_to(out); };
static_assert(HasWritePtr<AudioBuffer>);
static_assert(!HasWritePtr<const AudioBuffer>);
static_assert(HasCopyTo<const AudioBuffer>);

class AudioBufferTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        white_noise.process(mono_real_buff.get_write_ptr(), BUFF_LEN, 1.0f);
        white_noise.process(stereo_real_buff.get_write_ptr(), 2 * BUFF_LEN, 1.0f);
    }

    void TearDown() override {}

    WhiteNoiseGen white_noise;

    AudioBuffer mono_real_buff{ BUFF_LEN, 1 };
    AudioBuffer stereo_real_buff{ BUFF_LEN, 2 };
};

TEST_F(AudioBufferTest, ConstructorMono)
{
    EXPECT_EQ(mono_real_buff.get_num_samples(), BUFF_LEN);
    EXPECT_EQ(mono_real_buff.get_num_channels(), 1);
}

TEST_F(AudioBufferTest, ConstructorStereo)
{
    EXPECT_EQ(stereo_real_buff.get_num_samples(), BUFF_LEN);
    EXPECT_EQ(stereo_real_buff.get_num_channels(), 2);
}

TEST_F(AudioBufferTest, ClearMonoReal)
{
    mono_real_buff.clear();
    auto zeros = get_zeros<real_type, BUFF_LEN>();
    expect_all_near(zeros.data(), mono_real_buff.get_read_ptr(), BUFF_LEN, 1e-6);
}

TEST_F(AudioBufferTest, ClearStereoReal)
{
    stereo_real_buff.clear();
    auto zeros = get_zeros<real_type, 2 * BUFF_LEN>();
    expect_all_near(zeros.data(), stereo_real_buff.get_read_ptr(), 2 * BUFF_LEN, 1e-6);
}

TEST_F(AudioBufferTest, CopyTo)
{
    std::array<real_type, BUFF_LEN> copy;
    mono_real_buff.copy_to(copy.data());
    expect_all_near(copy.data(), mono_real_buff.get_read_ptr(), BUFF_LEN, 1e-6);
}

TEST_F(AudioBufferTest, CopyChannelToWritesIntoDst)
{
    const uint32_t channel = 1;
    const auto stereo_before =
        std::vector<real_type>(stereo_real_buff.get_read_ptr(), stereo_real_buff.get_read_ptr() + 2 * BUFF_LEN);
    AudioBuffer dst(BUFF_LEN, 1);
    dst.clear();
    stereo_real_buff.copy_channel_to(channel, dst);
    for (uint32_t i = 0; i < BUFF_LEN; i++)
    {
        EXPECT_EQ(dst.get_read_ptr()[i], stereo_before[2 * i + channel]);
    }
    // The source buffer is left untouched.
    expect_all_near(stereo_before.data(), stereo_real_buff.get_read_ptr(), 2 * BUFF_LEN, 0.0f);
}

TEST_F(AudioBufferTest, CopyChannelFromWritesIntoThis)
{
    const uint32_t channel = 1;
    const auto stereo_before =
        std::vector<real_type>(stereo_real_buff.get_read_ptr(), stereo_real_buff.get_read_ptr() + 2 * BUFF_LEN);
    const auto mono_before =
        std::vector<real_type>(mono_real_buff.get_read_ptr(), mono_real_buff.get_read_ptr() + BUFF_LEN);
    stereo_real_buff.copy_channel_from(channel, mono_real_buff);
    for (uint32_t i = 0; i < BUFF_LEN; i++)
    {
        EXPECT_EQ(stereo_real_buff.get_read_ptr()[2 * i + channel], mono_before[i]);
        // The other channel is left untouched.
        EXPECT_EQ(stereo_real_buff.get_read_ptr()[2 * i], stereo_before[2 * i]);
    }
    // The source buffer is left untouched.
    expect_all_near(mono_before.data(), mono_real_buff.get_read_ptr(), BUFF_LEN, 0.0f);
}

TEST_F(AudioBufferTest, InterleaveFrom)
{
    stereo_real_buff.interleave_from(mono_real_buff, mono_real_buff);
    for (unsigned int i = 0; i < BUFF_LEN; i++)
    {
        EXPECT_EQ(mono_real_buff.get_read_ptr()[i], stereo_real_buff.get_read_ptr()[2 * i]);
        EXPECT_EQ(mono_real_buff.get_read_ptr()[i], stereo_real_buff.get_read_ptr()[2 * i + 1]);
    }
}

TEST_F(AudioBufferTest, Scale)
{
    float scaling = 2.0f;
    std::array<real_type, BUFF_LEN> copy;
    mono_real_buff.copy_to(copy.data());
    mono_real_buff.scale(scaling);
    for (unsigned int i = 0; i < BUFF_LEN; i++)
    {
        copy[i] *= scaling;
    }
    expect_all_near(copy.data(), mono_real_buff.get_read_ptr(), BUFF_LEN, 1e-6);
}

TEST_F(AudioBufferTest, ScaleDB)
{
    float scaling_db = 6.0f;
    float scaling_linear = compute_inverse_db(scaling_db);
    std::array<real_type, BUFF_LEN> copy;
    mono_real_buff.copy_to(copy.data());
    mono_real_buff.scale_db(scaling_db);
    for (unsigned int i = 0; i < BUFF_LEN; i++)
    {
        copy[i] *= scaling_linear;
    }
    expect_all_near(copy.data(), mono_real_buff.get_read_ptr(), BUFF_LEN, 1e-6);
}

TEST_F(AudioBufferTest, OperatorSquareBrackets)
{
    auto ones = get_ones<real_type, BUFF_LEN>();
    for (unsigned int i = 0; i < BUFF_LEN; i++)
    {
        mono_real_buff[i] = 1.0;
    }
    expect_all_near(ones.data(), mono_real_buff.get_read_ptr(), BUFF_LEN, 1e-6);
}

TEST_F(AudioBufferTest, ConstAccess)
{
    const AudioBuffer& const_buff = stereo_real_buff;
    const real_type* read_ptr = const_buff.get_read_ptr();
    for (uint64_t i = 0; i < const_buff.size(); i++)
    {
        EXPECT_EQ(const_buff[i], read_ptr[i]);
    }
    EXPECT_EQ(const_buff.begin(), read_ptr);
    EXPECT_EQ(const_buff.end(), read_ptr + const_buff.size());
}

// Sizes are 64-bit so that buffers with more than 2^32 values do not wrap around.
static_assert(std::is_same_v<decltype(std::declval<const AudioBuffer&>().size()), uint64_t>);
static_assert(std::is_same_v<decltype(std::declval<const AudioBuffer&>().get_num_samples()), uint64_t>);

#if AT_NO_EXCEPTIONS == 0
TEST(AudioBufferAllocationTest, BytesOverflowingSizeTThrows)
{
    // The size in bytes does not fit in a size_t (in the first case the element count wraps too).
    EXPECT_THROW(AudioBuffer(std::numeric_limits<uint64_t>::max() / 2, 4), std::length_error);
    EXPECT_THROW(AudioBuffer(std::numeric_limits<uint64_t>::max(), 1), std::length_error);
    EXPECT_THROW(AudioBuffer(std::numeric_limits<uint64_t>::max() / sizeof(real_type) + 1, 1), std::length_error);
}
#endif

TEST(AudioBufferAllocationTest, NormalSizeIsZeroed)
{
    AudioBuffer buffer(4096, 8);
    ASSERT_NE(buffer.get_read_ptr(), nullptr);
    EXPECT_EQ(buffer.size(), 4096u * 8u);
    const real_type* data = buffer.get_read_ptr();
    EXPECT_TRUE(std::all_of(data, data + buffer.size(), [](real_type x) { return x == real_type(0); }));
}
