#include "audio_toolbox/midi/midi.hpp"

#include "test_utilities.hpp"

using namespace audio_toolbox;

class MidiTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        midi_parser.parse(midi_msg, midi_tokens);
        token_0 = midi_tokens[0];
        cc_token = midi_tokens[1];
    }

    void TearDown() override {}

    uint8_t status_byte = 0x90;
    uint8_t data_byte = 0x45;
    uint8_t cc_status_byte = 0xB7;
    uint8_t cc_number = 84;
    uint8_t cc_value = 121;
    std::vector<uint8_t> midi_msg = { status_byte, data_byte, data_byte, cc_status_byte, cc_number, cc_value };

    MidiToken token_0;
    MidiToken cc_token;
    MidiCCParameter cc_param{ cc_number, 0, 127 };
    MidiParser midi_parser;
    std::vector<MidiToken> midi_tokens;
};

TEST_F(MidiTest, MidiCCParameterGetStart)
{
    EXPECT_EQ(cc_param.get(), 0);
}

TEST_F(MidiTest, MidiCCParameterUpdate)
{
    cc_param.update(midi_tokens);
    EXPECT_EQ(cc_param.get(), cc_value);
}

TEST(MidiParserTest, FreshParserIgnoresDataBytes)
{
    MidiParser parser;
    std::vector<uint8_t> bytes = { 0x3C, 0x64, 0x3C };
    std::vector<MidiToken> tokens;
    EXPECT_FALSE(parser.parse(bytes, tokens));
    EXPECT_TRUE(tokens.empty());
}

TEST(MidiParserTest, NoteOnAfterMtcQuarterFrame)
{
    MidiParser parser;
    // MTC quarter frame, then a Note On followed by a running-status Note On
    std::vector<uint8_t> bytes = { 0xF1, 0x12, 0x92, 0x3C, 0x64, 0x3E, 0x50 };
    std::vector<MidiToken> tokens;
    parser.parse(bytes, tokens);

    ASSERT_EQ(tokens.size(), 3u);
    EXPECT_EQ(tokens[0].type, MidiStatusType::SystemCommon);
    EXPECT_EQ(tokens[0].sc_type, SystemCommonType::MTCQuarterFrame);
    EXPECT_EQ(tokens[0].data[0], 0x12);
    for (size_t i = 1; i < 3; ++i)
    {
        EXPECT_EQ(tokens[i].type, MidiStatusType::NoteOn);
        EXPECT_EQ(tokens[i].channel, 2);
    }
    EXPECT_EQ(tokens[1].data[0], 0x3C);
    EXPECT_EQ(tokens[1].data[1], 0x64);
    EXPECT_EQ(tokens[2].data[0], 0x3E);
    EXPECT_EQ(tokens[2].data[1], 0x50);
}

TEST(MidiParserTest, SystemCommonCancelsRunningStatus)
{
    MidiParser parser;
    std::vector<uint8_t> bytes = { 0x90, 0x3C, 0x64, 0xF3, 0x05, 0x3E, 0x50 };
    std::vector<MidiToken> tokens;
    parser.parse(bytes, tokens);

    ASSERT_EQ(tokens.size(), 2u);
    EXPECT_EQ(tokens[0].type, MidiStatusType::NoteOn);
    EXPECT_EQ(tokens[1].type, MidiStatusType::SystemCommon);
    EXPECT_EQ(tokens[1].sc_type, SystemCommonType::SongSelect);
    EXPECT_EQ(tokens[1].data[0], 0x05);
}

TEST(MidiParserTest, ClockInsideNoteOn)
{
    MidiParser parser;
    std::vector<uint8_t> bytes = { 0x91, 0xF8, 0x3C, 0xF8, 0x64 };
    std::vector<MidiToken> tokens;
    parser.parse(bytes, tokens);

    ASSERT_EQ(tokens.size(), 3u);
    for (size_t i = 0; i < 2; ++i)
    {
        EXPECT_EQ(tokens[i].type, MidiStatusType::SystemRealTime);
        EXPECT_EQ(tokens[i].srt_type, SystemRealTimeType::TimingClock);
    }
    EXPECT_EQ(tokens[2].type, MidiStatusType::NoteOn);
    EXPECT_EQ(tokens[2].channel, 1);
    EXPECT_EQ(tokens[2].data[0], 0x3C);
    EXPECT_EQ(tokens[2].data[1], 0x64);
}

TEST(MidiParserTest, ClockInsideSysEx)
{
    MidiParser parser;
    std::vector<uint8_t> bytes = { 0xF0, 0x01, 0xF8, 0x02, 0xF7 };
    std::vector<MidiToken> tokens;
    parser.parse(bytes, tokens);

    ASSERT_EQ(tokens.size(), 2u);
    EXPECT_EQ(tokens[0].type, MidiStatusType::SystemRealTime);
    EXPECT_EQ(tokens[1].type, MidiStatusType::SystemCommon);
    EXPECT_EQ(tokens[1].sc_type, SystemCommonType::SystemExclusive);
    ASSERT_EQ(tokens[1].sysex_message_len, 2);
    EXPECT_EQ(tokens[1].sysex_data[0], 0x01);
    EXPECT_EQ(tokens[1].sysex_data[1], 0x02);
}
